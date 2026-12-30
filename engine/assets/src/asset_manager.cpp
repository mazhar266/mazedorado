#include "maze/assets/asset_manager.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <format>
#include <iterator>
#include <map>
#include <unordered_map>
#include <utility>

#include "maze/core/log.hpp"

namespace maze {
namespace {

namespace fs = std::filesystem;

constexpr int kManifestVersion = 1;
constexpr double kWatchSeconds = 0.5;
constexpr double kPatience = 0.01;  // seconds between two calls of Meanwhile

// Removes "." and ".." parts. Empty optional: the path is absolute, empty, or leaves the project folder.
std::optional<std::string> normalize(std::string_view path) {
    if (path.empty() || path.front() == '/' || path.find_first_of("\\:") != std::string_view::npos) return std::nullopt;
    std::vector<std::string_view> parts;
    while (true) {
        const std::size_t slash = path.find('/');
        const std::string_view part = path.substr(0, slash);
        if (part == "..") {
            if (parts.empty()) return std::nullopt;
            parts.pop_back();
        } else if (!part.empty() && part != ".") {
            parts.push_back(part);
        }
        if (slash == std::string_view::npos) break;
        path.remove_prefix(slash + 1);
    }
    if (parts.empty()) return std::nullopt;
    std::string result;
    for (std::string_view part : parts) {
        if (!result.empty()) result += '/';
        result += part;
    }
    return result;
}

std::string folder_of(std::string_view path) {
    const std::size_t slash = path.rfind('/');
    return slash == std::string_view::npos ? std::string() : std::string(path.substr(0, slash + 1));
}

// Enough to notice that a file was written again.
struct FileStamp {
    fs::path path;
    fs::file_time_type time{};
    std::uintmax_t size = 0;
    bool exists = false;

    static FileStamp of(const fs::path& path) {
        FileStamp stamp;
        stamp.path = path;
        std::error_code error;
        stamp.time = fs::last_write_time(path, error);
        if (!error) stamp.size = fs::file_size(path, error);
        stamp.exists = !error;
        return stamp;
    }
    bool changed_since(const FileStamp& old) const {
        return exists && (!old.exists || time != old.time || size != old.size);
    }
};

using PathIndex = std::unordered_map<std::string, AssetId>;

}  // namespace

struct AssetManager::Impl {
    struct Type {
        std::type_index cpp_type = typeid(void);
        std::shared_ptr<const RawLoader> loader;
    };

    // One run of a loader. The worker fills in the results; the main thread reads them when `handle` is done.
    struct Load {
        std::shared_ptr<AssetSlot> slot;
        AssetInfo info;
        JobHandle handle;
        bool finished = false;  // main thread: the result was used

        RawFinish finish;
        std::string error;
        std::vector<FileStamp> files;
    };

    struct Record {
        std::shared_ptr<AssetSlot> slot;
        std::string type;
        std::shared_ptr<Load> load;    // the running one
        bool load_again = false;       // the file changed while it was loading
        std::vector<FileStamp> files;  // for hot reload
    };

    JobSystem& jobs;
    EventBus& events;

    std::map<std::string, Type, std::less<>> types;
    fs::path root;
    std::string manifest_path;
    std::vector<AssetInfo> entries;  // in manifest order
    std::unordered_map<AssetId, std::size_t> entry_index;
    std::shared_ptr<const PathIndex> path_index = std::make_shared<PathIndex>();  // shared with workers, never changed

    std::unordered_map<AssetId, Record> records;
    std::unordered_map<AssetId, std::vector<std::shared_ptr<AssetSlot>>> refused;  // unknown ID or wrong type
    std::vector<std::shared_ptr<Load>> active;
    // For the workers: wait_all was stopped, so nobody needs what has not begun.
    const std::shared_ptr<std::atomic<bool>> stopped = std::make_shared<std::atomic<bool>>(false);

    bool hot_reload = false;
    std::chrono::steady_clock::time_point next_check{};

    Impl(JobSystem& j, EventBus& e) : jobs(j), events(e) {}

    void rebuild_index() {
        entry_index.clear();
        auto paths = std::make_shared<PathIndex>();
        for (std::size_t i = 0; i < entries.size(); ++i) {
            entry_index.emplace(entries[i].id, i);
            if (auto path = normalize(entries[i].path)) paths->emplace(std::move(*path), entries[i].id);
        }
        path_index = std::move(paths);
        refused.clear();
    }

    const AssetInfo* find_info(AssetId id) const {
        auto it = entry_index.find(id);
        return it == entry_index.end() ? nullptr : &entries[it->second];
    }

    Result<void> check_entry(const AssetInfo& info) const {
        if (!AssetId::is_valid_text(info.id.str()))
            return Error{std::format("\"{}\" is not a valid asset ID (allowed: a-z 0-9 _ - . /)", info.id.str())};
        const auto fail = [&](const std::string& what) {
            return Error{std::format("asset \"{}\": {}", info.id.str(), what)};
        };
        if (!types.contains(info.type)) {
            std::string known;
            for (const auto& [name, type] : types)
                known += (known.empty() ? "" : ", ") + name;
            return fail(std::format("unknown type \"{}\" (known: {})", info.type, known));
        }
        if (!normalize(info.path))
            return fail(
                std::format("path \"{}\" must be relative, use / and stay inside the project folder", info.path));
        if (Result<fs::path> full = join_inside(root, info.path); !full) return fail(full.error());
        if (!info.options.is_object()) return fail("options must be an object");
        return {};
    }

    std::shared_ptr<const AssetSlot> refuse(AssetId id, std::type_index type, const std::string& reason) {
        auto& slots = refused[id];
        for (const auto& slot : slots)
            if (slot->type == type) return slot;
        auto slot = std::make_shared<AssetSlot>();
        slot->id = id;
        slot->type = type;
        slot->state = AssetState::Failed;
        slot->error = reason;
        log::error("{}", reason);
        slots.push_back(slot);
        return slot;
    }

    std::string type_name(std::type_index type) const {
        for (const auto& [name, info] : types)
            if (info.cpp_type == type) return name;
        return "unregistered type";
    }

    // `type` void: whatever the manifest says.
    std::shared_ptr<const AssetSlot> request(AssetId id, std::type_index type) {
        if (id.empty()) return nullptr;
        const bool any = type == typeid(void);
        if (auto it = records.find(id); it != records.end()) {
            if (any || it->second.slot->type == type) return it->second.slot;
            return refuse(id, type, wrong_type(id, it->second.type, type));
        }
        if (auto it = refused.find(id); it != refused.end())
            for (const auto& slot : it->second)
                if (slot->type == type) return slot;

        const AssetInfo* info = find_info(id);
        if (!info) return refuse(id, type, std::format("asset \"{}\" is not in the manifest", id.str()));
        const Type& registered = types.find(info->type)->second;
        if (!any && registered.cpp_type != type) return refuse(id, type, wrong_type(id, info->type, type));

        Record& record = records[id];
        record.slot = std::make_shared<AssetSlot>();
        record.slot->id = id;
        record.slot->type = registered.cpp_type;
        record.type = info->type;
        start(record);
        return record.slot;
    }

    std::string wrong_type(AssetId id, std::string_view actual, std::type_index wanted) const {
        return std::format("asset \"{}\" has the type \"{}\", but \"{}\" is needed", id.str(), actual,
                           type_name(wanted));
    }

    void start(Record& record) {
        auto load = std::make_shared<Load>();
        load->slot = record.slot;
        if (const AssetInfo* info = find_info(record.slot->id)) load->info = *info;
        record.load = load;
        record.load_again = false;
        active.push_back(load);
        // The worker gets copies of everything it needs and never touches this object.
        load->handle = jobs.submit([load = load.get(), root = root, paths = path_index,
                                    loader = types.find(record.type)->second.loader, stopped = stopped] {
            if (*stopped)
                load->error = "loading was stopped";
            else
                run(*load, root, paths, *loader);
        });
    }

    // Worker thread. `load` stays alive because it is in `active` until this is done.
    static void run(Load& load, const fs::path& root, const std::shared_ptr<const PathIndex>& paths,
                    const RawLoader& loader) {
        const auto fail = [&load](const std::string& what) { load.error = what; };
        try {
            Result<fs::path> full = join_inside(root, load.info.path);
            if (!full) return fail(full.error());
            // Take the stamp before reading, so a change while reading is noticed later.
            load.files.push_back(FileStamp::of(full.value()));
            Result<Bytes> data = read_bytes(full.value());
            if (!data) return fail(data.error());

            AssetSource source;
            source.info = load.info;
            source.full_path = std::move(full).value();
            source.data = std::move(data).value();
            const std::string folder = folder_of(load.info.path);
            source.find_relative = [paths, folder](std::string_view file) -> std::optional<AssetId> {
                const auto path = normalize(folder + std::string(file));
                if (!path) return std::nullopt;
                const auto it = paths->find(*path);
                return it == paths->end() ? std::nullopt : std::optional(it->second);
            };
            source.read_relative = [&load, &root, folder](std::string_view file) -> Result<Bytes> {
                const auto path = normalize(folder + std::string(file));
                if (!path) return Error{std::format("path \"{}\" leaves the project folder", file)};
                Result<fs::path> other = join_inside(root, *path);
                if (!other) return Error{other.error()};
                load.files.push_back(FileStamp::of(other.value()));
                return read_bytes(other.value());
            };
            Result<RawFinish> finish = loader(source);
            if (!finish) return fail(finish.error());
            load.finish = std::move(finish).value();
        } catch (const std::exception& e) { fail(e.what()); } catch (...) {
            fail("unknown exception");
        }
    }

    // Main thread, after the job is done.
    void finish(const std::shared_ptr<Load>& load) {
        if (load->finished) return;
        load->finished = true;  // before running the finish function, which may load other assets
        std::erase(active, load);

        std::shared_ptr<const void> data;
        if (load->error.empty()) {
            try {
                Result<std::shared_ptr<const void>> result = load->finish();
                if (!result)
                    load->error = result.error();
                else if (!result.value())
                    load->error = "the loader returned nothing";
                else
                    data = std::move(result).value();
            } catch (const std::exception& e) { load->error = e.what(); }
            load->finish = nullptr;
        }

        AssetSlot& slot = *load->slot;
        const bool reload = slot.state != AssetState::Loading;
        if (data) {
            slot.data = std::move(data);
            slot.state = AssetState::Ready;
            slot.error.clear();
            if (reload) ++slot.version;
        } else {
            log::error("{} \"{}\" ({}): {}", load->info.type, slot.id.str(), load->info.path, load->error);
            slot.error = load->error;
            if (!slot.data) slot.state = AssetState::Failed;
        }

        // The entry may have been removed or loaded anew in the meantime.
        if (auto it = records.find(slot.id); it != records.end() && it->second.load == load) {
            Record& record = it->second;
            record.load = nullptr;
            record.files = std::move(load->files);
            if (record.load_again) start(record);
        }
        if (reload && load->error.empty()) {
            log::info("reloaded {} \"{}\"", load->info.type, slot.id.str());
            events.emit(AssetReloaded{slot.id, load->info.type});
        }
    }

    void finish_done() {
        std::vector<std::shared_ptr<Load>> done;
        for (const auto& load : active)
            if (load->handle.done()) done.push_back(load);
        for (const auto& load : done)
            finish(load);
    }

    void reload(AssetId id) {
        auto it = records.find(id);
        if (it == records.end()) return;
        if (it->second.load)
            it->second.load_again = true;
        else
            start(it->second);
    }

    void check_files() {
        std::vector<AssetId> changed;
        for (const auto& [id, record] : records) {
            if (record.load) continue;
            const bool any = std::any_of(record.files.begin(), record.files.end(), [](const FileStamp& old) {
                return FileStamp::of(old.path).changed_since(old);
            });
            if (any) changed.push_back(id);
        }
        for (AssetId id : changed)
            reload(id);
    }
};

AssetManager::AssetManager(JobSystem& jobs, EventBus& events) : impl_(std::make_unique<Impl>(jobs, events)) {}

AssetManager::~AssetManager() {
    for (const auto& load : impl_->active)
        impl_->jobs.wait(load->handle);
}

void AssetManager::register_raw(std::string type, std::type_index cpp_type, RawLoader loader) {
    if (impl_->types.contains(type)) log::warn("asset type \"{}\" is registered twice; the last one is used", type);
    impl_->types.insert_or_assign(std::move(type),
                                  Impl::Type{cpp_type, std::make_shared<const RawLoader>(std::move(loader))});
}

Result<void> AssetManager::open_manifest(const fs::path& root, std::string_view manifest_path) {
    Impl& impl = *impl_;
    const auto fail = [&](const std::string& what) { return Error{std::format("{}: {}", manifest_path, what)}; };
    Result<fs::path> file = join_inside(root, manifest_path);
    if (!file) return Error{"asset manifest: " + file.error()};
    Result<std::string> text = read_text(file.value());
    if (!text) return Error{"asset manifest: " + text.error()};
    Result<Json> parsed = parse_json(text.value(), manifest_path);
    if (!parsed) return Error{parsed.error()};
    const Json& j = parsed.value();
    if (!j.is_object()) return fail("expected an object");
    for (const auto& [key, value] : j.items())
        if (key != "version" && key != "assets") return fail(std::format("unknown key \"{}\"", key));
    if (!j.contains("version") || j["version"] != kManifestVersion)
        return fail(std::format("\"version\" must be {}", kManifestVersion));
    if (!j.contains("assets") || !j["assets"].is_array()) return fail("\"assets\" must be a list");

    const fs::path old_root = std::exchange(impl.root, root);  // check_entry needs the new one
    const auto fail_back = [&](const std::string& what) {
        impl.root = old_root;
        return fail(what);
    };
    std::vector<AssetInfo> entries;
    std::unordered_map<AssetId, bool> seen;
    for (std::size_t i = 0; i < j["assets"].size(); ++i) {
        const Json& item = j["assets"][i];
        std::string where = std::format("assets[{}]", i);
        if (!item.is_object()) return fail_back(where + ": expected an object");
        for (const char* key : {"id", "type", "path"})
            if (!item.contains(key) || !item[key].is_string())
                return fail_back(std::format("{}: \"{}\" must be a string", where, key));
        for (const auto& [key, value] : item.items())
            if (key != "id" && key != "type" && key != "path" && key != "options")
                return fail_back(std::format("{}: unknown key \"{}\"", where, key));
        AssetInfo info{AssetId(item["id"].get_ref<const std::string&>()), item["type"], item["path"],
                       item.value("options", Json::object())};
        if (Result<void> checked = impl.check_entry(info); !checked) return fail_back(checked.error());
        if (!seen.emplace(info.id, true).second)
            return fail_back(std::format("asset \"{}\" is listed twice", info.id.str()));
        entries.push_back(std::move(info));
    }

    for (const auto& load : impl.active)
        impl.jobs.wait(load->handle);
    impl.active.clear();
    impl.records.clear();
    impl.manifest_path = manifest_path;
    impl.entries = std::move(entries);
    impl.rebuild_index();
    return {};
}

Result<void> AssetManager::save_manifest() const {
    const Impl& impl = *impl_;
    if (impl.manifest_path.empty()) return Error{"no asset manifest is open"};
    std::string text = std::format("{{\n  \"version\": {},\n  \"assets\": [", kManifestVersion);
    // One line for each asset, so that changes are easy to compare.
    for (const AssetInfo& info : impl.entries) {
        text += &info == &impl.entries.front() ? "\n" : ",\n";
        text += std::format("    {{ \"id\": {}, \"type\": {}, \"path\": {}", Json(info.id.str()).dump(),
                            Json(info.type).dump(), Json(info.path).dump());
        if (!info.options.empty()) text += ", \"options\": " + info.options.dump();
        text += " }";
    }
    text += impl.entries.empty() ? "]\n}\n" : "\n  ]\n}\n";
    Result<fs::path> file = join_inside(impl.root, impl.manifest_path);
    if (!file) return Error{file.error()};
    return write_text(file.value(), text);
}

Result<void> AssetManager::add_entry(AssetInfo info) {
    if (Result<void> checked = impl_->check_entry(info); !checked) return checked;
    if (impl_->find_info(info.id)) return Error{std::format("asset \"{}\" exists already", info.id.str())};
    impl_->entries.push_back(std::move(info));
    impl_->rebuild_index();
    return {};
}

Result<void> AssetManager::remove_entry(AssetId id) {
    if (!impl_->find_info(id)) return Error{std::format("asset \"{}\" is not in the manifest", id.str())};
    std::erase_if(impl_->entries, [id](const AssetInfo& info) { return info.id == id; });
    // Handles that exist keep their data; new loads fail. A running load stays in `active`.
    impl_->records.erase(id);
    impl_->rebuild_index();
    return {};
}

const AssetInfo* AssetManager::info(AssetId id) const { return impl_->find_info(id); }

std::vector<AssetInfo> AssetManager::entries(std::string_view type) const {
    std::vector<AssetInfo> result;
    for (const AssetInfo& info : impl_->entries)
        if (type.empty() || info.type == type) result.push_back(info);
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.id.str() < b.id.str(); });
    return result;
}

std::optional<AssetId> AssetManager::find_by_path(std::string_view path) const {
    const auto normalized = normalize(path);
    if (!normalized) return std::nullopt;
    const auto it = impl_->path_index->find(*normalized);
    return it == impl_->path_index->end() ? std::nullopt : std::optional(it->second);
}

const fs::path& AssetManager::root() const { return impl_->root; }

std::shared_ptr<const AssetSlot> AssetManager::load_raw(AssetId id, std::type_index type) {
    return impl_->request(id, type);
}

std::shared_ptr<const AssetSlot> AssetManager::load_now_raw(AssetId id, std::type_index type) {
    std::shared_ptr<const AssetSlot> slot = impl_->request(id, type);
    if (!slot || slot->state != AssetState::Loading) return slot;
    // Only this asset is finished here, because the caller may be a script in the middle of a step.
    if (auto it = impl_->records.find(id); it != impl_->records.end() && it->second.load) {
        const std::shared_ptr<Impl::Load> load = it->second.load;
        impl_->jobs.wait(load->handle);
        impl_->finish(load);
    }
    return slot;
}

std::shared_ptr<const AssetSlot> AssetManager::preload(AssetId id) { return impl_->request(id, typeid(void)); }

void AssetManager::update() {
    impl_->finish_done();
    if (!impl_->hot_reload) return;
    const auto now = std::chrono::steady_clock::now();
    if (now < impl_->next_check) return;
    impl_->next_check = now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                  std::chrono::duration<double>(kWatchSeconds));
    impl_->check_files();
}

std::size_t AssetManager::pending() const { return impl_->active.size(); }

void AssetManager::wait_all() {
    while (!impl_->active.empty()) {
        const std::shared_ptr<Impl::Load> load = impl_->active.front();
        impl_->jobs.wait(load->handle);
        impl_->finish(load);
    }
}

bool AssetManager::wait_all(const Meanwhile& meanwhile) {
    if (!meanwhile) {
        wait_all();
        return true;
    }
    const auto go_on = [&](std::size_t finished) {
        // They are finished in their order, so that many can wait for a slow one.
        const auto ready = static_cast<std::size_t>(
            std::ranges::count_if(impl_->active, [](const auto& load) { return load->handle.done(); }));
        if (meanwhile(finished + ready, impl_->active.size() - ready)) return true;
        *impl_->stopped = true;
        return false;
    };
    // In the same order as without `meanwhile`.
    for (std::size_t finished = 0; !impl_->active.empty();) {
        const std::shared_ptr<Impl::Load> load = impl_->active.front();
        while (!impl_->jobs.wait_for(load->handle, kPatience))
            if (!go_on(finished)) return false;
        impl_->finish(load);
        if (!go_on(++finished)) return false;
    }
    return true;
}

void AssetManager::unload_unused() {
    // Again after a change: an asset can hold others, such as a tilemap its textures.
    std::vector<std::shared_ptr<AssetSlot>> dropped;
    do {
        dropped.clear();
        for (auto it = impl_->records.begin(); it != impl_->records.end();) {
            Impl::Record& record = it->second;
            if (!record.load && record.slot.use_count() == 1) {
                dropped.push_back(std::move(record.slot));
                it = impl_->records.erase(it);
            } else {
                ++it;
            }
        }
    } while (!dropped.empty());
}

void AssetManager::set_hot_reload(bool enabled) { impl_->hot_reload = enabled; }

void AssetManager::reload(AssetId id) { impl_->reload(id); }

}  // namespace maze

#include "model/project_files.hpp"

#include <algorithm>
#include <cstdint>
#include <format>
#include <map>
#include <set>
#include <system_error>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/json.hpp"
#include "maze/core/path.hpp"
#include "maze/platform/files.hpp"
#include "maze/runtime/project.hpp"

namespace fs = std::filesystem;

namespace maze::editor {

namespace {

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

std::string extension_of(const fs::path& file) {
    std::string extension = path_to_utf8(file.extension());
    std::transform(extension.begin(), extension.end(), extension.begin(), lower);
    return extension;
}

// Relative path with '/', or nothing if the file is outside root.
std::optional<std::string> inside(const fs::path& root, const fs::path& file) {
    std::error_code error;
    const fs::path relative = fs::relative(file, root, error);
    if (error || relative.empty() || *relative.begin() == "..") return std::nullopt;
    if (relative.is_absolute()) return std::nullopt;  // another drive on Windows
    const std::u8string text = relative.generic_u8string();
    return std::string(text.begin(), text.end());
}

Result<void> copy_into(const fs::path& from, const fs::path& to) {
    Result<Bytes> data = read_bytes(from);
    if (!data) return Error{data.error()};
    return write_bytes(to, data.value());
}

// Adds a file that is inside the project.
Result<AssetId> register_file(AssetManager& assets, const AssetId& id, const std::string& type,
                              const std::string& path) {
    AssetInfo info;
    info.id = id;
    info.type = type;
    info.path = path;
    if (Result<void> added = assets.add_entry(std::move(info)); !added) return Error{added.error()};
    if (Result<void> saved = assets.save_manifest(); !saved) {
        (void)assets.remove_entry(id);
        return Error{saved.error()};
    }
    return id;
}

// Files a Tiled map or tileset names, relative to it.
void collect_map_files(const Json& json, std::set<std::string>& files) {
    if (const auto image = json.find("image"); image != json.end() && image->is_string())
        files.insert(image->get<std::string>());
    if (const auto sets = json.find("tilesets"); sets != json.end() && sets->is_array()) {
        for (const Json& set : *sets) {
            if (!set.is_object()) continue;
            if (const auto source = set.find("source"); source != set.end() && source->is_string())
                files.insert(source->get<std::string>());
            collect_map_files(set, files);
        }
    }
}

// Copies the files a map uses, keeping their place relative to the map, and registers the images.
// `visited` holds the files that were read already, because broken files can name themselves or each other.
Result<void> import_map_files(AssetManager& assets, const fs::path& source, const fs::path& target,
                              std::set<fs::path>& visited) {
    std::error_code unresolved;
    const fs::path real = fs::weakly_canonical(source, unresolved);
    if (!visited.insert(unresolved ? source : real).second) return {};
    Result<std::string> text = read_text(source);
    if (!text) return Error{text.error()};
    Result<Json> json = parse_json(text.value(), path_to_utf8(source.filename()));
    if (!json) return Error{json.error()};
    if (!json.value().is_object()) return Error{path_to_utf8(source.filename()) + " is not a Tiled file"};
    std::set<std::string> files;
    collect_map_files(json.value(), files);
    for (const std::string& name : files) {
        const fs::path from = (source.parent_path() / path_from_utf8(name)).lexically_normal();
        const fs::path to = (target.parent_path() / path_from_utf8(name)).lexically_normal();
        const std::optional<std::string> path = inside(assets.root(), to);
        if (!path)
            return Error{path_to_utf8(source.filename()) + " uses \"" + name +
                         "\", which would be outside the project. Put the map and its images into one folder first."};
        std::error_code error;
        if (!fs::exists(to, error)) {
            if (Result<void> copied = copy_into(from, to); !copied) return copied;
        }
        if (asset_type_for(to) == "texture") {
            if (assets.find_by_path(*path)) continue;
            const AssetId id = free_asset_id(assets, "textures", path_to_utf8(to.stem()), {});
            if (Result<AssetId> added = register_file(assets, id, "texture", *path); !added)
                return Error{added.error()};
        } else if (Result<void> nested = import_map_files(assets, from, to, visited); !nested) {
            return nested;
        }
    }
    return {};
}

}  // namespace

std::string file_url(const fs::path& path) {
    const std::u8string text = path.generic_u8string();
    std::string url = "file://";
    if (!text.starts_with(u8'/')) url += '/';  // C:/games
    for (const char8_t c : text) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                           std::string_view("/:-_.~").find(static_cast<char>(c)) != std::string_view::npos;
        if (plain)
            url += static_cast<char>(c);
        else
            url += std::format("%{:02X}", static_cast<unsigned>(c));
    }
    return url;
}

bool is_project(const fs::path& dir) {
    std::error_code error;
    return fs::is_regular_file(dir / "project.json", error);
}

std::string make_slug(std::string_view text) {
    std::string slug;
    for (const char original : text) {
        const char c = lower(original);
        const bool keep = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        if (keep)
            slug += c;
        else if (!slug.empty() && slug.back() != '-')
            slug += '-';
    }
    while (!slug.empty() && slug.back() == '-')
        slug.pop_back();
    return slug.empty() ? "asset" : slug;
}

std::string project_slug(std::string_view name) {
    const auto usable = [](char c) { return (lower(c) >= 'a' && lower(c) <= 'z') || (c >= '0' && c <= '9'); };
    if (std::any_of(name.begin(), name.end(), usable)) return make_slug(name);
    std::uint32_t hash = 2166136261u;  // FNV-1a
    for (const char c : name)
        hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
    return std::format("game-{:08x}", hash);
}

Result<void> create_project(const NewProject& options) {
    if (options.dir.empty()) return Error{"choose a folder for the project"};
    if (options.name.empty()) return Error{"give the project a name"};
    if (options.width < 1 || options.height < 1) return Error{"the screen size must be at least 1 x 1"};
    if (is_project(options.dir)) return Error{path_to_utf8(options.dir) + " already contains a project"};

    Project project;
    project.dir = options.dir;
    project.name = options.name;
    project.id = project_slug(options.name);
    project.window.width = options.width;
    project.window.height = options.height;
    project.window.scale = options.width <= 640 ? 2.0f : 1.0f;
    project.clear_color = {38, 42, 51, 255};
    project.start_scene = AssetId("scenes/main");
    project.input.actions = {
        {"jump", {"key:space", "pad:south"}}, {"fire", {"key:x", "mouse:left", "pad:west"}}, {"quit", {"key:escape"}}};
    project.input.axes = {
        {"move_x", {"key:left", "key:a", "pad:dpad_left"}, {"key:right", "key:d", "pad:dpad_right"}, {"pad:left_x"}},
        {"move_y", {"key:up", "key:w", "pad:dpad_up"}, {"key:down", "key:s", "pad:dpad_down"}, {"pad:left_y"}}};

    const Json manifest = {
        {"version", 1},
        {"assets", Json::array({{{"id", "scenes/main"}, {"type", "scene"}, {"path", "scenes/main.json"}}})}};
    const Json camera = {
        {"name", "camera"},
        {"components",
         {{"Transform",
           {{"position", {static_cast<float>(options.width) / 2.0f, static_cast<float>(options.height) / 2.0f}}}},
          {"Camera", Json::object()}}}};
    const Json scene = {{"version", 1}, {"entities", Json::array({camera})}};

    std::error_code error;
    for (const char* file : {"assets.json", "scenes/main.json"})
        if (fs::exists(options.dir / file, error))
            return Error{path_to_utf8(options.dir) + " already contains " + file + ". Choose an empty folder."};
    if (Result<void> r = write_text(options.dir / "assets.json", manifest.dump(2) + "\n"); !r) return r;
    if (Result<void> r = write_text(options.dir / "scenes" / "main.json", scene.dump(2) + "\n"); !r) return r;
    return project.save();  // last: its presence makes the folder a project
}

std::optional<std::string> asset_type_for(const fs::path& file) {
    static const std::map<std::string, std::string> types = {
        {".png", "texture"}, {".jpg", "texture"},    {".jpeg", "texture"}, {".bmp", "texture"}, {".ttf", "font"},
        {".otf", "font"},    {".wav", "sound"},      {".ogg", "sound"},    {".mp3", "sound"},   {".flac", "sound"},
        {".tmj", "tilemap"}, {".json", "animation"}, {".lua", "script"}};
    const auto it = types.find(extension_of(file));
    if (it == types.end()) return std::nullopt;
    return it->second;
}

std::string asset_folder(std::string_view type) {
    if (type == "animation") return "animations";
    return std::string(type) + "s";
}

AssetId free_asset_id(const AssetManager& assets, std::string_view folder, std::string_view name,
                      std::string_view extension) {
    const std::string stem = std::string(folder) + "/" + make_slug(name);
    for (int number = 1;; ++number) {
        const std::string text = number == 1 ? stem : stem + "-" + std::to_string(number);
        std::error_code error;
        const bool file_exists =
            !extension.empty() && fs::exists(assets.root() / path_from_utf8(text + std::string(extension)), error);
        if (!assets.info(AssetId(text)) && !file_exists) return AssetId(text);
    }
}

Result<AssetId> import_asset(AssetManager& assets, const fs::path& file, std::string type) {
    std::error_code error;
    if (!fs::is_regular_file(file, error)) return Error{"there is no file " + path_to_utf8(file)};
    if (type.empty()) {
        const std::optional<std::string> found = asset_type_for(file);
        if (!found)
            return Error{"files of the type \"" + extension_of(file) +
                         "\" cannot be used. Images: png, jpg, bmp. Sounds: wav, ogg, mp3, flac. Fonts: ttf, otf. "
                         "Maps: tmj (Tiled). Scripts: lua. Animations: json."};
        type = *found;
    }

    std::set<fs::path> visited;
    // Already inside the project: register it where it is.
    std::optional<std::string> path = inside(assets.root(), file);
    if (path) {
        if (const std::optional<AssetId> known = assets.find_by_path(*path)) return *known;
        if (type == "tilemap")
            if (Result<void> done = import_map_files(assets, file, file, visited); !done) return Error{done.error()};
        return register_file(assets, free_asset_id(assets, asset_folder(type), path_to_utf8(file.stem()), {}), type,
                             *path);
    }

    const std::string extension = extension_of(file);
    const AssetId id = free_asset_id(assets, asset_folder(type), path_to_utf8(file.stem()), extension);
    path = id.str() + extension;
    const fs::path target = assets.root() / path_from_utf8(*path);
    if (type == "tilemap")
        if (Result<void> done = import_map_files(assets, file, target, visited); !done) return Error{done.error()};
    if (Result<void> copied = copy_into(file, target); !copied) return Error{copied.error()};
    return register_file(assets, id, type, *path);
}

Result<AssetId> create_text_asset(AssetManager& assets, const std::string& type, std::string_view name,
                                  std::string_view extension, std::string_view text) {
    const AssetId id = free_asset_id(assets, asset_folder(type), name, extension);
    const std::string path = id.str() + std::string(extension);
    if (Result<void> written = write_text(assets.root() / path_from_utf8(path), text); !written)
        return Error{written.error()};
    return register_file(assets, id, type, path);
}

std::string script_template(std::string_view name) {
    std::string table;
    bool upper = true;
    for (const char c : make_slug(name)) {
        if (c == '-' || c == '_') {
            upper = true;
            continue;
        }
        table += upper && c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
        upper = false;
    }
    if (table.empty() || (table[0] >= '0' && table[0] <= '9')) table = "Script" + table;
    return "local " + table +
           " = {\n    -- Shown in the editor. Each entity can have its own values.\n"
           "    properties = { speed = 100 },\n}\n\n"
           "function " +
           table +
           ":on_start()\nend\n\n"
           "function " +
           table +
           ":on_update(dt)\nend\n\n"
           "return " +
           table + "\n";
}

}  // namespace maze::editor

#pragma once
// Loads assets by stable ID. Reading and decoding runs on worker threads, the last part on the main thread.
// All functions are main thread only unless noted.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <typeindex>
#include <typeinfo>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/event_bus.hpp"
#include "maze/core/jobs.hpp"
#include "maze/core/json.hpp"
#include "maze/platform/files.hpp"

namespace maze {

// One line of the asset manifest.
struct AssetInfo {
    AssetId id;
    std::string type;            // "texture", "sound", ...
    std::string path;            // relative to the project folder, with '/'
    Json options = Json::object();
};

enum class AssetState { Loading, Ready, Failed };

// Shared by all handles to one asset. Hot reload replaces `data` and adds one to `version`.
struct AssetSlot {
    AssetId id;
    std::type_index type = typeid(void);
    AssetState state = AssetState::Loading;
    std::shared_ptr<const void> data;
    std::uint32_t version = 0;
    std::string error;
};

// Keeps an asset loaded. Do not keep the pointer from get() across frames: a reload replaces the object.
template <class T> class AssetHandle {
public:
    AssetHandle() = default;
    explicit AssetHandle(std::shared_ptr<const AssetSlot> slot) : slot_(std::move(slot)) {}

    const T* get() const { return slot_ ? static_cast<const T*>(slot_->data.get()) : nullptr; }  // nullptr until ready
    const T* operator->() const { return get(); }
    const T& operator*() const { return *get(); }
    explicit operator bool() const { return get() != nullptr; }
    AssetState state() const { return slot_ ? slot_->state : AssetState::Failed; }
    AssetId id() const { return slot_ ? slot_->id : AssetId{}; }
    std::uint32_t version() const { return slot_ ? slot_->version : 0; }
    // Shares ownership of the current object, also after a reload.
    std::shared_ptr<const T> share() const { return slot_ ? std::static_pointer_cast<const T>(slot_->data) : nullptr; }

private:
    std::shared_ptr<const AssetSlot> slot_;
};

// Given to a loader, on a worker thread.
struct AssetSource {
    AssetInfo info;
    std::filesystem::path full_path;
    Bytes data;  // the whole file
    // ID of the asset whose path is `file`, relative to this asset's folder. For files that name other files.
    std::function<std::optional<AssetId>(std::string_view file)> find_relative;
    // Reads another file relative to this asset's folder and watches it for hot reload.
    std::function<Result<Bytes>(std::string_view file)> read_relative;
};

// A loader runs on a worker and returns a function that finishes the asset on the main thread.
template <class T> using AssetFinish = std::function<Result<std::shared_ptr<const T>>()>;
template <class T> using AssetLoader = std::function<Result<AssetFinish<T>>(const AssetSource&)>;

// Sent on the EventBus after a changed file was loaded again. A failed reload logs an error and keeps the old data.
struct AssetReloaded {
    AssetId id;
    std::string type;
};

class AssetManager {
public:
    AssetManager(JobSystem& jobs, EventBus& events);
    ~AssetManager();  // waits for its running jobs
    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;

    // One C++ type per manifest type. Register before loading.
    template <class T> void register_type(std::string type, AssetLoader<T> loader) {
        register_raw(std::move(type), typeid(T),
                     [l = std::move(loader)](const AssetSource& source) -> Result<RawFinish> {
                         Result<AssetFinish<T>> r = l(source);
                         if (!r) return Error{r.error()};
                         return RawFinish([f = std::move(r).value()]() -> Result<std::shared_ptr<const void>> {
                             Result<std::shared_ptr<const T>> asset = f();
                             if (!asset) return Error{asset.error()};
                             return std::shared_ptr<const void>(std::move(asset).value());
                         });
                     });
    }

    // Manifest. Paths may not leave root; IDs must be unique; types must be registered.
    Result<void> open_manifest(const std::filesystem::path& root, std::string_view manifest_path);
    Result<void> save_manifest() const;
    Result<void> add_entry(AssetInfo info);  // for the editor; not saved until save_manifest
    Result<void> remove_entry(AssetId id);
    const AssetInfo* info(AssetId id) const;
    std::vector<AssetInfo> entries(std::string_view type = {}) const;  // sorted by ID
    std::optional<AssetId> find_by_path(std::string_view path) const;
    const std::filesystem::path& root() const;

    // Starts loading if needed and returns at once. Fails, with one logged error, if the ID is unknown or
    // the asset has another type. Calling it every frame is a hash lookup.
    template <class T> AssetHandle<T> load(AssetId id) { return AssetHandle<T>(load_raw(id, typeid(T))); }
    // Same, but waits until this asset is ready or failed. For small files: scenes, prefabs, scripts.
    template <class T> AssetHandle<T> load_now(AssetId id) { return AssetHandle<T>(load_now_raw(id, typeid(T))); }
    // By the type in the manifest; keep the result to keep the asset loaded.
    std::shared_ptr<const AssetSlot> preload(AssetId id);

    void update();  // once per frame: finishes loaded assets
    std::size_t pending() const;  // assets still loading
    void wait_all();  // blocks until pending() is 0
    // The same for a program that has a window: `meanwhile` runs here, on the main thread, after each asset and while
    // the next one takes longer. It gets the number of assets that were loaded since the call, and of those that are
    // left; an asset can add others. It must not load anything. If it returns false, this returns false at once, and
    // what has not begun to load never will: for the end of the program.
    using Meanwhile = std::function<bool(std::size_t loaded, std::size_t left)>;
    bool wait_all(const Meanwhile& meanwhile);
    void unload_unused();  // drops assets that no handle refers to

    // Checks file times, at most twice per second, and reloads what changed.
    void set_hot_reload(bool enabled);
    void reload(AssetId id);  // reload now if it is loaded

private:
    using RawFinish = std::function<Result<std::shared_ptr<const void>>()>;
    using RawLoader = std::function<Result<RawFinish>(const AssetSource&)>;
    void register_raw(std::string type, std::type_index cpp_type, RawLoader loader);
    std::shared_ptr<const AssetSlot> load_raw(AssetId id, std::type_index type);
    std::shared_ptr<const AssetSlot> load_now_raw(AssetId id, std::type_index type);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

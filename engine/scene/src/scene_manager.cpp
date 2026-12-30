#include "maze/scene/scene_manager.hpp"

#include <format>
#include <optional>
#include <utility>

#include "maze/core/log.hpp"

namespace maze {
namespace {

using Handles = std::vector<std::shared_ptr<const AssetSlot>>;

}  // namespace

struct SceneManager::Impl {
    struct Request {
        AssetId id;
        AssetHandle<SceneAsset> asset;
        std::shared_ptr<const SceneAsset> scene;  // set once it is loaded and checked
        Handles handles;
    };

    AssetManager& assets;
    EventBus& events;
    SceneSerializer serializer;
    Registry registry;

    bool loaded = false;
    AssetId current;
    Json document = Json::object();  // supplies "preload" when saving
    Handles handles;                 // keep the assets of the current scene loaded
    std::optional<Request> request;
    Dimension dimension = Dimension::Two;
    std::function<Result<void>(Dimension)> dimension_check;

    Impl(AssetManager& a, const ComponentRegistry& c, EventBus& e) : assets(a), events(e), serializer(c, a) {}

    Handles preload(const Json& scene) {
        Handles result;
        for (AssetId id : serializer.collect_assets(scene))
            result.push_back(assets.preload(id));
        return result;
    }

    // Checks the scene and starts loading what it needs.
    Result<Handles> prepare(const Json& scene) {
        // First, because a program without 3D does not know the 3D components either.
        const Result<Dimension> kind = scene_dimension(scene);
        if (!kind) return Error{kind.error()};
        if (dimension_check)
            if (Result<void> possible = dimension_check(kind.value()); !possible) return Error{possible.error()};
        if (Result<void> valid = serializer.validate(scene); !valid) return Error{valid.error()};
        return preload(scene);
    }

    void set_dimension(Dimension value) {
        dimension = value;
        serializer.set_dimension(value);
    }

    void unload() {
        if (!std::exchange(loaded, false)) return;
        events.emit(SceneUnloading{current});
    }

    Result<void> enter(const Json& scene, AssetId id, Handles new_handles) {
        unload();
        registry.clear();
        current = id;
        if (const Result<Dimension> kind = scene_dimension(scene)) set_dimension(kind.value());
        // A copy without the entities: they are written from the registry.
        document = scene;
        document.erase("entities");
        Result<void> result = serializer.load(scene, registry);
        handles = std::move(new_handles);
        loaded = true;
        assets.unload_unused();
        if (result) log::debug("scene \"{}\" loaded, {} entities", id.str(), registry.size());
        events.emit(SceneLoaded{id});
        return result;
    }
};

SceneManager::SceneManager(AssetManager& assets, const ComponentRegistry& components, EventBus& events)
    : impl_(std::make_unique<Impl>(assets, components, events)) {}
SceneManager::~SceneManager() = default;

Registry& SceneManager::registry() { return impl_->registry; }
const Registry& SceneManager::registry() const { return impl_->registry; }
const SceneSerializer& SceneManager::serializer() const { return impl_->serializer; }
AssetId SceneManager::current() const { return impl_->current; }
Dimension SceneManager::dimension() const { return impl_->dimension; }
void SceneManager::set_dimension_check(std::function<Result<void>(Dimension)> check) {
    impl_->dimension_check = std::move(check);
}

void SceneManager::request(AssetId scene) {
    if (scene.empty()) {
        log::error("cannot load a scene without an ID");
        return;
    }
    Impl::Request request;
    request.id = scene;
    request.asset = impl_->assets.load<SceneAsset>(scene);
    impl_->request = std::move(request);
}

bool SceneManager::loading() const { return impl_->request.has_value(); }

bool SceneManager::update() {
    if (!impl_->request) return false;
    Impl::Request& request = *impl_->request;
    if (!request.scene) {
        if (request.asset.state() == AssetState::Loading) return false;
        if (request.asset.state() == AssetState::Failed) {
            log::error("scene \"{}\" could not be loaded; the current scene stays", request.id.str());
            impl_->request.reset();
            return false;
        }
        request.scene = request.asset.share();
        Result<Handles> handles = impl_->prepare(request.scene->document);
        if (!handles) {
            log::error("scene \"{}\": {}", request.id.str(), handles.error());
            impl_->request.reset();
            return false;
        }
        request.handles = std::move(handles).value();
    }
    if (impl_->assets.pending() > 0) return false;

    // Moved out first: a handler of the events may request the next scene.
    const Impl::Request ready = std::move(*impl_->request);
    impl_->request.reset();
    if (Result<void> r = impl_->enter(ready.scene->document, ready.id, ready.handles); !r)
        log::error("scene \"{}\": {}", ready.id.str(), r.error());
    return true;
}

Result<void> SceneManager::load_now(AssetId scene, const AssetManager::Meanwhile& meanwhile) {
    const auto asset = impl_->assets.load_now<SceneAsset>(scene).share();
    if (!asset) return Error{std::format("scene \"{}\" could not be loaded", scene.str())};
    return load_document(asset->document, scene, meanwhile);
}

Result<void> SceneManager::load_document(const Json& scene, AssetId id, const AssetManager::Meanwhile& meanwhile) {
    const std::string name = id.empty() ? "scene" : std::format("scene \"{}\"", id.str());
    Result<Handles> handles = impl_->prepare(scene);
    if (!handles) return Error{std::format("{}: {}", name, handles.error())};
    if (!impl_->assets.wait_all(meanwhile)) return Error{std::format("{}: loading was stopped", name)};
    impl_->request.reset();
    if (Result<void> r = impl_->enter(scene, id, std::move(handles).value()); !r)
        return Error{std::format("{}: {}", name, r.error())};
    return {};
}

Json SceneManager::save_document() const { return impl_->serializer.save(impl_->registry, impl_->document); }

void SceneManager::clear() {
    impl_->unload();
    impl_->registry.clear();
    impl_->current = {};
    impl_->set_dimension(Dimension::Two);
    impl_->document = Json::object();
    impl_->handles.clear();
    impl_->request.reset();
    impl_->assets.unload_unused();
}

}  // namespace maze

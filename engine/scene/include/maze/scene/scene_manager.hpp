#pragma once
// The current scene, and switching scenes at runtime.
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "maze/core/event_bus.hpp"
#include "maze/scene/scene.hpp"

namespace maze {

// EventBus events.
struct SceneUnloading {
    AssetId id;
};     // all entities still exist
struct SceneLoaded {
    AssetId id;
};        // all entities exist, no script has started

class SceneManager {
public:
    SceneManager(AssetManager& assets, const ComponentRegistry& components, EventBus& events);
    ~SceneManager();
    SceneManager(const SceneManager&) = delete;
    SceneManager& operator=(const SceneManager&) = delete;

    // The same object for the life of the manager; a switch clears and refills it.
    Registry& registry();
    const Registry& registry() const;
    const SceneSerializer& serializer() const;
    AssetId current() const;               // empty when no scene is loaded or it came from load_document

    Dimension dimension() const;           // of the current scene; 2D when no scene is loaded

    // Asked before a scene is checked and loaded: can this program run scenes of that kind? An error is the reason
    // why not, and then the current scene stays. Without a check, every scene is accepted.
    void set_dimension_check(std::function<Result<void>(Dimension)> check);

    // Starts loading the scene's assets. The current scene keeps running until they are ready; then update()
    // switches. A second request replaces the first. On failure the error is logged and the current scene stays.
    void request(AssetId scene);
    bool loading() const;
    // Called by the runtime between steps, never during one. Returns true if it switched.
    bool update();

    // Switch at once, waiting for assets. Not during a step. `meanwhile`: see AssetManager::wait_all; if it stops the
    // waiting, that is an error, and the current scene stays.
    Result<void> load_now(AssetId scene, const AssetManager::Meanwhile& meanwhile = {});
    Result<void> load_document(const Json& scene, AssetId id = {}, const AssetManager::Meanwhile& meanwhile = {});
    Json save_document() const;  // the current entities as a scene file
    void clear();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

#pragma once
#include <doctest/doctest.h>

#include <filesystem>
#include <memory>
#include <string>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/event_bus.hpp"
#include "maze/core/jobs.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/physics2d/components.hpp"
#include "maze/platform/files.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"
#include "model/project_files.hpp"
#include "model/scene_document.hpp"

namespace maze::editor {

// Fails the test with the message when a Result is an error.
#define REQUIRE_OK(expression)                                                                                         \
    do {                                                                                                               \
        const auto& maze_result = (expression);                                                                        \
        INFO((maze_result.ok() ? "" : maze_result.error()));                                                           \
        REQUIRE(maze_result.ok());                                                                                     \
    } while (false)

// An empty folder that is removed at the end.
class TempDir {
public:
    explicit TempDir(const std::string& name) : path_(std::filesystem::absolute(path_from_utf8("tmp-" + name))) {
        std::filesystem::remove_all(path_);
        std::filesystem::create_directories(path_);
    }
    ~TempDir() {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }
    const std::filesystem::path& path() const { return path_; }
    std::filesystem::path write(const std::string& file, const std::string& text) const {
        REQUIRE_OK(write_text(path_ / path_from_utf8(file), text));
        return path_ / path_from_utf8(file);
    }

private:
    std::filesystem::path path_;
};

// A scene manager with a few components and one prefab, without window or engine.
struct World {
    TempDir dir{"world"};
    JobSystem jobs{1};
    EventBus events;
    AssetManager assets{jobs, events};
    ComponentRegistry components;
    std::unique_ptr<SceneManager> scenes;
    std::unique_ptr<SceneDocument> document;

    World() {
        register_scene_assets(assets);
        register_script_assets(assets);
        register_ecs_components(components);
        register_physics_components(components);
        register_script_components(components);
        dir.write("crate.json", R"({"version": 1, "name": "crate", "tags": ["box"], "components": {
            "Transform": {}, "Collider": {"size": [10, 10], "friction": 0.5},
            "Script": {"script": "scripts/crate", "properties": {"health": 3, "loot": "coin"}}}})");
        dir.write("crate.lua", "return {}");
        dir.write("assets.json", R"({"version": 1, "assets": [
            {"id": "prefabs/crate", "type": "prefab", "path": "crate.json"},
            {"id": "scripts/crate", "type": "script", "path": "crate.lua"}]})");
        REQUIRE_OK(assets.open_manifest(dir.path(), "assets.json"));
        scenes = std::make_unique<SceneManager>(assets, components, events);
        document = std::make_unique<SceneDocument>(*scenes, assets, components);
        REQUIRE_OK(document->load(Json::parse(R"({"version": 1, "preload": ["prefabs/crate"], "entities": [
            {"name": "a", "components": {"Transform": {"position": [10, 20]}}},
            {"name": "b", "components": {"Transform": {"position": [30, 40, 5]}, "Collider": {}}},
            {"prefab": "prefabs/crate", "components": {"Transform": {"position": [50, 60]}}}]})"),
                                  AssetId("scenes/test")));
    }

    SceneDocument& doc() { return *document; }
    EntityKey key(std::size_t index) { return document->at(index).key; }
    template <class T> const T& get(EntityKey k) { return scenes->registry().get<T>(document->entity(k)); }
    std::string names() {
        std::string text;
        for (std::size_t i = 0; i < document->size(); ++i)
            text += (i == 0 ? "" : ",") + document->name(document->at(i).key);
        return text;
    }
    // The document and the registry must show the same entities in the same order.
    void check_in_sync() {
        const std::vector<Entity> entities = scenes->registry().entities();
        REQUIRE(entities.size() == document->size());
        for (std::size_t i = 0; i < entities.size(); ++i)
            CHECK(document->entity(document->at(i).key) == entities[i]);
    }
};

}  // namespace maze::editor

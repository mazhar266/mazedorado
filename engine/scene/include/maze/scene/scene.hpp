#pragma once
// Scenes and prefabs as JSON. See docs/architecture.md for the formats.
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/json.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/registry.hpp"

namespace maze {

inline constexpr int kSceneVersion = 1;

struct SceneAsset {
    Json document;
};      // manifest type "scene"
struct PrefabAsset {
    Json document;
};     // manifest type "prefab"
void register_scene_assets(AssetManager& assets);

// On entities made from a prefab. Written as "prefab" of the entity.
struct PrefabInstance {
    AssetId prefab;
    bool operator==(const PrefabInstance&) const = default;
};

// Converts between JSON and entities. Messages name the scene, entity, component and field.
class SceneSerializer {
public:
    SceneSerializer(const ComponentRegistry& components, AssetManager& assets);

    // Checks the whole document without making entities.
    Result<void> validate(const Json& scene) const;
    // Adds the scene's entities to the registry, in file order. Adds nothing on error.
    Result<void> load(const Json& scene, Registry& registry) const;
    // Writes all entities, in index order. Prefab instances store only what differs from the prefab.
    // `base` supplies the top level keys other than "version" and "entities", such as "preload".
    Json save(const Registry& registry, const Json& base = Json::object()) const;

    // One entity in scene file form. It may name a prefab. Nothing is created on error.
    Result<Entity> create_entity(Registry& registry, const Json& entity) const;
    // Shortcut for create_entity with "prefab" set and `overrides` in entity form (may be an empty object).
    Result<Entity> spawn_prefab(Registry& registry, AssetId prefab, const Json& overrides) const;
    Json save_entity(const Registry& registry, Entity e) const;
    // A stand-alone prefab document made from an entity. For the editor.
    Json make_prefab(const Registry& registry, Entity e) const;

    // Every asset the document needs: "preload", Asset fields, prefabs and what those prefabs need.
    std::vector<AssetId> collect_assets(const Json& scene_or_prefab) const;

private:
    const ComponentRegistry* components_;
    AssetManager* assets_;
};

}  // namespace maze

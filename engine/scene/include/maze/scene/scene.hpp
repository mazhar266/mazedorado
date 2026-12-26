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

// Version 2 adds `dimension`, hierarchy and changes to the parts of a prefab. A file that uses none of them is written
// as version 1, which Mazedorado 2 can read too.
inline constexpr int kSceneVersion = 1;
inline constexpr int kSceneVersionLatest = 2;

// "2d" for version 1 files. Checks only the version and the dimension.
Result<Dimension> scene_dimension(const Json& scene);
const char* to_string(Dimension dimension);  // "2d" or "3d", as in files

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
// On the entities below it that the prefab made. Shows which part of the prefab the entity is.
struct PrefabPart {
    std::string path;    // the part's "id"; "arm/hand" is part "hand" of the prefab that part "arm" names
    AssetId prefab;      // set when the part itself names a prefab
    bool operator==(const PrefabPart&) const = default;
};
// Name of an entity inside its scene file, so that other entities can say which one is their parent. Written as "id".
// Entities that need one and have none get one when they are saved.
struct EntityId {
    std::string value;   // characters a-z A-Z 0-9 _ - .
    bool operator==(const EntityId&) const = default;
};

// Converts between JSON and entities. Messages name the scene, entity, component and field.
class SceneSerializer {
public:
    SceneSerializer(const ComponentRegistry& components, AssetManager& assets);

    // Checks the whole document without making entities.
    Result<void> validate(const Json& scene) const;
    // Adds the scene's entities to the registry, in file order; the parts of a prefab follow their instance. Adds
    // nothing on error.
    Result<void> load(const Json& scene, Registry& registry) const;
    // Writes all entities, in index order. Prefab instances store only what differs from the prefab.
    // `base` supplies the top level keys other than "version" and "entities", such as "preload" and "dimension".
    Json save(const Registry& registry, const Json& base = Json::object()) const;

    // One entity in scene file form. It may name a prefab, and a "parent" that is in the registry. Nothing is
    // created on error.
    Result<Entity> create_entity(Registry& registry, const Json& entity) const;
    // Shortcut for create_entity with "prefab" set and `overrides` in entity form (may be an empty object).
    Result<Entity> spawn_prefab(Registry& registry, AssetId prefab, const Json& overrides) const;
    Json save_entity(const Registry& registry, Entity e) const;
    // A stand-alone prefab document made from an entity and everything below it. For the editor.
    Json make_prefab(const Registry& registry, Entity e) const;

    // The kind of scene that create_entity and spawn_prefab work in: they refuse components of the other kind.
    // SceneManager sets it. 2D at first.
    void set_dimension(Dimension dimension) { dimension_ = dimension; }

    // Sets "version" of a scene or prefab document to the lowest one that has everything the document uses, and removes
    // or adds "dimension" of a scene to fit. save and make_prefab do it themselves.
    void set_version(Json& scene_or_prefab) const;

    // Every asset the document needs: "preload", Asset fields, prefabs and what those prefabs need.
    std::vector<AssetId> collect_assets(const Json& scene_or_prefab) const;

private:
    const ComponentRegistry* components_;
    AssetManager* assets_;
    Dimension dimension_ = Dimension::Two;
};

}  // namespace maze

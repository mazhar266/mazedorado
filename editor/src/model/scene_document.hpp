#pragma once
// The scene being edited, with undo and selection. No user interface code.
//
// The document is a list of entities in scene file form (JSON). The registry always shows the same entities: after
// each change the document updates the registry through the scene serializer, which also checks the change. An
// invalid change is an error and leaves the document as it was.
//
// Entities are of two kinds. An entry is an element of "entities" in the scene file. A part belongs to a prefab
// instance: the prefab makes it, and the instance stores what differs in its "overrides". Both have keys and can be
// selected and changed; only entries can get another place in the list or another parent.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/json.hpp"
#include "maze/core/math.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/entity.hpp"

namespace maze {
class SceneManager;
class AssetManager;
}  // namespace maze

namespace maze::editor {

// Names an entity of the document. Unlike Entity handles, keys stay the same through changes, undo and play mode.
using EntityKey = std::uint64_t;
inline constexpr EntityKey kNoEntity = 0;

struct EntityRecord {
    EntityKey key = kNoEntity;
    Json json;  // one element of "entities" in a scene file
};

// Copied entities with everything below them. Can be pasted into another scene.
struct Clipboard {
    std::vector<Json> entities;  // in the order of the file; "parent" and "id" as in a scene
    std::vector<std::optional<Transform>> world;  // place of those whose parent was not copied
    std::uint64_t document = 0;  // a "parent" that was not copied means something only there
    bool empty() const { return entities.empty(); }
};

// Which numbers of a Transform a command stores.
struct TransformFields {
    bool position = true;
    bool rotation = false;
    bool scale = false;
};

class SceneDocument {
public:
    SceneDocument(SceneManager& scenes, AssetManager& assets, const ComponentRegistry& components);

    // Replaces the whole document and forgets the history. The old document stays on error.
    Result<void> load(const Json& scene, AssetId id);
    Json to_json() const;  // for the scene file

    std::size_t size() const { return state_.entities.size(); }
    const EntityRecord& at(std::size_t index) const { return *state_.entities[index]; }
    const EntityRecord* find(EntityKey key) const;  // of entries only
    bool contains(EntityKey key) const { return by_key_.contains(key); }
    Dimension dimension() const;
    Entity entity(EntityKey key) const;     // in the registry; null when unknown
    EntityKey key_of(Entity entity) const;  // kNoEntity when unknown
    std::string name(EntityKey key) const;  // own name, or the prefab's
    bool has_component(EntityKey key, std::string_view component) const;
    // Parts of a prefab instance. The owner of an entry is the entry itself.
    bool is_part(EntityKey key) const { return parts_.contains(key); }
    EntityKey owner(EntityKey key) const;
    std::string part_path(EntityKey key) const;  // as in "overrides"; empty for entries
    // What the scene stores for this entity, in scene form: null when a part has no changes.
    const Json* stored(EntityKey key) const;
    bool from_prefab(EntityKey key) const { return is_part(key) || !prefab(key).empty(); }

    EntityKey parent(EntityKey key) const;
    bool is_below(EntityKey key, EntityKey ancestor) const;
    // Without those that are below another one of the list, in the order of the scene.
    std::vector<EntityKey> top_level(const std::vector<EntityKey>& keys) const;
    Transform world(EntityKey key) const;

    // Is this value stored in the entity itself, on top of its prefab? Always false without a prefab.
    bool overrides(EntityKey key, std::string_view component, std::string_view field = {}) const;
    AssetId prefab(EntityKey key) const;

    // Selection. The last one is the primary: the inspector shows it.
    const std::vector<EntityKey>& selection() const { return state_.selection; }
    EntityKey primary() const { return state_.selection.empty() ? kNoEntity : state_.selection.back(); }
    bool selected(EntityKey key) const;
    void select(EntityKey key);         // only this one; kNoEntity clears
    void toggle(EntityKey key);         // add or remove
    // From the primary to this one, in list order or in the given one.
    void select_range(EntityKey to, const std::vector<EntityKey>& order = {});
    void set_selection(std::vector<EntityKey> keys);

    // Commands. Each one is one undo step. A command with the same non-empty merge key as the one before it is
    // joined with it, until end_merge(): dragging an entity gives one step.
    // `below`: more entities, which become its children.
    Result<EntityKey> create(Json entity, std::string label = "Create entity", EntityKey parent = kNoEntity,
                             const std::vector<Json>& below = {});
    Clipboard copy(const std::vector<EntityKey>& keys) const;  // with everything below
    Result<std::vector<EntityKey>> paste(const Clipboard& copied, Vec3 offset, std::string label = "Paste");
    Result<void> duplicate(const std::vector<EntityKey>& keys, Vec3 offset);
    Result<void> remove(const std::vector<EntityKey>& keys);  // with everything below
    // Puts entries below `parent` (kNoEntity: to the top), before the child `before` or behind the last one. They stay
    // where they are in the world.
    Result<void> move_in_tree(const std::vector<EntityKey>& keys, EntityKey parent, EntityKey before = kNoEntity);
    Result<void> rename(EntityKey key, const std::string& name);
    Result<void> set_tags(EntityKey key, const std::vector<std::string>& tags);
    Result<void> reorder(EntityKey key, std::size_t index);
    Result<void> add_component(const std::vector<EntityKey>& keys, const std::string& component);
    Result<void> remove_component(const std::vector<EntityKey>& keys, const std::string& component);
    Result<void> set_field(const std::vector<EntityKey>& keys, const std::string& component, const std::string& field,
                           const Json& value, std::string merge_key = {});
    // Several fields of one component in one undo step.
    Result<void> set_fields(const std::vector<EntityKey>& keys, const std::string& component, const Json& values,
                            std::string label);
    // Sets one number of a list value such as a position or colour, and keeps the others.
    Result<void> set_element(const std::vector<EntityKey>& keys, const std::string& component, const std::string& field,
                             std::size_t element, const Json& value, std::string merge_key = {});
    // Removes the stored value: back to the prefab's value, or to the default.
    Result<void> reset_field(const std::vector<EntityKey>& keys, const std::string& component,
                             const std::string& field);
    // One value of Script.properties. No value: back to the script's (or prefab's) value.
    Result<void> set_property(EntityKey key, const std::string& name, const std::optional<Json>& value,
                              std::string merge_key = {});
    // Positions in the world. Entities without a Transform are ignored, and `move` leaves out what moves with a parent.
    Result<void> move(const std::vector<EntityKey>& keys, Vec2 delta, std::string merge_key = {});
    Result<void> set_positions(const std::vector<std::pair<EntityKey, Vec2>>& positions, std::string merge_key = {});
    // Places in the world. Only the named numbers are stored.
    Result<void> set_world(const std::vector<std::pair<EntityKey, Transform>>& places, TransformFields fields,
                           std::string label, std::string merge_key = {});
    // Replaces an entry and everything below it by one entity, for example an instance of a new prefab. It keeps its
    // place in the tree.
    Result<void> replace(EntityKey key, Json entity, std::string label);
    Result<void> unlink(EntityKey instance);  // its parts become ordinary entities
    Result<void> set_preload(const std::vector<std::string>& assets);
    std::vector<std::string> preload() const;
    void end_merge() { merge_key_.clear(); }

    bool can_undo() const { return !undo_.empty(); }
    bool can_redo() const { return !redo_.empty(); }
    std::string undo_label() const { return can_undo() ? undo_.back().label : std::string(); }
    std::string redo_label() const { return can_redo() ? redo_.back().label : std::string(); }
    Result<void> undo();
    Result<void> redo();

    bool dirty() const { return state_.revision != saved_revision_; }
    void mark_saved(AssetId id);
    AssetId id() const { return id_; }  // empty: never saved

    // While frozen every change is an error: in play mode the registry belongs to the game.
    void set_frozen(bool frozen) { frozen_ = frozen; }
    bool frozen() const { return frozen_; }

    // Makes the registry match the document again, after play mode or when a prefab file changed.
    Result<void> rebuild();

    Vec2 position(EntityKey key) const;  // in the world

private:
    using RecordPtr = std::shared_ptr<const EntityRecord>;
    // States share their records, so keeping many of them is cheap.
    struct State {
        std::vector<RecordPtr> entities;
        std::shared_ptr<const Json> base = std::make_shared<Json>(Json::object());  // other top level keys
        std::vector<EntityKey> selection;
        std::uint64_t revision = 0;
    };
    struct Step {
        std::string label;
        State state;  // to go back to
    };

    struct Part {
        EntityKey owner = kNoEntity;
        std::string path;
    };
    using Change = std::function<void(Json& entity, EntityKey key)>;

    std::optional<std::size_t> index_of(EntityKey key) const;
    std::string describe(EntityKey key) const;  // the name with quotes, for messages
    Error part_error(EntityKey key) const;
    Result<void> commit(State next, std::string label, std::string merge_key = {});
    Result<void> edit(const std::vector<EntityKey>& keys, std::string label, std::string merge_key,
                      const Change& change);
    Result<void> sync(const State& from, const State& to);
    Result<void> load_all(const State& state);
    Result<void> check_links(const State& state) const;
    Result<void> connect(const State& state);  // sets the parents in the registry
    std::vector<Entity> prefab_parts(Entity instance) const;
    void reindex();  // after state_ or the registry changed
    Json full_scene(const State& state) const;
    bool prefab_has(EntityKey key, const std::string& component) const;
    // Text for "parent". Gives the entry an "id" when it has none.
    std::string reference(State& state, EntityKey key);
    std::string free_id(const State& state, const std::string& wanted) const;
    void drop_unused_ids(State& state) const;  // of those that were made here
    static void edit_record(State& state, std::size_t index, const std::function<void(Json&)>& change);
    std::size_t end_of_subtree(const State& state, EntityKey key) const;
    void store_local(Json& entity, const Transform& before, const Transform& after, TransformFields fields) const;
    std::string unique_name(const std::string& wanted, const State& state) const;

    SceneManager* scenes_;
    AssetManager* assets_;
    const ComponentRegistry* components_;
    State state_;
    std::vector<Entity> handles_;  // same order as state_.entities
    std::unordered_map<EntityKey, Entity> by_key_;  // everything that is in the registry now
    std::unordered_map<std::uint32_t, EntityKey> by_entity_;  // by entity index
    std::unordered_map<EntityKey, std::size_t> places_;  // in state_.entities
    std::unordered_map<EntityKey, Part> parts_;  // also of parts that are gone and may come back
    std::map<std::pair<EntityKey, std::string>, EntityKey> part_keys_;
    std::unordered_set<std::string> made_ids_;
    std::vector<Step> undo_;
    std::vector<Step> redo_;
    std::string merge_key_;
    AssetId id_;
    std::uint64_t saved_revision_ = 0;
    std::uint64_t next_revision_ = 1;
    EntityKey next_key_ = 1;
    std::uint64_t document_ = 0;  // counts loaded scenes
    bool frozen_ = false;
};

}  // namespace maze::editor

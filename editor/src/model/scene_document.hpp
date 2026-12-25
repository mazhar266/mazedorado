#pragma once
// The scene being edited, with undo and selection. No user interface code.
//
// The document is a list of entities in scene file form (JSON). The registry always shows the same entities: after
// each change the document updates the registry through the scene serializer, which also checks the change. An
// invalid change is an error and leaves the document as it was.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/json.hpp"
#include "maze/core/math.hpp"
#include "maze/ecs/entity.hpp"

namespace maze {
class SceneManager;
class AssetManager;
class ComponentRegistry;
}  // namespace maze

namespace maze::editor {

// Names an entity of the document. Unlike Entity handles, keys stay the same through changes, undo and play mode.
using EntityKey = std::uint64_t;
inline constexpr EntityKey kNoEntity = 0;

struct EntityRecord {
    EntityKey key = kNoEntity;
    Json json;  // one element of "entities" in a scene file
};

class SceneDocument {
public:
    SceneDocument(SceneManager& scenes, AssetManager& assets, const ComponentRegistry& components);

    // Replaces the whole document and forgets the history. The old document stays on error.
    Result<void> load(const Json& scene, AssetId id);
    Json to_json() const;  // for the scene file

    std::size_t size() const { return state_.entities.size(); }
    const EntityRecord& at(std::size_t index) const { return *state_.entities[index]; }
    const EntityRecord* find(EntityKey key) const;
    Entity entity(EntityKey key) const;     // in the registry; null when unknown
    EntityKey key_of(Entity entity) const;  // kNoEntity when unknown
    std::string name(EntityKey key) const;  // own name, or the prefab's
    bool has_component(EntityKey key, std::string_view component) const;
    // Is this value stored in the entity itself, on top of its prefab? Always false without a prefab.
    bool overrides(EntityKey key, std::string_view component, std::string_view field = {}) const;
    AssetId prefab(EntityKey key) const;

    // Selection. The last one is the primary: the inspector shows it.
    const std::vector<EntityKey>& selection() const { return state_.selection; }
    EntityKey primary() const { return state_.selection.empty() ? kNoEntity : state_.selection.back(); }
    bool selected(EntityKey key) const;
    void select(EntityKey key);         // only this one; kNoEntity clears
    void toggle(EntityKey key);         // add or remove
    void select_range(EntityKey to);    // from the primary to this one, in list order
    void set_selection(std::vector<EntityKey> keys);

    // Commands. Each one is one undo step. A command with the same non-empty merge key as the one before it is
    // joined with it, until end_merge(): dragging an entity gives one step.
    Result<EntityKey> create(Json entity, std::string label = "Create entity");
    Result<std::vector<EntityKey>> paste(const std::vector<Json>& entities, Vec2 offset, std::string label = "Paste");
    Result<void> duplicate(const std::vector<EntityKey>& keys, Vec2 offset);
    Result<void> remove(const std::vector<EntityKey>& keys);
    Result<void> rename(EntityKey key, const std::string& name);
    Result<void> set_tags(EntityKey key, const std::vector<std::string>& tags);
    Result<void> reorder(EntityKey key, std::size_t index);
    Result<void> add_component(const std::vector<EntityKey>& keys, const std::string& component);
    Result<void> remove_component(const std::vector<EntityKey>& keys, const std::string& component);
    Result<void> set_field(const std::vector<EntityKey>& keys, const std::string& component, const std::string& field,
                           const Json& value, std::string merge_key = {});
    // Sets one number of a list value such as a position or colour, and keeps the others.
    Result<void> set_element(const std::vector<EntityKey>& keys, const std::string& component,
                             const std::string& field, std::size_t element, const Json& value,
                             std::string merge_key = {});
    // Removes the stored value: back to the prefab's value, or to the default.
    Result<void> reset_field(const std::vector<EntityKey>& keys, const std::string& component,
                             const std::string& field);
    // One value of Script.properties. No value: back to the script's (or prefab's) value.
    Result<void> set_property(EntityKey key, const std::string& name, const std::optional<Json>& value,
                              std::string merge_key = {});
    // Positions of entities without a Transform are ignored.
    Result<void> move(const std::vector<EntityKey>& keys, Vec2 delta, std::string merge_key = {});
    Result<void> set_positions(const std::vector<std::pair<EntityKey, Vec2>>& positions, std::string merge_key = {});
    // Replaces the stored form of one entity, for example to connect it to a prefab.
    Result<void> replace(EntityKey key, Json entity, std::string label);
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

    Vec2 position(EntityKey key) const;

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

    std::optional<std::size_t> index_of(EntityKey key) const;
    Result<void> commit(State next, std::string label, std::string merge_key = {});
    Result<void> edit(const std::vector<EntityKey>& keys, std::string label, std::string merge_key,
                      const std::function<void(Json&)>& change);
    Result<void> sync(const State& from, const State& to);
    Result<void> load_all(const State& state);
    Json full_scene(const State& state) const;
    const Json* prefab_document(const Json& entity) const;
    std::string unique_name(const std::string& wanted, const State& state) const;

    SceneManager* scenes_;
    AssetManager* assets_;
    const ComponentRegistry* components_;
    State state_;
    std::vector<Entity> handles_;  // same order as state_.entities
    std::vector<Step> undo_;
    std::vector<Step> redo_;
    std::string merge_key_;
    AssetId id_;
    std::uint64_t saved_revision_ = 0;
    std::uint64_t next_revision_ = 1;
    EntityKey next_key_ = 1;
    bool frozen_ = false;
};

}  // namespace maze::editor

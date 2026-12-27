#include "model/scene_document.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <unordered_set>

#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/scene/scene_manager.hpp"
#include "model/view_3d.hpp"

namespace maze::editor {

namespace {

const Error kFrozen{"stop the game first: the scene cannot be changed while it runs"};
constexpr std::size_t kMaxUndo = 500;
constexpr float kNan = std::numeric_limits<float>::quiet_NaN();
constexpr Transform kUnknownPlace{{kNan, kNan, kNan}, {kNan, kNan, kNan}, {kNan, kNan, kNan}};  // differs from all

Json& child(Json& parent, const std::string& key) {
    Json& value = parent[key];
    if (!value.is_object()) value = Json::object();
    return value;
}

const Json* find_path(const Json& json, std::string_view a, std::string_view b) {
    const auto first = json.find(a);
    if (first == json.end() || !first->is_object()) return nullptr;
    const auto second = first->find(b);
    return second == first->end() ? nullptr : &*second;
}

// "robot1/arm" -> "robot1"
std::string_view first_part(std::string_view reference) { return reference.substr(0, reference.find('/')); }

std::string text_of(const Json& entity, const char* key) {
    const auto it = entity.find(key);
    return it != entity.end() && it->is_string() ? it->get<std::string>() : std::string();
}

bool nearly(float a, float b) { return std::abs(a - b) <= 1e-5f * std::max(1.0f, std::abs(b)); }
bool nearly(Vec3 a, Vec3 b) { return nearly(a.x, b.x) && nearly(a.y, b.y) && nearly(a.z, b.z); }

// Everything below e, parents first.
std::vector<Entity> below(const Registry& registry, Entity e) {
    std::vector<Entity> found = registry.children(e);
    for (std::size_t i = 0; i < found.size(); ++i) {  // `found` grows while it is walked
        const std::vector<Entity> more = registry.children(found[i]);
        found.insert(found.end(), more.begin(), more.end());
    }
    return found;
}

Entity find_part(const Registry& registry, Entity instance, const std::string& path) {
    for (const Entity e : below(registry, instance))
        if (const PrefabPart* part = registry.try_get<PrefabPart>(e); part && part->path == path) return e;
    return kNullEntity;
}

// The entries that a prefab document describes. The first is the prefab's own entity; the others keep their "id" and
// name their parents, for which the first one gets `root_id`.
std::vector<Json> entries_of(Json prefab, const std::string& root_id) {
    std::vector<Json> entries;
    const Json children = prefab.value("children", Json::array());
    prefab.erase("version");
    prefab.erase("children");
    if (!children.empty()) prefab["id"] = root_id;
    entries.push_back(std::move(prefab));
    for (Json child : children) {
        if (!child.contains("parent")) child["parent"] = root_id;
        entries.push_back(std::move(child));
    }
    return entries;
}

}  // namespace

SceneDocument::SceneDocument(SceneManager& scenes, AssetManager& assets, const ComponentRegistry& components)
    : scenes_(&scenes), assets_(&assets), components_(&components) {}

std::optional<std::size_t> SceneDocument::index_of(EntityKey key) const {
    const auto found = places_.find(key);
    return found == places_.end() ? std::nullopt : std::optional(found->second);
}

const EntityRecord* SceneDocument::find(EntityKey key) const {
    const auto index = index_of(key);
    return index ? state_.entities[*index].get() : nullptr;
}

Entity SceneDocument::entity(EntityKey key) const {
    const auto found = by_key_.find(key);
    return found == by_key_.end() ? kNullEntity : found->second;
}

EntityKey SceneDocument::key_of(Entity entity) const {
    const auto found = by_entity_.find(entity.index);
    if (!entity || found == by_entity_.end()) return kNoEntity;
    return by_key_.at(found->second) == entity ? found->second : kNoEntity;
}

Dimension SceneDocument::dimension() const {
    return text_of(*state_.base, "dimension") == to_string(Dimension::Three) ? Dimension::Three : Dimension::Two;
}

EntityKey SceneDocument::owner(EntityKey key) const {
    const auto part = parts_.find(key);
    return part == parts_.end() ? key : part->second.owner;
}

std::string SceneDocument::part_path(EntityKey key) const {
    const auto part = parts_.find(key);
    return part == parts_.end() ? std::string() : part->second.path;
}

const Json* SceneDocument::stored(EntityKey key) const {
    const EntityRecord* record = find(owner(key));
    if (!record) return nullptr;
    if (!is_part(key)) return &record->json;
    return find_path(record->json, "overrides", part_path(key));
}

EntityKey SceneDocument::parent(EntityKey key) const {
    const Registry& registry = scenes_->registry();
    const Entity e = entity(key);
    return registry.valid(e) ? key_of(registry.parent(e)) : kNoEntity;
}

bool SceneDocument::is_below(EntityKey key, EntityKey ancestor) const {
    const Registry& registry = scenes_->registry();
    const Entity top = entity(ancestor);
    Entity e = entity(key);
    if (!registry.valid(e) || !top) return false;
    for (e = registry.parent(e); e; e = registry.parent(e))
        if (e == top) return true;
    return false;
}

std::vector<EntityKey> SceneDocument::top_level(const std::vector<EntityKey>& keys) const {
    std::vector<EntityKey> top;
    const Registry& registry = scenes_->registry();
    const std::unordered_set<EntityKey> all(keys.begin(), keys.end());
    for (const EntityKey key : all) {
        Entity e = entity(key);
        if (!registry.valid(e)) continue;
        for (e = registry.parent(e); e && !all.contains(key_of(e));)
            e = registry.parent(e);
        if (!e) top.push_back(key);
    }
    std::sort(top.begin(), top.end(), [&](EntityKey a, EntityKey b) { return entity(a).index < entity(b).index; });
    return top;
}

Transform SceneDocument::world(EntityKey key) const {
    const Entity e = entity(key);
    return scenes_->registry().valid(e) ? world_transform(scenes_->registry(), e) : Transform{};
}

std::string SceneDocument::describe(EntityKey key) const {
    const std::string text = name(key);
    return text.empty() ? "the entity" : "\"" + text + "\"";
}

Error SceneDocument::part_error(EntityKey key) const {
    return Error{describe(key) + " belongs to the prefab instance " + describe(owner(key)) +
                 ". Unlink the instance first, or change the prefab."};
}

std::string SceneDocument::name(EntityKey key) const {
    const Entity e = entity(key);
    const Name* name = scenes_->registry().try_get<Name>(e);
    return name ? name->value : std::string();
}

bool SceneDocument::has_component(EntityKey key, std::string_view component) const {
    const ComponentInfo* info = components_->find(component);
    const Entity e = entity(key);
    return info && scenes_->registry().valid(e) && info->has(scenes_->registry(), e);
}

bool SceneDocument::overrides(EntityKey key, std::string_view component, std::string_view field) const {
    if (!from_prefab(key)) return false;
    const Json* own = stored(key);
    const Json* values = own ? find_path(*own, "components", component) : nullptr;
    if (!values) return false;
    return field.empty() || (values->is_object() && values->contains(field));
}

AssetId SceneDocument::prefab(EntityKey key) const {
    const EntityRecord* record = find(key);
    if (!record) return {};
    const auto it = record->json.find("prefab");
    if (it == record->json.end() || !it->is_string()) return {};
    return AssetId(it->get<std::string>());
}

Vec2 SceneDocument::position(EntityKey key) const {
    return has_component(key, "Transform") ? world(key).position.xy() : Vec2{};
}

// --- Loading and saving ---

Json SceneDocument::full_scene(const State& state) const {
    Json scene = *state.base;
    Json entities = Json::array();
    for (const RecordPtr& record : state.entities)
        entities.push_back(record->json);
    scene["entities"] = std::move(entities);
    scenes_->serializer().set_version(scene);
    return scene;
}

Result<void> SceneDocument::load_all(const State& state) {
    if (Result<void> loaded = scenes_->load_document(full_scene(state), id_); !loaded) return loaded;
    // Loading creates the entities in file order, and the parts of a prefab after their instance.
    const Registry& registry = scenes_->registry();
    handles_ = registry.entities();
    std::erase_if(handles_, [&](Entity e) { return registry.has<PrefabPart>(e); });
    if (handles_.size() != state.entities.size()) return Error{"the scene has an unexpected number of entities"};
    return {};
}

std::vector<Entity> SceneDocument::prefab_parts(Entity instance) const {
    const Registry& registry = scenes_->registry();
    std::vector<Entity> found{instance};
    for (std::size_t i = 0; i < found.size(); ++i) {
        const std::vector<Entity> children = registry.children(found[i]);
        std::copy_if(children.begin(), children.end(), std::back_inserter(found),
                     [&](Entity e) { return registry.has<PrefabPart>(e); });
    }
    found.erase(found.begin());
    return found;
}

void SceneDocument::reindex() {
    const Registry& registry = scenes_->registry();
    by_key_.clear();
    by_entity_.clear();
    places_.clear();
    const auto add = [&](EntityKey key, Entity e) {
        by_key_[key] = e;
        by_entity_[e.index] = key;
    };
    for (std::size_t i = 0; i < state_.entities.size() && i < handles_.size(); ++i) {
        const EntityKey key = state_.entities[i]->key;
        places_[key] = i;
        add(key, handles_[i]);
        if (!state_.entities[i]->json.contains("prefab")) continue;
        for (const Entity part : prefab_parts(handles_[i])) {
            const std::string& path = registry.get<PrefabPart>(part).path;
            EntityKey& part_key = part_keys_[{key, path}];
            if (part_key == kNoEntity) {
                part_key = next_key_++;
                parts_[part_key] = {key, path};
            }
            add(part_key, part);
        }
    }
    std::erase_if(state_.selection, [&](EntityKey key) { return !by_key_.contains(key); });
}

Result<void> SceneDocument::load(const Json& scene, AssetId id) {
    if (frozen_) return kFrozen;
    if (Result<void> valid = scenes_->serializer().validate(scene); !valid) return valid;
    State next;
    Json base = scene;
    base.erase("version");
    base.erase("entities");
    next.base = std::make_shared<Json>(std::move(base));
    if (const auto entities = scene.find("entities"); entities != scene.end())
        for (const Json& entity : *entities)
            next.entities.push_back(std::make_shared<EntityRecord>(EntityRecord{next_key_++, entity}));
    const AssetId old_id = id_;
    id_ = id;
    if (Result<void> loaded = load_all(next); !loaded) {
        id_ = old_id;
        if (Result<void> restored = rebuild(); !restored) return restored;
        return loaded;
    }
    ++document_;
    parts_.clear();
    part_keys_.clear();
    made_ids_.clear();  // an ID that is written in the file stays, also when nothing refers to it
    next.revision = next_revision_++;
    saved_revision_ = next.revision;
    state_ = std::move(next);
    undo_.clear();
    redo_.clear();
    merge_key_.clear();
    reindex();
    return {};
}

Json SceneDocument::to_json() const { return scenes_->serializer().save(scenes_->registry(), *state_.base); }

void SceneDocument::mark_saved(AssetId id) {
    id_ = id;
    saved_revision_ = state_.revision;
    merge_key_.clear();
}

Result<void> SceneDocument::rebuild() {
    const Result<void> loaded = load_all(state_);
    if (loaded) reindex();
    return loaded;
}

// --- Changes ---

Result<void> SceneDocument::check_links(const State& state) const {
    std::unordered_map<std::string_view, std::size_t> ids;
    for (std::size_t i = 0; i < state.entities.size(); ++i) {
        const auto id = state.entities[i]->json.find("id");
        if (id == state.entities[i]->json.end() || !id->is_string()) continue;
        if (!ids.emplace(id->get_ref<const std::string&>(), i).second)
            return Error{"the id \"" + id->get<std::string>() + "\" is used twice"};
    }
    constexpr std::size_t kNone = static_cast<std::size_t>(-1);
    std::vector<std::size_t> up(state.entities.size(), kNone);
    for (std::size_t i = 0; i < up.size(); ++i) {
        const auto parent = state.entities[i]->json.find("parent");
        if (parent == state.entities[i]->json.end()) continue;
        const std::string text = parent->is_string() ? parent->get<std::string>() : parent->dump();
        const auto found = ids.find(first_part(text));
        if (found == ids.end()) return Error{"parent: no entity here has the id \"" + text + "\""};
        up[i] = found->second;
    }
    std::vector<std::size_t> reached(up.size(), 0);  // the walk that came past
    for (std::size_t walk = 0; walk < up.size(); ++walk) {
        for (std::size_t i = walk; i != kNone && reached[i] == 0; i = up[i]) {
            reached[i] = walk + 1;
            if (up[i] != kNone && reached[up[i]] == walk + 1)
                return Error{"an entity cannot be below itself: the parents make a circle"};
        }
    }
    return {};
}

Result<void> SceneDocument::connect(const State& state) {
    Registry& registry = scenes_->registry();
    std::unordered_map<std::string, Entity> ids;
    for (std::size_t i = 0; i < state.entities.size(); ++i)
        if (const std::string id = text_of(state.entities[i]->json, "id"); !id.empty()) ids[id] = handles_[i];
    for (std::size_t i = 0; i < state.entities.size(); ++i) {
        const std::string wanted = text_of(state.entities[i]->json, "parent");
        Entity parent;
        if (!wanted.empty()) {
            const std::string_view id = first_part(wanted);
            parent = ids.at(std::string(id));
            if (id.size() < wanted.size()) parent = find_part(registry, parent, wanted.substr(id.size() + 1));
            if (!parent) return Error{"parent: there is no \"" + wanted + "\" any more"};
        }
        if (registry.parent(handles_[i]) == parent) continue;
        if (Result<void> set = registry.set_parent(handles_[i], parent); !set) return set;
    }
    return {};
}

Result<void> SceneDocument::sync(const State& from, const State& to) {
    if (Result<void> linked = check_links(to); !linked) return linked;
    Registry& registry = scenes_->registry();
    const std::size_t common = from.entities.size();
    bool same_order = to.entities.size() >= common && handles_.size() == common;
    for (std::size_t i = 0; same_order && i < common; ++i)
        same_order = from.entities[i]->key == to.entities[i]->key;
    if (!same_order) return load_all(to);

    // An entity that changed is made again. The registry has no gaps and gives out the lowest free index, so it and
    // its parts get the same places again, as long as their number stays the same.
    const auto changed = [&](std::size_t i) { return i >= common || from.entities[i] != to.entities[i]; };
    std::vector<std::size_t> sizes(common, 1);
    for (std::size_t i = 0; i < common; ++i)
        if (changed(i)) sizes[i] += prefab_parts(handles_[i]).size();
    // Destroying an entity destroys what is below it, so the others leave it first; connect() puts them back.
    for (std::size_t i = 0; registry.has_hierarchy() && i < common; ++i)
        if (const Entity parent = registry.parent(handles_[i]);
            parent && (changed(i) || changed(places_.at(owner(key_of(parent))))))
            if (Result<void> r = registry.set_parent(handles_[i], kNullEntity); !r) return r;
    std::vector<std::uint32_t> places(common, 0);
    for (std::size_t i = 0; i < common; ++i) {
        if (!changed(i)) continue;
        places[i] = handles_[i].index;
        registry.destroy(handles_[i]);
    }
    for (std::size_t i = 0; i < to.entities.size(); ++i) {
        if (!changed(i)) continue;
        const std::size_t size_before = registry.size();
        const std::size_t place = i < common ? places[i] : size_before;
        Json json = to.entities[i]->json;
        json.erase("parent");  // its parent may not be there yet
        Result<Entity> created = scenes_->serializer().create_entity(registry, json);
        if (!created) return Error{created.error()};
        const std::size_t size = registry.size() - size_before;
        if (created.value().index != place || (i < common && size != sizes[i])) return load_all(to);
        if (i < common)
            handles_[i] = created.value();
        else
            handles_.push_back(created.value());
    }
    return connect(to);
}

Result<void> SceneDocument::commit(State next, std::string label, std::string merge_key) {
    if (frozen_) return kFrozen;
    if (Result<void> done = sync(state_, next); !done) {
        if (Result<void> restored = rebuild(); !restored)
            return Error{done.error() + "; the scene could not be restored: " + restored.error()};
        return done;
    }
    next.revision = next_revision_++;
    const bool merge = !merge_key.empty() && merge_key == merge_key_ && !undo_.empty() && redo_.empty();
    if (!merge) {
        undo_.push_back({std::move(label), std::move(state_)});
        if (undo_.size() > kMaxUndo) undo_.erase(undo_.begin());
    }
    redo_.clear();
    state_ = std::move(next);
    merge_key_ = std::move(merge_key);
    reindex();
    return {};
}

Result<void> SceneDocument::undo() {
    if (frozen_) return kFrozen;
    if (undo_.empty()) return {};
    Step step = undo_.back();
    if (Result<void> done = sync(state_, step.state); !done) {
        if (Result<void> restored = rebuild(); !restored) return restored;
        return done;
    }
    undo_.pop_back();
    redo_.push_back({std::move(step.label), std::move(state_)});
    state_ = std::move(step.state);
    merge_key_.clear();
    reindex();
    return {};
}

Result<void> SceneDocument::redo() {
    if (frozen_) return kFrozen;
    if (redo_.empty()) return {};
    Step step = redo_.back();
    if (Result<void> done = sync(state_, step.state); !done) {
        if (Result<void> restored = rebuild(); !restored) return restored;
        return done;
    }
    redo_.pop_back();
    undo_.push_back({std::move(step.label), std::move(state_)});
    state_ = std::move(step.state);
    merge_key_.clear();
    reindex();
    return {};
}

void SceneDocument::edit_record(State& state, std::size_t index, const std::function<void(Json&)>& change) {
    const RecordPtr& old = state.entities[index];
    Json json = old->json;
    change(json);
    if (json != old->json)
        state.entities[index] = std::make_shared<EntityRecord>(EntityRecord{old->key, std::move(json)});
}

Result<void> SceneDocument::edit(const std::vector<EntityKey>& keys, std::string label, std::string merge_key,
                                 const Change& change) {
    State next = state_;
    for (const EntityKey key : keys) {
        const auto index = index_of(owner(key));
        if (!index || !contains(key)) return Error{"the entity does not exist any more"};
        edit_record(next, *index, [&](Json& json) {
            if (!is_part(key)) return change(json, key);
            const std::string path = part_path(key);
            Json& overrides = child(json, "overrides");
            Json part = overrides.value(path, Json::object());
            change(part, key);
            if (const auto it = part.find("components"); it != part.end() && it->empty()) part.erase(it);
            if (part.empty())
                overrides.erase(path);
            else
                overrides[path] = std::move(part);
            if (overrides.empty()) json.erase("overrides");
        });
    }
    if (next.entities == state_.entities) return {};
    return commit(std::move(next), std::move(label), std::move(merge_key));
}

// --- Parents ---

std::string SceneDocument::free_id(const State& state, const std::string& wanted) const {
    std::string id;
    for (const char c : wanted) {
        const bool allowed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                             c == '-' || c == '.';
        if (allowed)
            id += c;
        else if (!id.empty() && id.back() != '_')
            id += '_';
    }
    if (id.find_first_not_of('_') == std::string::npos) id = "entity";
    std::unordered_set<std::string> used;
    for (const RecordPtr& record : state.entities)
        used.insert(text_of(record->json, "id"));
    if (!used.contains(id)) return id;
    for (int number = 2;; ++number)
        if (const std::string next = id + "_" + std::to_string(number); !used.contains(next)) return next;
}

std::string SceneDocument::reference(State& state, EntityKey key) {
    const EntityKey entry = owner(key);
    const auto record =
        std::find_if(state.entities.begin(), state.entities.end(), [&](const RecordPtr& r) { return r->key == entry; });
    std::string id = text_of((*record)->json, "id");
    if (id.empty()) {
        id = free_id(state, name(entry));
        made_ids_.insert(id);
        edit_record(state, static_cast<std::size_t>(record - state.entities.begin()),
                    [&](Json& json) { json["id"] = id; });
    }
    return is_part(key) ? id + "/" + part_path(key) : id;
}

void SceneDocument::drop_unused_ids(State& state) const {
    std::unordered_set<std::string> used;
    for (const RecordPtr& record : state.entities)
        used.insert(std::string(first_part(text_of(record->json, "parent"))));
    for (std::size_t i = 0; i < state.entities.size(); ++i) {
        const std::string id = text_of(state.entities[i]->json, "id");
        if (!id.empty() && made_ids_.contains(id) && !used.contains(id))
            edit_record(state, i, [](Json& json) { json.erase("id"); });
    }
}

std::size_t SceneDocument::end_of_subtree(const State& state, EntityKey key) const {
    const EntityKey top = owner(key);
    std::size_t end = 0;
    for (std::size_t i = 0; i < state.entities.size(); ++i)
        if (state.entities[i]->key == top || is_below(state.entities[i]->key, key)) end = i + 1;
    return end;
}

void SceneDocument::store_local(Json& entity, const Transform& before, const Transform& after,
                                TransformFields fields) const {
    const auto store = [&](bool wanted, const char* field, Vec3 old, Vec3 value) {
        if (wanted && !nearly(old, value)) child(child(entity, "components"), "Transform")[field] = value;
    };
    store(fields.position, "position", before.position, after.position);
    store(fields.rotation, "rotation", before.rotation, after.rotation);
    store(fields.scale, "scale", before.scale, after.scale);
}

Result<void> SceneDocument::move_in_tree(const std::vector<EntityKey>& keys, EntityKey parent, EntityKey before) {
    const Registry& registry = scenes_->registry();
    const std::vector<EntityKey> moved = top_level(keys);
    if (moved.empty()) return {};
    if (parent != kNoEntity && !contains(parent)) return Error{"the entity does not exist any more"};
    for (const EntityKey key : moved) {
        if (is_part(key)) return part_error(key);
        if (key == parent || is_below(parent, key))
            return Error{describe(key) + " cannot be placed below " +
                         (key == parent ? std::string("itself") : describe(parent) + ", which is below it already")};
    }
    // Another entity to put them in front of, when the wanted one is moved too.
    if (before != kNoEntity) {
        const Entity up = entity(parent);
        std::vector<EntityKey> siblings;
        if (parent != kNoEntity)
            for (const Entity e : registry.children(up))
                siblings.push_back(key_of(e));
        else
            for (const RecordPtr& record : state_.entities)
                if (this->parent(record->key) == kNoEntity) siblings.push_back(record->key);
        auto place = std::find(siblings.begin(), siblings.end(), before);
        while (place != siblings.end() && std::find(moved.begin(), moved.end(), *place) != moved.end())
            ++place;
        before = place == siblings.end() ? kNoEntity : *place;
    }

    State next = state_;
    bool parents_change = false;
    const Transform parent_world = world(parent);
    for (const EntityKey key : moved) {
        if (this->parent(key) == parent) continue;
        parents_change = true;
        const std::string wanted = parent == kNoEntity ? std::string() : reference(next, parent);
        edit_record(next, *index_of(key), [&](Json& json) {
            if (wanted.empty())
                json.erase("parent");
            else
                json["parent"] = wanted;
            const Transform* local = registry.try_get<Transform>(entity(key));
            if (!local) return;
            const Transform place = world(key);
            Transform next_local = wanted.empty() ? place : relative(parent_world, place);
            if (dimension() == Dimension::Three)
                next_local = {tidy(next_local.position), tidy(next_local.rotation, 1e-3f), tidy(next_local.scale)};
            store_local(json, *local, next_local, {true, true, true});
        });
    }
    // The entries below go along, so that a file reads from top to bottom.
    std::vector<RecordPtr> block;
    const auto goes = [&](const RecordPtr& record) {
        return std::any_of(moved.begin(), moved.end(),
                           [&](EntityKey key) { return record->key == key || is_below(record->key, key); });
    };
    std::copy_if(next.entities.begin(), next.entities.end(), std::back_inserter(block), goes);
    std::erase_if(next.entities, goes);
    std::size_t place = next.entities.size();
    if (before != kNoEntity) {
        const EntityKey entry = owner(before);
        for (std::size_t i = 0; i < next.entities.size(); ++i)
            if (next.entities[i]->key == entry) place = is_part(before) ? i + 1 : i;
    } else if (parent != kNoEntity) {
        place = end_of_subtree(next, parent);
    }
    next.entities.insert(next.entities.begin() + static_cast<std::ptrdiff_t>(place), block.begin(), block.end());
    if (next.entities == state_.entities) return {};
    drop_unused_ids(next);
    return commit(std::move(next), parents_change ? "Change parent" : "Change order");
}

std::string SceneDocument::unique_name(const std::string& wanted, const State& state) const {
    std::unordered_set<std::string> used;
    for (const RecordPtr& record : state.entities)
        if (const auto it = record->json.find("name"); it != record->json.end() && it->is_string())
            used.insert(it->get<std::string>());
    for (const Entity e : handles_)
        if (const Name* name = scenes_->registry().try_get<Name>(e)) used.insert(name->value);
    if (!used.contains(wanted)) return wanted;
    // "tank 2" becomes "tank 3", not "tank 2 2".
    std::string stem = wanted;
    const std::size_t digits = stem.find_last_not_of("0123456789");
    if (digits != std::string::npos && digits + 1 < stem.size() && stem[digits] == ' ') stem.resize(digits);
    for (int number = 2;; ++number) {
        std::string candidate = stem + " " + std::to_string(number);
        if (!used.contains(candidate)) return candidate;
    }
}

Result<EntityKey> SceneDocument::create(Json entity, std::string label, EntityKey parent,
                                        const std::vector<Json>& below) {
    State next = state_;
    if (const auto it = entity.find("name"); it != entity.end() && it->is_string() && !it->get<std::string>().empty())
        *it = unique_name(it->get<std::string>(), state_);
    std::size_t place = next.entities.size();
    if (parent != kNoEntity) {
        if (!contains(parent)) return Error{"the entity does not exist any more"};
        entity["parent"] = reference(next, parent);
        place = end_of_subtree(next, parent);
    }
    const EntityKey key = next_key_++;
    next.entities.insert(next.entities.begin() + static_cast<std::ptrdiff_t>(place),
                         std::make_shared<EntityRecord>(EntityRecord{key, std::move(entity)}));
    if (!below.empty()) {
        // The registry does not know the new entity yet, so reference() cannot name it.
        const std::string id = free_id(next, text_of(next.entities[place]->json, "name"));
        made_ids_.insert(id);
        edit_record(next, place, [&](Json& json) { json["id"] = id; });
        for (Json child : below) {
            child["parent"] = id;
            next.entities.insert(next.entities.begin() + static_cast<std::ptrdiff_t>(++place),
                                 std::make_shared<EntityRecord>(EntityRecord{next_key_++, std::move(child)}));
        }
    }
    next.selection = {key};
    if (Result<void> done = commit(std::move(next), std::move(label)); !done) return Error{done.error()};
    return key;
}

Clipboard SceneDocument::copy(const std::vector<EntityKey>& keys) const {
    const SceneSerializer& serializer = scenes_->serializer();
    Clipboard result;
    result.document = document_;
    const std::vector<EntityKey> top = top_level(keys);
    const auto add = [&](Json entity, EntityKey key) {
        result.entities.push_back(std::move(entity));
        result.world.push_back(has_component(key, "Transform") ? std::optional(world(key)) : std::nullopt);
    };
    for (const RecordPtr& record : state_.entities)
        if (std::any_of(top.begin(), top.end(), [&](EntityKey key) {
                return !is_part(key) && (record->key == key || is_below(record->key, key));
            }))
            add(record->json, record->key);

    // A part of a prefab becomes an ordinary entity.
    for (const EntityKey key : top) {
        if (!is_part(key)) continue;
        Json instance = find(owner(key))->json;
        instance.erase("parent");
        Registry alone;
        const Result<Entity> made = serializer.create_entity(alone, instance);
        const Entity part = made ? find_part(alone, made.value(), part_path(key)) : kNullEntity;
        if (!part) continue;
        const std::string root_id = "copied/" + std::to_string(key);  // cannot be the id of anything else
        const std::vector<Json> entries = entries_of(serializer.make_prefab(alone, part), root_id);
        const std::size_t root = result.entities.size();
        std::unordered_set<std::string> ids;
        for (const Json& entry : entries) {
            ids.insert(text_of(entry, "id"));
            add(entry, key);
        }
        for (const RecordPtr& record : state_.entities) {
            if (!is_below(record->key, key)) continue;
            Json entry = record->json;
            const EntityKey up = parent(record->key);
            if (is_part(up) && owner(up) == owner(key)) {
                const std::string path = part_path(up), last = path.substr(path.rfind('/') + 1);
                result.entities[root]["id"] = root_id;
                entry["parent"] = up != key && ids.contains(last) ? last : root_id;
            }
            add(entry, record->key);
        }
    }
    return result;
}

Result<std::vector<EntityKey>> SceneDocument::paste(const Clipboard& copied, Vec3 offset, std::string label) {
    std::vector<EntityKey> keys;
    if (copied.empty()) return keys;
    State next = state_;
    std::unordered_set<std::string> copied_ids, wanted_ids, known_ids;
    for (const Json& entity : copied.entities) {
        copied_ids.insert(text_of(entity, "id"));
        const std::string up = text_of(entity, "parent");
        wanted_ids.insert(up);
        wanted_ids.insert(std::string(first_part(up)));
    }
    copied_ids.erase("");
    for (const RecordPtr& record : state_.entities)
        known_ids.insert(text_of(record->json, "id"));
    std::unordered_map<std::string, std::string> new_ids;
    std::vector<EntityKey> top;
    for (std::size_t i = 0; i < copied.entities.size(); ++i) {
        Json entity = copied.entities[i];
        // Only entities that something refers to need an ID, and it has to be a new one.
        if (const std::string id = text_of(entity, "id"); !id.empty()) {
            entity.erase("id");
            if (wanted_ids.contains(id)) {
                const std::string own_name = text_of(entity, "name");
                const std::string base = id.find('/') == std::string::npos ? id : own_name;
                new_ids[id] = free_id(next, base);
                made_ids_.insert(new_ids[id]);
                entity["id"] = new_ids[id];
            }
        }
        const std::string up = text_of(entity, "parent");
        // The root of a copied part has a '/' in its made up id.
        const std::string up_id = copied_ids.contains(up) ? up : std::string(first_part(up));
        const bool inside = !up.empty() && copied_ids.contains(up_id);
        keys.push_back(next_key_++);
        if (!inside) {
            top.push_back(keys.back());
            if (const std::string name = text_of(entity, "name"); !name.empty())
                entity["name"] = unique_name(name, next);
            if (!up.empty() && (copied.document != document_ || !known_ids.contains(up_id))) {
                entity.erase("parent");
                if (copied.world[i]) store_local(entity, kUnknownPlace, *copied.world[i], {true, true, true});
            }
            const Json* position = find_path(entity, "components", "Transform");
            if (position && position->is_object() && position->contains("position") && offset != Vec3{}) {
                Vec3 value;
                try {
                    (*position)["position"].get_to(value);
                } catch (const Json::exception&) { return Error{"the copied entity has an invalid position"}; }
                entity["components"]["Transform"]["position"] = value + offset;
            }
        }
        next.entities.push_back(std::make_shared<EntityRecord>(EntityRecord{keys.back(), std::move(entity)}));
    }
    // Children can be listed before their parents, so the new names of the parents are known only now.
    for (std::size_t i = next.entities.size() - keys.size(); i < next.entities.size(); ++i)
        edit_record(next, i, [&](Json& entity) {
            const std::string up = text_of(entity, "parent");
            const std::string id = new_ids.contains(up) ? up : std::string(first_part(up));
            if (const auto it = new_ids.find(id); it != new_ids.end())
                entity["parent"] = it->second + up.substr(id.size());
        });
    next.selection = top;
    if (Result<void> done = commit(std::move(next), std::move(label)); !done) return Error{done.error()};
    return top;
}

Result<void> SceneDocument::duplicate(const std::vector<EntityKey>& keys, Vec3 offset) {
    if (Result<std::vector<EntityKey>> done = paste(copy(keys), offset, "Duplicate"); !done) return Error{done.error()};
    return {};
}

Result<void> SceneDocument::remove(const std::vector<EntityKey>& keys) {
    State next = state_;
    const std::vector<EntityKey> top = top_level(keys);
    const auto goes = [&](EntityKey key) {
        return std::any_of(top.begin(), top.end(), [&](EntityKey t) { return key == t || is_below(key, t); });
    };
    for (const EntityKey key : top)
        if (is_part(key))
            edit_record(next, *index_of(owner(key)),
                        [&](Json& json) { child(json, "overrides")[part_path(key)] = nullptr; });
    std::erase_if(next.entities, [&](const RecordPtr& record) { return goes(record->key); });
    std::erase_if(next.selection, goes);
    if (next.entities == state_.entities) return {};
    drop_unused_ids(next);
    return commit(std::move(next), "Delete");
}

Result<void> SceneDocument::rename(EntityKey key, const std::string& name) {
    return edit({key}, "Rename", {}, [&](Json& entity, EntityKey) {
        if (name.empty())
            entity.erase("name");
        else
            entity["name"] = name;
    });
}

Result<void> SceneDocument::set_tags(EntityKey key, const std::vector<std::string>& tags) {
    return edit({key}, "Change tags", {}, [&](Json& entity, EntityKey) {
        // An instance must be able to have no tags although its prefab has some.
        if (tags.empty() && !from_prefab(key))
            entity.erase("tags");
        else
            entity["tags"] = tags;
    });
}

Result<void> SceneDocument::reorder(EntityKey key, std::size_t index) {
    const auto from = index_of(key);
    if (!from) return Error{"the entity does not exist any more"};
    index = std::min(index, state_.entities.size() - 1);
    if (*from == index) return {};
    State next = state_;
    RecordPtr record = next.entities[*from];
    next.entities.erase(next.entities.begin() + static_cast<std::ptrdiff_t>(*from));
    next.entities.insert(next.entities.begin() + static_cast<std::ptrdiff_t>(index), std::move(record));
    return commit(std::move(next), "Change order");
}

bool SceneDocument::prefab_has(EntityKey key, const std::string& component) const {
    const AssetId id = prefab(owner(key));
    if (id.empty()) return false;
    if (!is_part(key)) {
        const AssetHandle<PrefabAsset> prefab = assets_->load_now<PrefabAsset>(id);
        return prefab && find_path(prefab->document, "components", component);
    }
    Registry alone;
    const Result<Entity> made = scenes_->serializer().spawn_prefab(alone, id, Json::object());
    const Entity part = made ? find_part(alone, made.value(), part_path(key)) : kNullEntity;
    return part && components_->find(component)->has(alone, part);
}

Result<void> SceneDocument::add_component(const std::vector<EntityKey>& keys, const std::string& component) {
    if (!components_->find(component)) return Error{"there is no component \"" + component + "\""};
    return edit(keys, "Add " + component, {}, [&](Json& entity, EntityKey key) {
        Json& components = child(entity, "components");
        const auto it = components.find(component);
        if (it != components.end() && !it->is_null()) return;
        if (prefab_has(key, component))
            components.erase(component);
        else
            components[component] = Json::object();
    });
}

Result<void> SceneDocument::remove_component(const std::vector<EntityKey>& keys, const std::string& component) {
    if (!components_->find(component)) return Error{"there is no component \"" + component + "\""};
    return edit(keys, "Remove " + component, {}, [&](Json& entity, EntityKey key) {
        if (prefab_has(key, component))
            child(entity, "components")[component] = nullptr;
        else if (entity.contains("components"))
            entity["components"].erase(component);
    });
}

Result<void> SceneDocument::set_field(const std::vector<EntityKey>& keys, const std::string& component,
                                      const std::string& field, const Json& value, std::string merge_key) {
    return edit(keys, "Change " + component + "." + field, std::move(merge_key),
                [&](Json& entity, EntityKey) { child(child(entity, "components"), component)[field] = value; });
}

Result<void> SceneDocument::set_fields(const std::vector<EntityKey>& keys, const std::string& component,
                                       const Json& values, std::string label) {
    return edit(keys, std::move(label), {},
                [&](Json& entity, EntityKey) { child(child(entity, "components"), component).update(values); });
}

Result<void> SceneDocument::set_element(const std::vector<EntityKey>& keys, const std::string& component,
                                        const std::string& field, std::size_t element, const Json& value,
                                        std::string merge_key) {
    const ComponentInfo* info = components_->find(component);
    const FieldInfo* field_info = info ? info->find_field(field) : nullptr;
    if (!field_info) return Error{"there is no field " + component + "." + field};
    const Registry& registry = scenes_->registry();
    std::vector<Json> values;
    for (const EntityKey key : keys) {
        const void* data = info->const_data(registry, entity(key));
        if (!data) return Error{"an entity has no " + component};
        values.push_back(field_info->get(data));
        if (!values.back().is_array() || element >= values.back().size())
            return Error{component + "." + field + " has no element " + std::to_string(element)};
        values.back()[element] = value;
    }
    std::size_t next = 0;
    return edit(keys, "Change " + component + "." + field, std::move(merge_key), [&](Json& entity, EntityKey) {
        child(child(entity, "components"), component)[field] = values[next++];
    });
}

Result<void> SceneDocument::reset_field(const std::vector<EntityKey>& keys, const std::string& component,
                                        const std::string& field) {
    return edit(keys, "Reset " + component + "." + field, {}, [&](Json& entity, EntityKey key) {
        const Json* values = find_path(entity, "components", component);
        if (!values || !values->is_object()) return;
        Json& components = entity["components"];
        components[component].erase(field);
        if (components[component].empty() && prefab_has(key, component)) components.erase(component);
    });
}

Result<void> SceneDocument::set_property(EntityKey key, const std::string& name, const std::optional<Json>& value,
                                         std::string merge_key) {
    return edit({key}, "Change property " + name, std::move(merge_key), [&](Json& entity, EntityKey) {
        Json& script = child(child(entity, "components"), "Script");
        if (value) {
            child(script, "properties")[name] = *value;
        } else if (script.contains("properties")) {
            script["properties"].erase(name);
            if (script["properties"].empty()) script.erase("properties");
        }
    });
}

Result<void> SceneDocument::set_positions(const std::vector<std::pair<EntityKey, Vec2>>& positions,
                                          std::string merge_key) {
    std::vector<EntityKey> keys;
    std::unordered_map<EntityKey, Vec3> values;
    const Registry& registry = scenes_->registry();
    for (const auto& [key, position] : positions) {
        const Transform* local = registry.try_get<Transform>(entity(key));
        if (!local) continue;
        keys.push_back(key);
        Vec3& value = values[key];
        value = {position.x, position.y, local->position.z};
        if (const EntityKey up = parent(key); up != kNoEntity) {
            Transform place = world(key);
            place.position = {position.x, position.y, place.position.z};
            value = relative(world(up), place).position;
        }
    }
    return edit(keys, "Move", std::move(merge_key), [&](Json& entity, EntityKey key) {
        child(child(entity, "components"), "Transform")["position"] = values[key];
    });
}

Result<void> SceneDocument::move(const std::vector<EntityKey>& keys, Vec2 delta, std::string merge_key) {
    std::vector<std::pair<EntityKey, Vec2>> positions;
    for (const EntityKey key : top_level(keys))
        positions.emplace_back(key, position(key) + delta);
    return set_positions(positions, std::move(merge_key));
}

Result<void> SceneDocument::set_world(const std::vector<std::pair<EntityKey, Transform>>& places,
                                      TransformFields fields, std::string label, std::string merge_key) {
    std::vector<EntityKey> keys;
    std::unordered_map<EntityKey, Transform> locals;
    const Registry& registry = scenes_->registry();
    for (const auto& [key, place] : places) {
        if (!registry.has<Transform>(entity(key))) continue;
        keys.push_back(key);
        const EntityKey up = parent(key);
        Transform local = up == kNoEntity ? place : relative(world(up), place);
        if (up != kNoEntity && dimension() == Dimension::Three)
            local = {tidy(local.position), tidy(local.rotation, 1e-3f), tidy(local.scale)};
        locals[key] = local;
    }
    return edit(keys, std::move(label), std::move(merge_key), [&](Json& json, EntityKey key) {
        store_local(json, registry.get<Transform>(entity(key)), locals[key], fields);
    });
}

Result<void> SceneDocument::replace(EntityKey key, Json entity, std::string label) {
    const auto index = index_of(key);
    if (!index) return is_part(key) ? part_error(key) : Error{"the entity does not exist any more"};
    State next = state_;
    for (const char* kept : {"parent", "id"})
        if (const auto it = state_.entities[*index]->json.find(kept); it != state_.entities[*index]->json.end())
            entity[kept] = *it;
    edit_record(next, *index, [&](Json& json) { json = std::move(entity); });
    std::erase_if(next.entities, [&](const RecordPtr& record) { return is_below(record->key, key); });
    drop_unused_ids(next);
    next.selection = {key};
    return commit(std::move(next), std::move(label));
}

Result<void> SceneDocument::unlink(EntityKey instance) {
    const auto index = index_of(instance);
    if (!index || prefab(instance).empty()) return Error{"this entity was not made from a prefab"};
    const SceneSerializer& serializer = scenes_->serializer();
    // The instance alone, without what the scene adds below it.
    const Json old = state_.entities[*index]->json;
    Json json = old;
    json.erase("parent");
    Registry alone;
    const Result<Entity> made = serializer.create_entity(alone, json);
    if (!made) return Error{made.error()};
    State next = state_;
    const bool has_parts = !alone.children(made.value()).empty();
    const std::string root_id = has_parts ? reference(next, instance) : text_of(old, "id");
    std::vector<Json> entries = entries_of(serializer.make_prefab(alone, made.value()), root_id);
    if (!root_id.empty()) entries[0]["id"] = root_id;
    if (old.contains("parent")) entries[0]["parent"] = old["parent"];

    std::vector<RecordPtr> parts;
    std::unordered_map<std::string, std::string> new_ids;  // of the parts, which had names of their own
    State names = next;  // to find free IDs
    for (std::size_t i = 1; i < entries.size(); ++i) {
        const std::string part = text_of(entries[i], "id");
        new_ids[part] = free_id(names, part);
        made_ids_.insert(new_ids[part]);
        entries[i]["id"] = new_ids[part];
        names.entities.push_back(std::make_shared<EntityRecord>(EntityRecord{kNoEntity, entries[i]}));
    }
    for (std::size_t i = 1; i < entries.size(); ++i) {
        if (const std::string up = text_of(entries[i], "parent"); up != root_id) {
            const std::string id(first_part(up));
            entries[i]["parent"] = new_ids.at(id) + up.substr(id.size());
        }
        parts.push_back(std::make_shared<EntityRecord>(EntityRecord{next_key_++, std::move(entries[i])}));
    }
    // What the scene put below a part stays there.
    for (std::size_t i = 0; i < next.entities.size(); ++i)
        edit_record(next, i, [&](Json& entity) {
            const std::string up = text_of(entity, "parent");
            if (!up.starts_with(root_id + "/") || root_id.empty()) return;
            const std::string path = up.substr(root_id.size() + 1), id(first_part(path));
            if (const auto it = new_ids.find(id); it != new_ids.end())
                entity["parent"] = it->second + path.substr(id.size());
        });
    edit_record(next, *index, [&](Json& entity) { entity = std::move(entries[0]); });
    next.entities.insert(next.entities.begin() + static_cast<std::ptrdiff_t>(*index) + 1, parts.begin(), parts.end());
    drop_unused_ids(next);
    return commit(std::move(next), "Unlink prefab");
}

std::vector<std::string> SceneDocument::preload() const {
    std::vector<std::string> assets;
    if (const auto it = state_.base->find("preload"); it != state_.base->end() && it->is_array())
        for (const Json& asset : *it)
            if (asset.is_string()) assets.push_back(asset.get<std::string>());
    return assets;
}

Result<void> SceneDocument::set_preload(const std::vector<std::string>& assets) {
    State next = state_;
    Json base = *state_.base;
    if (assets.empty())
        base.erase("preload");
    else
        base["preload"] = assets;
    if (base == *state_.base) return {};
    next.base = std::make_shared<Json>(std::move(base));
    if (Result<void> valid = scenes_->serializer().validate(full_scene(next)); !valid) return valid;
    return commit(std::move(next), "Change preload list");
}

// --- Selection ---

bool SceneDocument::selected(EntityKey key) const {
    return std::find(state_.selection.begin(), state_.selection.end(), key) != state_.selection.end();
}

void SceneDocument::select(EntityKey key) {
    set_selection(key == kNoEntity ? std::vector<EntityKey>{} : std::vector<EntityKey>{key});
}

void SceneDocument::toggle(EntityKey key) {
    std::vector<EntityKey> keys = state_.selection;
    if (std::erase(keys, key) == 0) keys.push_back(key);
    set_selection(std::move(keys));
}

void SceneDocument::select_range(EntityKey to, const std::vector<EntityKey>& order) {
    std::vector<EntityKey> list = order;
    if (list.empty())
        for (const RecordPtr& record : state_.entities)
            list.push_back(record->key);
    const auto first = std::find(list.begin(), list.end(), primary());
    const auto last = std::find(list.begin(), list.end(), to);
    if (last == list.end()) return;
    if (first == list.end()) return select(to);
    std::vector<EntityKey> keys;
    for (auto i = first; i != last; first < last ? ++i : --i)
        keys.push_back(*i);
    keys.push_back(to);
    set_selection(std::move(keys));
}

void SceneDocument::set_selection(std::vector<EntityKey> keys) {
    std::erase_if(keys, [&](EntityKey key) { return !contains(key); });
    if (keys == state_.selection) return;
    state_.selection = std::move(keys);
    merge_key_.clear();
}

}  // namespace maze::editor

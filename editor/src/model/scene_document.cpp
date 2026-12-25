#include "model/scene_document.hpp"

#include <algorithm>
#include <unordered_set>

#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/scene/scene_manager.hpp"

namespace maze::editor {

namespace {

const Error kFrozen{"stop the game first: the scene cannot be changed while it runs"};
constexpr std::size_t kMaxUndo = 500;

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

}  // namespace

SceneDocument::SceneDocument(SceneManager& scenes, AssetManager& assets, const ComponentRegistry& components)
    : scenes_(&scenes), assets_(&assets), components_(&components) {}

std::optional<std::size_t> SceneDocument::index_of(EntityKey key) const {
    for (std::size_t i = 0; i < state_.entities.size(); ++i)
        if (state_.entities[i]->key == key) return i;
    return std::nullopt;
}

const EntityRecord* SceneDocument::find(EntityKey key) const {
    const auto index = index_of(key);
    return index ? state_.entities[*index].get() : nullptr;
}

Entity SceneDocument::entity(EntityKey key) const {
    const auto index = index_of(key);
    return index && *index < handles_.size() ? handles_[*index] : kNullEntity;
}

EntityKey SceneDocument::key_of(Entity entity) const {
    const auto it = std::find(handles_.begin(), handles_.end(), entity);
    return it == handles_.end() ? kNoEntity : state_.entities[static_cast<std::size_t>(it - handles_.begin())]->key;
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
    const EntityRecord* record = find(key);
    if (!record || !record->json.contains("prefab")) return false;
    const Json* values = find_path(record->json, "components", component);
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
    const Transform* transform = scenes_->registry().try_get<Transform>(entity(key));
    return transform ? transform->position.xy() : Vec2{};
}

// --- Loading and saving ---

Json SceneDocument::full_scene(const State& state) const {
    Json scene = *state.base;
    scene["version"] = kSceneVersion;
    Json entities = Json::array();
    for (const RecordPtr& record : state.entities)
        entities.push_back(record->json);
    scene["entities"] = std::move(entities);
    return scene;
}

Result<void> SceneDocument::load_all(const State& state) {
    if (Result<void> loaded = scenes_->load_document(full_scene(state), id_); !loaded) return loaded;
    // Loading creates the entities in file order.
    handles_ = scenes_->registry().entities();
    if (handles_.size() != state.entities.size()) return Error{"the scene has an unexpected number of entities"};
    return {};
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
        if (Result<void> restored = load_all(state_); !restored) return restored;
        return loaded;
    }
    next.revision = next_revision_++;
    saved_revision_ = next.revision;
    state_ = std::move(next);
    undo_.clear();
    redo_.clear();
    merge_key_.clear();
    return {};
}

Json SceneDocument::to_json() const { return scenes_->serializer().save(scenes_->registry(), *state_.base); }

void SceneDocument::mark_saved(AssetId id) {
    id_ = id;
    saved_revision_ = state_.revision;
    merge_key_.clear();
}

Result<void> SceneDocument::rebuild() { return load_all(state_); }

// --- Changes ---

Result<void> SceneDocument::sync(const State& from, const State& to) {
    Registry& registry = scenes_->registry();
    const std::size_t common = from.entities.size();
    bool same_order = to.entities.size() >= common && handles_.size() == common;
    for (std::size_t i = 0; same_order && i < common; ++i)
        same_order = from.entities[i]->key == to.entities[i]->key;
    if (!same_order) return load_all(to);

    // The registry has no gaps, so a destroyed entity's index is the next one given out: the order stays.
    for (std::size_t i = 0; i < to.entities.size(); ++i) {
        if (i < common) {
            if (from.entities[i] == to.entities[i]) continue;
            registry.destroy(handles_[i]);
        }
        Result<Entity> created = scenes_->serializer().create_entity(registry, to.entities[i]->json);
        if (!created) return Error{created.error()};
        if (created.value().index != i) return load_all(to);
        if (i < common)
            handles_[i] = created.value();
        else
            handles_.push_back(created.value());
    }
    return {};
}

Result<void> SceneDocument::commit(State next, std::string label, std::string merge_key) {
    if (frozen_) return kFrozen;
    if (Result<void> done = sync(state_, next); !done) {
        if (Result<void> restored = load_all(state_); !restored)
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
    return {};
}

Result<void> SceneDocument::undo() {
    if (frozen_) return kFrozen;
    if (undo_.empty()) return {};
    Step step = undo_.back();
    if (Result<void> done = sync(state_, step.state); !done) {
        if (Result<void> restored = load_all(state_); !restored) return restored;
        return done;
    }
    undo_.pop_back();
    redo_.push_back({std::move(step.label), std::move(state_)});
    state_ = std::move(step.state);
    merge_key_.clear();
    return {};
}

Result<void> SceneDocument::redo() {
    if (frozen_) return kFrozen;
    if (redo_.empty()) return {};
    Step step = redo_.back();
    if (Result<void> done = sync(state_, step.state); !done) {
        if (Result<void> restored = load_all(state_); !restored) return restored;
        return done;
    }
    redo_.pop_back();
    undo_.push_back({std::move(step.label), std::move(state_)});
    state_ = std::move(step.state);
    merge_key_.clear();
    return {};
}

Result<void> SceneDocument::edit(const std::vector<EntityKey>& keys, std::string label, std::string merge_key,
                                 const std::function<void(Json&)>& change) {
    State next = state_;
    bool changed = false;
    for (const EntityKey key : keys) {
        const auto index = index_of(key);
        if (!index) return Error{"the entity does not exist any more"};
        Json json = next.entities[*index]->json;
        change(json);
        if (json == next.entities[*index]->json) continue;
        next.entities[*index] = std::make_shared<EntityRecord>(EntityRecord{key, std::move(json)});
        changed = true;
    }
    if (!changed) return {};
    return commit(std::move(next), std::move(label), std::move(merge_key));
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

Result<EntityKey> SceneDocument::create(Json entity, std::string label) {
    State next = state_;
    if (const auto it = entity.find("name"); it != entity.end() && it->is_string() && !it->get<std::string>().empty())
        *it = unique_name(it->get<std::string>(), state_);
    const EntityKey key = next_key_++;
    next.entities.push_back(std::make_shared<EntityRecord>(EntityRecord{key, std::move(entity)}));
    next.selection = {key};
    if (Result<void> done = commit(std::move(next), std::move(label)); !done) return Error{done.error()};
    return key;
}

Result<std::vector<EntityKey>> SceneDocument::paste(const std::vector<Json>& entities, Vec2 offset, std::string label) {
    std::vector<EntityKey> keys;
    if (entities.empty()) return keys;
    State next = state_;
    for (Json entity : entities) {
        if (const auto it = entity.find("name");
            it != entity.end() && it->is_string() && !it->get<std::string>().empty())
            *it = unique_name(it->get<std::string>(), next);
        const Json* position = nullptr;
        if (const Json* transform = find_path(entity, "components", "Transform"); transform && transform->is_object())
            if (const auto it = transform->find("position"); it != transform->end()) position = &*it;
        if (position) {
            Vec3 value;
            try {
                position->get_to(value);
            } catch (const Json::exception&) { return Error{"the copied entity has an invalid position"}; }
            value.x += offset.x;
            value.y += offset.y;
            entity["components"]["Transform"]["position"] = value;
        }
        keys.push_back(next_key_);
        next.entities.push_back(std::make_shared<EntityRecord>(EntityRecord{next_key_++, std::move(entity)}));
    }
    next.selection = keys;
    if (Result<void> done = commit(std::move(next), std::move(label)); !done) return Error{done.error()};
    return keys;
}

Result<void> SceneDocument::duplicate(const std::vector<EntityKey>& keys, Vec2 offset) {
    std::vector<Json> copies;
    for (const RecordPtr& record : state_.entities)  // in list order
        if (std::find(keys.begin(), keys.end(), record->key) != keys.end()) copies.push_back(record->json);
    if (Result<std::vector<EntityKey>> done = paste(copies, offset, "Duplicate"); !done) return Error{done.error()};
    return {};
}

Result<void> SceneDocument::remove(const std::vector<EntityKey>& keys) {
    State next = state_;
    const auto listed = [&](EntityKey key) { return std::find(keys.begin(), keys.end(), key) != keys.end(); };
    std::erase_if(next.entities, [&](const RecordPtr& record) { return listed(record->key); });
    std::erase_if(next.selection, listed);
    if (next.entities.size() == state_.entities.size()) return {};
    return commit(std::move(next), "Delete");
}

Result<void> SceneDocument::rename(EntityKey key, const std::string& name) {
    return edit({key}, "Rename", {}, [&](Json& entity) {
        if (name.empty())
            entity.erase("name");
        else
            entity["name"] = name;
    });
}

Result<void> SceneDocument::set_tags(EntityKey key, const std::vector<std::string>& tags) {
    return edit({key}, "Change tags", {}, [&](Json& entity) {
        // An instance must be able to have no tags although its prefab has some.
        if (tags.empty() && !entity.contains("prefab"))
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

const Json* SceneDocument::prefab_document(const Json& entity) const {
    const auto it = entity.find("prefab");
    if (it == entity.end() || !it->is_string()) return nullptr;
    const AssetHandle<PrefabAsset> prefab = assets_->load_now<PrefabAsset>(AssetId(it->get<std::string>()));
    return prefab ? &prefab->document : nullptr;
}

Result<void> SceneDocument::add_component(const std::vector<EntityKey>& keys, const std::string& component) {
    if (!components_->find(component)) return Error{"there is no component \"" + component + "\""};
    return edit(keys, "Add " + component, {}, [&](Json& entity) {
        Json& components = child(entity, "components");
        const auto it = components.find(component);
        if (it != components.end() && !it->is_null()) return;
        const Json* prefab = prefab_document(entity);
        if (prefab && find_path(*prefab, "components", component))
            components.erase(component);
        else
            components[component] = Json::object();
    });
}

Result<void> SceneDocument::remove_component(const std::vector<EntityKey>& keys, const std::string& component) {
    return edit(keys, "Remove " + component, {}, [&](Json& entity) {
        const Json* prefab = prefab_document(entity);
        if (prefab && find_path(*prefab, "components", component))
            child(entity, "components")[component] = nullptr;
        else if (entity.contains("components"))
            entity["components"].erase(component);
    });
}

Result<void> SceneDocument::set_field(const std::vector<EntityKey>& keys, const std::string& component,
                                      const std::string& field, const Json& value, std::string merge_key) {
    return edit(keys, "Change " + component + "." + field, std::move(merge_key),
                [&](Json& entity) { child(child(entity, "components"), component)[field] = value; });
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
    return edit(keys, "Change " + component + "." + field, std::move(merge_key),
                [&](Json& entity) { child(child(entity, "components"), component)[field] = values[next++]; });
}

Result<void> SceneDocument::reset_field(const std::vector<EntityKey>& keys, const std::string& component,
                                        const std::string& field) {
    return edit(keys, "Reset " + component + "." + field, {}, [&](Json& entity) {
        if (find_path(entity, "components", component)) child(child(entity, "components"), component).erase(field);
    });
}

Result<void> SceneDocument::set_property(EntityKey key, const std::string& name, const std::optional<Json>& value,
                                         std::string merge_key) {
    return edit({key}, "Change property " + name, std::move(merge_key), [&](Json& entity) {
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
    for (const auto& [key, position] : positions)
        if (has_component(key, "Transform")) keys.push_back(key);
    std::size_t next = 0;
    std::vector<Vec3> values;
    for (const auto& [key, position] : positions) {
        const Transform* transform = scenes_->registry().try_get<Transform>(entity(key));
        if (transform) values.push_back({position.x, position.y, transform->position.z});
    }
    return edit(keys, "Move", std::move(merge_key),
                [&](Json& entity) { child(child(entity, "components"), "Transform")["position"] = values[next++]; });
}

Result<void> SceneDocument::move(const std::vector<EntityKey>& keys, Vec2 delta, std::string merge_key) {
    std::vector<std::pair<EntityKey, Vec2>> positions;
    for (const EntityKey key : keys)
        positions.emplace_back(key, position(key) + delta);
    return set_positions(positions, std::move(merge_key));
}

Result<void> SceneDocument::replace(EntityKey key, Json entity, std::string label) {
    return edit({key}, std::move(label), {}, [&](Json& json) { json = entity; });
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

void SceneDocument::select_range(EntityKey to) {
    const auto first = index_of(primary());
    const auto last = index_of(to);
    if (!last) return;
    if (!first) return select(to);
    std::vector<EntityKey> keys;
    for (std::size_t i = *first; i != *last; i = *first < *last ? i + 1 : i - 1)
        keys.push_back(state_.entities[i]->key);
    keys.push_back(to);
    set_selection(std::move(keys));
}

void SceneDocument::set_selection(std::vector<EntityKey> keys) {
    std::erase_if(keys, [&](EntityKey key) { return !index_of(key); });
    if (keys == state_.selection) return;
    state_.selection = std::move(keys);
    merge_key_.clear();
}

}  // namespace maze::editor

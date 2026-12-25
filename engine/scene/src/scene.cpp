#include "maze/scene/scene.hpp"

#include <algorithm>
#include <cassert>
#include <format>
#include <map>
#include <optional>
#include <unordered_set>
#include <utility>

#include "maze/core/log.hpp"
#include "maze/ecs/components.hpp"

namespace maze {
namespace {

// Everything one entity will be made of, checked and outside the registry.
struct Blueprint {
    std::string name;
    std::vector<std::string> tags;
    AssetId prefab;
    std::map<const ComponentInfo*, std::shared_ptr<void>> components;
};

enum class Form { SceneEntity, Prefab };

std::string at(std::string_view place, std::string_view message) { return std::format("{}: {}", place, message); }

std::string known_components(const ComponentRegistry& registry) {
    std::string known;
    for (const ComponentInfo* info : registry.all())
        known += (known.empty() ? "" : ", ") + info->name;
    return known;
}

class Reader {
public:
    Reader(const ComponentRegistry& components, AssetManager& assets) : components_(components), assets_(assets) {}

    // Puts the values of `j` on top of what is in `target`.
    Result<void> read(const Json& j, Form form, Blueprint& target) const {
        if (!j.is_object()) return Error{"expected an object, got " + detail::describe_json(j)};
        for (const auto& [key, value] : j.items()) {
            if (key == "name" || key == "tags" || key == "components") continue;
            if (key == (form == Form::Prefab ? "version" : "prefab")) continue;
            return Error{std::format("unknown key \"{}\" (allowed: name, tags, {}components)", key,
                                     form == Form::Prefab ? "" : "prefab, ")};
        }
        if (auto name = j.find("name"); name != j.end()) {
            if (!name->is_string()) return Error{"name: expected a string, got " + detail::describe_json(*name)};
            target.name = name->get<std::string>();
        }
        if (auto tags = j.find("tags"); tags != j.end()) {
            const bool empty_table = tags->is_object() && tags->empty();  // from Lua
            const bool list = tags->is_array() &&
                              std::all_of(tags->begin(), tags->end(), [](const Json& t) { return t.is_string(); });
            if (!list && !empty_table)
                return Error{"tags: expected a list of strings, got " + detail::describe_json(*tags)};
            target.tags = list ? tags->get<std::vector<std::string>>() : std::vector<std::string>();
        }
        const auto components = j.find("components");
        if (components == j.end() || (components->is_array() && components->empty())) return {};
        if (!components->is_object())
            return Error{"components: expected an object, got " + detail::describe_json(*components)};
        for (const auto& [name, fields] : components->items()) {
            const ComponentInfo* info = components_.find(name);
            if (!info)
                return Error{std::format("unknown component \"{}\" (known: {})", name, known_components(components_))};
            if (fields.is_null()) {
                target.components.erase(info);
                continue;
            }
            std::shared_ptr<void>& component = target.components[info];
            if (!component) component = info->copy(nullptr);
            if (Result<void> set = read_fields(*info, fields, component.get()); !set)
                return Error{std::format("{}{}", name, set.error())};
        }
        return {};
    }

    // The entity with its prefab, if it has one.
    Result<Blueprint> resolve(const Json& entity) const {
        Blueprint result;
        if (entity.is_object() && entity.contains("prefab")) {
            const Json& prefab = entity["prefab"];
            if (!prefab.is_string() || !AssetId::is_valid_text(prefab.get_ref<const std::string&>()))
                return Error{"prefab: expected an asset ID, got " + detail::describe_json(prefab)};
            result.prefab = AssetId(prefab.get_ref<const std::string&>());
            if (Result<void> read_it = read_prefab(result.prefab, result); !read_it) return Error{read_it.error()};
        }
        if (Result<void> own = read(entity, Form::SceneEntity, result); !own) return Error{own.error()};
        return result;
    }

    Result<void> read_prefab(AssetId id, Blueprint& target) const {
        const std::string place = std::format("prefab \"{}\"", id.str());
        if (Result<void> known = check_asset(id, "prefab"); !known) return Error{at("prefab", known.error())};
        const AssetHandle<PrefabAsset> asset = assets_.load_now<PrefabAsset>(id);
        if (!asset) return Error{at(place, "could not be loaded")};
        const std::shared_ptr<const PrefabAsset> prefab = asset.share();
        if (Result<void> r = read(prefab->document, Form::Prefab, target); !r) return Error{at(place, r.error())};
        return {};
    }

    Result<void> check_asset(AssetId id, std::string_view type) const {
        const AssetInfo* info = assets_.info(id);
        if (!info) return Error{std::format("asset \"{}\" is not in the manifest", id.str())};
        if (!type.empty() && info->type != type)
            return Error{std::format("asset \"{}\" is a {}, not a {}", id.str(), info->type, type)};
        return {};
    }

    // "scene: entity 3 "player"", for messages.
    static std::string describe(const Json& entity, std::size_t index) {
        std::string text = std::format("entity {}", index);
        if (!entity.is_object()) return text;
        for (const char* key : {"name", "prefab"}) {
            if (auto it = entity.find(key); it != entity.end() && it->is_string())
                return text + std::format(" \"{}\"", it->get_ref<const std::string&>());
        }
        return text;
    }

    // Calls fn(Blueprint&&) for every entity, or returns the first error.
    template <class F> Result<void> read_scene(const Json& scene, F&& fn) const {
        if (!scene.is_object()) return Error{"a scene must be an object"};
        if (!scene.contains("version") || scene["version"] != kSceneVersion)
            return Error{std::format("\"version\" must be {}", kSceneVersion)};
        for (const auto& [key, value] : scene.items())
            if (key != "version" && key != "preload" && key != "entities")
                return Error{std::format("unknown key \"{}\" (allowed: version, preload, entities)", key)};
        if (auto preload = scene.find("preload"); preload != scene.end()) {
            if (!preload->is_array()) return Error{"preload: expected a list of asset IDs"};
            for (const Json& id : *preload) {
                if (!id.is_string() || !AssetId::is_valid_text(id.get_ref<const std::string&>()))
                    return Error{"preload: expected an asset ID, got " + detail::describe_json(id)};
                if (Result<void> known = check_asset(AssetId(id.get_ref<const std::string&>()), {}); !known)
                    return Error{at("preload", known.error())};
            }
        }
        const auto entities = scene.find("entities");
        if (entities == scene.end()) return {};
        if (!entities->is_array()) return Error{"entities: expected a list"};
        for (std::size_t i = 0; i < entities->size(); ++i) {
            Result<Blueprint> blueprint = resolve((*entities)[i]);
            if (!blueprint) return Error{at(describe((*entities)[i], i), blueprint.error())};
            fn(std::move(blueprint).value());
        }
        return {};
    }

private:
    // Errors start with ".field: " or ": ", to follow the component name.
    Result<void> read_fields(const ComponentInfo& info, const Json& fields, void* component) const {
        if (fields.is_array() && fields.empty()) return {};  // an empty Lua table
        if (!fields.is_object()) return Error{": expected an object with fields, got " + detail::describe_json(fields)};
        for (const auto& [name, value] : fields.items()) {
            const FieldInfo* field = info.find_field(name);
            if (!field) {
                std::string known;
                for (const FieldInfo& f : info.fields)
                    known += (known.empty() ? "" : ", ") + f.name;
                return Error{std::format(": unknown field \"{}\" (fields: {})", name, known)};
            }
            Result<void> set;
            if (field->type == FieldType::Json && value.is_object()) {
                // Free-form objects, such as Script.properties, are merged key by key.
                Json merged = field->get(component);
                if (merged.is_object())
                    merged.update(value);
                else
                    merged = value;
                set = field->set(component, merged);
            } else {
                set = field->set(component, value);
            }
            if (!set) return Error{"." + set.error()};
            if (field->type == FieldType::Asset && !value.get_ref<const std::string&>().empty()) {
                const AssetId id(value.get_ref<const std::string&>());
                if (Result<void> known = check_asset(id, field->options.asset_type); !known)
                    return Error{std::format(".{}: {}", name, known.error())};
            }
        }
        return {};
    }

    const ComponentRegistry& components_;
    AssetManager& assets_;
};

Entity build(Registry& registry, Blueprint& blueprint) {
    const Entity e = registry.create();
    if (!blueprint.name.empty()) registry.add(e, Name{std::move(blueprint.name)});
    if (!blueprint.tags.empty()) registry.add(e, Tags{std::move(blueprint.tags)});
    if (!blueprint.prefab.empty()) registry.add(e, PrefabInstance{blueprint.prefab});
    for (auto& [info, component] : blueprint.components)
        info->move_in(registry, e, component.get());
    return e;
}

Blueprint describe_entity(const Registry& registry, const ComponentRegistry& components, Entity e) {
    Blueprint result;
    if (const Name* name = registry.try_get<Name>(e)) result.name = name->value;
    if (const Tags* tags = registry.try_get<Tags>(e)) result.tags = tags->values;
    if (const PrefabInstance* instance = registry.try_get<PrefabInstance>(e)) result.prefab = instance->prefab;
    for (const ComponentInfo* info : components.all())
        if (const void* component = info->const_data(registry, e)) result.components[info] = info->copy(component);
    return result;
}

// The JSON of `entity`, without what is the same in `base`.
Json write(const Blueprint& entity, const Blueprint& base, const ComponentRegistry& components) {
    Json result = Json::object();
    if (entity.name != base.name) result["name"] = entity.name;
    if (entity.tags != base.tags) result["tags"] = entity.tags;
    Json all = Json::object();
    for (const ComponentInfo* info : components.all()) {
        const auto own = entity.components.find(info);
        const auto from_base = base.components.find(info);
        const bool in_base = from_base != base.components.end();
        if (own == entity.components.end()) {
            if (in_base) all[info->name] = nullptr;
            continue;
        }
        Json fields = Json::object();
        for (const FieldInfo& field : info->fields) {
            Json value = field.get(own->second.get());
            if (in_base) {
                const Json old = field.get(from_base->second.get());
                if (value == old) continue;
                if (field.type == FieldType::Json && value.is_object() && old.is_object()) {
                    for (const auto& [key, old_value] : old.items())
                        if (auto it = value.find(key); it != value.end() && *it == old_value) value.erase(it);
                    if (value.empty()) continue;  // keys that are only in the prefab cannot be removed
                }
            }
            fields[field.name] = std::move(value);
        }
        if (!in_base || !fields.empty()) all[info->name] = std::move(fields);
    }
    if (!all.empty()) result["components"] = std::move(all);
    return result;
}

template <class T> Result<AssetFinish<T>> load_document(const AssetSource& source) {
    const std::string_view text(reinterpret_cast<const char*>(source.data.data()), source.data.size());
    Result<Json> parsed = parse_json(text, source.info.path);
    if (!parsed) return Error{parsed.error()};
    const Json& j = parsed.value();
    if (!j.is_object()) return Error{"expected an object"};
    if (!j.contains("version") || j["version"] != kSceneVersion)
        return Error{std::format("\"version\" must be {}", kSceneVersion)};
    auto asset = std::make_shared<const T>(T{std::move(parsed).value()});
    return AssetFinish<T>([asset]() -> Result<std::shared_ptr<const T>> { return asset; });
}

}  // namespace

void register_scene_assets(AssetManager& assets) {
    assets.register_type<SceneAsset>("scene", load_document<SceneAsset>);
    assets.register_type<PrefabAsset>("prefab", load_document<PrefabAsset>);
}

SceneSerializer::SceneSerializer(const ComponentRegistry& components, AssetManager& assets)
    : components_(&components), assets_(&assets) {}

Result<void> SceneSerializer::validate(const Json& scene) const {
    return Reader(*components_, *assets_).read_scene(scene, [](Blueprint&&) {});
}

Result<void> SceneSerializer::load(const Json& scene, Registry& registry) const {
    std::vector<Blueprint> blueprints;
    Result<void> read =
        Reader(*components_, *assets_).read_scene(scene, [&](Blueprint&& b) { blueprints.push_back(std::move(b)); });
    if (!read) return read;
    for (Blueprint& blueprint : blueprints)
        build(registry, blueprint);
    return {};
}

Json SceneSerializer::save(const Registry& registry, const Json& base) const {
    Json result = base.is_object() ? base : Json::object();
    result["version"] = kSceneVersion;
    Json entities = Json::array();
    for (Entity e : registry.entities())
        if (!registry.destroy_queued(e)) entities.push_back(save_entity(registry, e));
    result["entities"] = std::move(entities);
    return result;
}

Result<Entity> SceneSerializer::create_entity(Registry& registry, const Json& entity) const {
    Result<Blueprint> blueprint = Reader(*components_, *assets_).resolve(entity);
    if (!blueprint) return Error{blueprint.error()};
    return build(registry, blueprint.value());
}

Result<Entity> SceneSerializer::spawn_prefab(Registry& registry, AssetId prefab, const Json& overrides) const {
    const Reader reader(*components_, *assets_);
    Blueprint blueprint;
    blueprint.prefab = prefab;
    if (Result<void> r = reader.read_prefab(prefab, blueprint); !r) return Error{r.error()};
    if (overrides.is_object() && overrides.contains("prefab")) return Error{"\"prefab\" cannot be overridden"};
    const bool nothing = overrides.is_null() || (overrides.is_array() && overrides.empty());
    if (!nothing) {
        if (Result<void> r = reader.read(overrides, Form::SceneEntity, blueprint); !r)
            return Error{at(std::format("instance of \"{}\"", prefab.str()), r.error())};
    }
    return build(registry, blueprint);
}

Json SceneSerializer::save_entity(const Registry& registry, Entity e) const {
    const Blueprint entity = describe_entity(registry, *components_, e);
    if (entity.prefab.empty()) return write(entity, {}, *components_);
    Blueprint base;
    if (Result<void> r = Reader(*components_, *assets_).read_prefab(entity.prefab, base); !r) {
        log::warn("saving an entity with all its values because its prefab is broken: {}", r.error());
        base = {};
    }
    Json result = write(entity, base, *components_);
    result["prefab"] = entity.prefab.str();
    return result;
}

Json SceneSerializer::make_prefab(const Registry& registry, Entity e) const {
    Json result = write(describe_entity(registry, *components_, e), {}, *components_);
    result["version"] = kSceneVersion;
    return result;
}

std::vector<AssetId> SceneSerializer::collect_assets(const Json& document) const {
    std::vector<AssetId> result;
    std::unordered_set<AssetId> seen;

    const auto add = [&](const Json& id) {
        if (!id.is_string() || !AssetId::is_valid_text(id.get_ref<const std::string&>())) return;
        const AssetId asset(id.get_ref<const std::string&>());
        if (seen.insert(asset).second) result.push_back(asset);
    };
    const auto add_entity = [&](const Json& entity) {
        if (!entity.is_object()) return;
        if (auto prefab = entity.find("prefab"); prefab != entity.end()) add(*prefab);
        const auto components = entity.find("components");
        if (components == entity.end() || !components->is_object()) return;
        for (const auto& [name, fields] : components->items()) {
            const ComponentInfo* info = components_->find(name);
            if (!info || !fields.is_object()) continue;
            for (const FieldInfo& field : info->fields) {
                if (field.type != FieldType::Asset) continue;
                if (auto value = fields.find(field.name); value != fields.end()) add(*value);
            }
        }
    };

    if (!document.is_object()) return result;
    if (auto preload = document.find("preload"); preload != document.end() && preload->is_array())
        for (const Json& id : *preload)
            add(id);
    if (auto entities = document.find("entities"); entities != document.end() && entities->is_array())
        for (const Json& entity : *entities)
            add_entity(entity);
    add_entity(document);  // a prefab document is one entity

    // Prefabs found on the way add their own assets. `result` grows while it is walked.
    for (std::size_t i = 0; i < result.size(); ++i) {
        const AssetInfo* info = assets_->info(result[i]);
        if (!info || info->type != "prefab") continue;
        if (const auto prefab = assets_->load_now<PrefabAsset>(result[i]).share()) add_entity(prefab->document);
    }
    return result;
}

}  // namespace maze

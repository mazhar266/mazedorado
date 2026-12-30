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

constexpr std::size_t kNone = static_cast<std::size_t>(-1);

// Everything one entity will be made of, checked and outside the registry.
struct Blueprint {
    std::string name;
    std::vector<std::string> tags;
    AssetId prefab;
    std::string id;       // in the scene file
    std::string part;     // path inside the prefab; empty for the instance itself
    AssetId part_prefab;  // the prefab that this part names
    std::map<const ComponentInfo*, std::shared_ptr<void>> components;
    std::size_t parent = kNone;  // place in the same list
};
// An entity, followed by the parts that its prefab adds. Parents can come after their children.
using Blueprints = std::vector<Blueprint>;

enum class Form { SceneEntity, Prefab, Change };

std::string at(std::string_view place, std::string_view message) { return std::format("{}: {}", place, message); }

Result<void> check_version(const Json& document) {
    const auto version = document.find("version");
    if (version != document.end() && (*version == kSceneVersion || *version == kSceneVersionLatest)) return {};
    return Error{std::format("\"version\" must be {} or {}", kSceneVersion, kSceneVersionLatest)};
}

std::string known_components(const ComponentRegistry& registry) {
    std::string known;
    for (const ComponentInfo* info : registry.all())
        known += (known.empty() ? "" : ", ") + info->name;
    return known;
}

bool is_entity_id(std::string_view text) {
    return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
               c == '.';
    });
}

// Entries that have an "id" and name their parent by it: the entities of a scene, or the children of a prefab.
class Family {
public:
    // `entry` was read from `json`. Its parts can be named as "<id>/<part>".
    Result<void> add(const Json& json, std::string place, Blueprints entry) {
        const std::size_t first = members.size();
        Link link{first, {}, std::move(place)};
        if (auto id = json.find("id"); id != json.end()) {
            if (!id->is_string() || !is_entity_id(id->get_ref<const std::string&>()))
                return Error{std::format("{}: id: expected a name with the characters a-z A-Z 0-9 _ - ., got {}",
                                         link.place, detail::describe_json(*id))};
            entry[0].id = id->get<std::string>();
        }
        if (auto parent = json.find("parent"); parent != json.end()) {
            if (!parent->is_string())
                return Error{std::format("{}: parent: expected the \"id\" of an entity, got {}", link.place,
                                         detail::describe_json(*parent))};
            link.parent = parent->get<std::string>();
            if (link.parent.empty()) return Error{link.place + ": parent: is empty; leave it out for no parent"};
        }
        const std::string id = entry[0].id;
        if (!id.empty() && by_name_.contains(id))
            return Error{std::format("{}: id: \"{}\" is used twice", link.place, id)};
        for (std::size_t i = 0; i < entry.size(); ++i) {
            if (!id.empty()) by_name_[i == 0 ? id : id + "/" + entry[i].part] = first + i;
            if (entry[i].parent != kNone) entry[i].parent += first;
            members.push_back(std::move(entry[i]));
        }
        links_.push_back(std::move(link));
        return {};
    }

    // After the last add: finds the parents. Entries without one get `root`.
    Result<void> connect(std::size_t root) {
        for (const Link& link : links_) {
            members[link.member].parent = root;
            if (link.parent.empty()) continue;
            const auto parent = by_name_.find(link.parent);
            if (parent == by_name_.end())
                return Error{std::format("{}: parent: no entity here has the id \"{}\"", link.place, link.parent)};
            members[link.member].parent = parent->second;
        }
        // Every entry must reach the top. `reached` holds the number of the walk that came past.
        std::vector<std::size_t> reached(members.size(), 0);
        for (std::size_t walk = 0; walk < links_.size(); ++walk) {
            for (std::size_t i = links_[walk].member; i != kNone && i != root; i = members[i].parent) {
                if (reached[i] == walk + 1)
                    return Error{std::format("{}: parent: \"{}\" is below this entity, which makes a circle",
                                             links_[walk].place, links_[walk].parent)};
                if (reached[i] != 0) break;
                reached[i] = walk + 1;
            }
        }
        return {};
    }

    Blueprints members;

private:
    struct Link {
        std::size_t member;
        std::string parent;
        std::string place;  // for messages
    };
    std::vector<Link> links_;
    std::map<std::string, std::size_t, std::less<>> by_name_;
};

const char* allowed_keys(Form form) {
    switch (form) {
    case Form::SceneEntity: return "name, tags, prefab, components, id, parent, overrides";
    case Form::Prefab: return "name, tags, components, children";
    case Form::Change: return "name, tags, components";
    }
    return "";
}

class Reader {
public:
    Reader(const ComponentRegistry& components, AssetManager& assets) : components_(components), assets_(assets) {}

    // Puts the values of `j` on top of what is in `target`.
    Result<void> read(const Json& j, Form form, Blueprint& target) const {
        if (!j.is_object()) return Error{"expected an object, got " + detail::describe_json(j)};
        for (const auto& [key, value] : j.items()) {
            if (key == "name" || key == "tags" || key == "components") continue;
            if (form == Form::Prefab && (key == "version" || key == "children")) continue;
            if (form == Form::SceneEntity && (key == "prefab" || key == "id" || key == "parent" || key == "overrides"))
                continue;
            return Error{std::format("unknown key \"{}\" (allowed: {})", key, allowed_keys(form))};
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

    // The entity with its prefab, if it has one, and the parts of the prefab.
    Result<Blueprints> resolve(const Json& entity) const {
        Blueprints result(1);
        if (entity.is_object() && entity.contains("prefab")) {
            const Json& prefab = entity["prefab"];
            if (!prefab.is_string() || !AssetId::is_valid_text(prefab.get_ref<const std::string&>()))
                return Error{"prefab: expected an asset ID, got " + detail::describe_json(prefab)};
            const AssetId id(prefab.get_ref<const std::string&>());
            result[0].prefab = id;
            if (Result<void> read_it = read_prefab(id, result); !read_it) return Error{read_it.error()};
        }
        if (Result<void> own = read_instance(entity, result); !own) return Error{own.error()};
        return result;
    }

    // An entity in scene form on top of what its prefab gave.
    Result<void> read_instance(const Json& entity, Blueprints& target) const {
        if (Result<void> own = read(entity, Form::SceneEntity, target[0]); !own) return own;
        const auto overrides = entity.find("overrides");
        if (overrides == entity.end()) return {};
        if (!overrides->is_object())
            return Error{"overrides: expected an object with parts of the prefab, got " +
                         detail::describe_json(*overrides)};
        if (target[0].prefab.empty() && !overrides->empty())
            return Error{"overrides: works only together with \"prefab\""};
        std::vector<bool> removed(target.size(), false);
        for (const auto& [path, change] : overrides->items()) {
            const auto part = std::find_if(target.begin() + 1, target.end(),
                                           [&path = path](const Blueprint& b) { return b.part == path; });
            if (part == target.end())
                return Error{std::format("overrides: the prefab has no part \"{}\"{}", path, known_parts(target))};
            if (change.is_null()) {
                removed[static_cast<std::size_t>(part - target.begin())] = true;
            } else if (Result<void> r = read(change, Form::Change, *part); !r) {
                return Error{std::format("overrides: \"{}\": {}", path, r.error())};
            }
        }
        remove(target, removed);
        return {};
    }

    // Puts the prefab on top of target[0] and adds its parts behind.
    Result<void> read_prefab(AssetId id, Blueprints& target) const {
        const std::string place = std::format("prefab \"{}\"", id.str());
        if (Result<void> known = check_asset(id, "prefab"); !known) return Error{at("prefab", known.error())};
        if (std::find(open_prefabs_.begin(), open_prefabs_.end(), id) != open_prefabs_.end())
            return Error{at(place, "contains itself")};
        const AssetHandle<PrefabAsset> asset = assets_.load_now<PrefabAsset>(id);
        if (!asset) return Error{at(place, "could not be loaded")};
        const std::shared_ptr<const PrefabAsset> prefab = asset.share();
        if (Result<void> r = read(prefab->document, Form::Prefab, target[0]); !r) return Error{at(place, r.error())};
        const auto children = prefab->document.find("children");
        if (children == prefab->document.end()) return {};
        if (prefab->document["version"] == kSceneVersion) return Error{at(place, "\"children\" needs \"version\": 2")};
        open_prefabs_.push_back(id);
        const Result<void> r = read_children(*children, target);
        open_prefabs_.pop_back();
        if (!r) return Error{at(place, r.error())};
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

    Result<Blueprints> read_scene(const Json& scene) const {
        const Result<Dimension> dimension = scene_dimension(scene);
        if (!dimension) return Error{dimension.error()};
        const bool first_version = scene["version"] == kSceneVersion;
        for (const auto& [key, value] : scene.items()) {
            if (key == "version" || key == "preload" || key == "entities" || (!first_version && key == "dimension"))
                continue;
            return Error{std::format("unknown key \"{}\" (allowed: version, {}preload, entities)", key,
                                     first_version ? "" : "dimension, ")};
        }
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
        if (entities == scene.end()) return Blueprints();
        if (!entities->is_array()) return Error{"entities: expected a list"};
        Family family;
        for (std::size_t i = 0; i < entities->size(); ++i) {
            const Json& entity = (*entities)[i];
            std::string place = describe(entity, i);
            if (first_version && entity.is_object())
                for (const char* key : {"id", "parent", "overrides"})
                    if (entity.contains(key))
                        return Error{std::format("{}: \"{}\" needs \"version\": 2 of the scene", place, key)};
            Result<Blueprints> blueprints = resolve(entity);
            if (!blueprints) return Error{at(place, blueprints.error())};
            if (Result<void> fits = check_dimension(blueprints.value(), dimension.value()); !fits)
                return Error{at(place, fits.error())};
            if (Result<void> added = family.add(entity, std::move(place), std::move(blueprints).value()); !added)
                return Error{added.error()};
        }
        if (Result<void> connected = family.connect(kNone); !connected) return Error{connected.error()};
        return std::move(family.members);
    }

    static Result<void> check_dimension(const Blueprints& blueprints, Dimension dimension) {
        for (const Blueprint& blueprint : blueprints)
            for (const auto& [info, component] : blueprint.components)
                if (info->only_in && *info->only_in != dimension)
                    return Error{std::format("{}{} is only for {} scenes, and this scene is {}",
                                             blueprint.part.empty() ? "" : "part \"" + blueprint.part + "\": ",
                                             info->name, to_string(*info->only_in), to_string(dimension))};
        return {};
    }

private:
    Result<void> read_children(const Json& children, Blueprints& target) const {
        if (!children.is_array()) return Error{"children: expected a list"};
        Family family;
        family.members = std::move(target);
        for (std::size_t i = 0; i < children.size(); ++i) {
            const Json& child = children[i];
            std::string place = "children: " + describe(child, i);
            Result<Blueprints> read_it = resolve(child);
            if (!read_it) return Error{at(place, read_it.error())};
            if (!child.contains("id")) return Error{place + ": needs an \"id\", so that scenes can change this part"};
            Blueprints parts = std::move(read_it).value();
            parts[0].part_prefab = std::exchange(parts[0].prefab, {});
            const std::size_t first = family.members.size();
            if (Result<void> added = family.add(child, std::move(place), std::move(parts)); !added)
                return Error{added.error()};
            const std::string id = std::exchange(family.members[first].id, {});
            for (std::size_t k = first; k < family.members.size(); ++k)
                family.members[k].part = k == first ? id : id + "/" + family.members[k].part;
        }
        if (Result<void> connected = family.connect(0); !connected) return Error{connected.error()};
        target = std::move(family.members);
        return {};
    }

    static std::string known_parts(const Blueprints& blueprints) {
        std::string known;
        for (std::size_t i = 1; i < blueprints.size(); ++i)
            known += (known.empty() ? " (parts: " : ", ") + blueprints[i].part;
        return known.empty() ? known : known + ")";
    }

    // Takes out the marked entries and everything below them.
    static void remove(Blueprints& list, std::vector<bool> removed) {
        if (std::find(removed.begin(), removed.end(), true) == removed.end()) return;
        for (std::size_t i = 0; i < list.size(); ++i) {
            std::size_t up = i;
            while (up != kNone && !removed[up])
                up = list[up].parent;
            if (up != kNone) removed[i] = true;
        }
        std::vector<std::size_t> place(list.size(), kNone);
        Blueprints kept;
        for (std::size_t i = 0; i < list.size(); ++i) {
            if (removed[i]) continue;
            place[i] = kept.size();
            kept.push_back(std::move(list[i]));
        }
        for (Blueprint& blueprint : kept)
            if (blueprint.parent != kNone) blueprint.parent = place[blueprint.parent];
        list = std::move(kept);
    }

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
            if (field->type == FieldType::StringList && !field->options.asset_type.empty()) {
                for (const Json& item : value) {
                    if (item.get_ref<const std::string&>().empty()) continue;
                    const AssetId id(item.get_ref<const std::string&>());
                    if (Result<void> known = check_asset(id, field->options.asset_type); !known)
                        return Error{std::format(".{}: {}", name, known.error())};
                }
            }
        }
        return {};
    }

    const ComponentRegistry& components_;
    AssetManager& assets_;
    mutable std::vector<AssetId> open_prefabs_;  // being read right now, to find a prefab that contains itself
};

Entity build(Registry& registry, Blueprint& blueprint) {
    const Entity e = registry.create();
    if (!blueprint.name.empty()) registry.add(e, Name{std::move(blueprint.name)});
    if (!blueprint.tags.empty()) registry.add(e, Tags{std::move(blueprint.tags)});
    if (!blueprint.prefab.empty()) registry.add(e, PrefabInstance{blueprint.prefab});
    if (!blueprint.part.empty()) registry.add(e, PrefabPart{std::move(blueprint.part), blueprint.part_prefab});
    if (!blueprint.id.empty()) registry.add(e, EntityId{std::move(blueprint.id)});
    for (auto& [info, component] : blueprint.components)
        info->move_in(registry, e, component.get());
    return e;
}

// All of them, connected to their parents. Entries without a parent get `parent`. Returns the first.
Entity build(Registry& registry, Blueprints& blueprints, Entity parent = kNullEntity) {
    std::vector<Entity> made;
    made.reserve(blueprints.size());
    for (Blueprint& blueprint : blueprints)
        made.push_back(build(registry, blueprint));
    for (std::size_t i = 0; i < made.size(); ++i) {
        const Entity up = blueprints[i].parent == kNone ? parent : made[blueprints[i].parent];
        if (!up) continue;
        const Result<void> connected = registry.set_parent(made[i], up);
        assert(connected.ok() && "circles were found before");
        if (!connected) log::error("{}", connected.error());
    }
    return made.empty() ? kNullEntity : made.front();
}

// Finds "tank" or "tank/turret" among living entities.
Entity find_by_id(const Registry& registry, std::string_view reference) {
    const std::size_t slash = reference.find('/');
    Entity found;
    registry.view<EntityId>().each([&](Entity e, const EntityId& id) {
        if (e.index < found.index && id.value == reference.substr(0, slash) && !registry.destroy_queued(e)) found = e;
    });
    if (!found || slash == std::string_view::npos) return found;
    const std::string_view path = reference.substr(slash + 1);
    std::vector<Entity> below = registry.children(found);
    for (std::size_t i = 0; i < below.size(); ++i) {  // `below` grows while it is walked
        if (registry.has<PrefabInstance>(below[i]) || registry.destroy_queued(below[i])) continue;
        const PrefabPart* part = registry.try_get<PrefabPart>(below[i]);
        if (part && part->path == path) return below[i];
        const std::vector<Entity>& more = registry.children(below[i]);
        below.insert(below.end(), more.begin(), more.end());
    }
    return kNullEntity;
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
        std::shared_ptr<void> defaults;  // made when needed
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
            } else if (field.only_changed || field.options.since > kSceneVersion) {
                if (!defaults) defaults = info->copy(nullptr);
                if (value == field.get(defaults.get())) continue;
            }
            fields[field.name] = std::move(value);
        }
        if (!in_base || !fields.empty()) all[info->name] = std::move(fields);
    }
    if (!all.empty()) result["components"] = std::move(all);
    return result;
}

// Turns living entities into file entries. An entity that is still where its prefab put it is written with the
// instance, as an override; every other entity has its own entry.
class Writer {
public:
    // Entries for `entities`. `root` is the entity a prefab file is made of: it is written without its own prefab, and
    // is not one of `entities`.
    Writer(const Registry& registry, const ComponentRegistry& components, const Reader& reader,
           const std::vector<Entity>& entities, Entity root)
        : registry_(registry), components_(components), reader_(reader), root_(root) {
        std::map<std::uint32_t, bool> included;
        for (Entity e : entities)
            included[e.index] = true;
        // Parents first: the outermost instance decides what is one of its parts.
        std::vector<Entity> order;
        for (Entity e : entities)
            if (!registry.parent(e)) order.push_back(e);
        for (Entity e : registry.hierarchy())
            if (included.contains(e.index)) order.push_back(e);
        for (Entity e : order)
            if (!owners_.contains(e.index)) claim_parts(e);
        for (Entity e : entities)
            if (!owners_.contains(e.index)) entries_.push_back(e);
        name_entries();
    }

    const std::vector<Entity>& entries() const { return entries_; }

    // An entry of `entities` or `children`.
    Json write_entry(Entity e) const {
        const Blueprint entity = describe_entity(registry_, components_, e);
        const auto found = instances_.find(e.index);
        const bool linked = found != instances_.end() && !found->second.base.empty();
        Json result = write(entity, linked ? found->second.base[0] : Blueprint{}, components_);
        if (found != instances_.end()) {
            const Instance& instance = found->second;
            result["prefab"] = instance.prefab.str();
            Json overrides = Json::object();
            for (std::size_t i = 1; i < instance.base.size(); ++i) {
                const Blueprint& part = instance.base[i];
                if (!instance.live[part.parent]) continue;  // removed together with its parent
                if (!instance.live[i]) {
                    overrides[part.part] = nullptr;
                    continue;
                }
                Json change = write(describe_entity(registry_, components_, instance.live[i]), part, components_);
                if (!change.empty()) overrides[part.part] = std::move(change);
            }
            if (!overrides.empty()) result["overrides"] = std::move(overrides);
        }
        if (const auto id = ids_.find(e.index); id != ids_.end()) result["id"] = id->second;
        if (const Entity parent = registry_.parent(e); parent && parent != root_) result["parent"] = reference(parent);
        return result;
    }

private:
    struct Instance {
        AssetId prefab;
        Blueprints base;  // what the prefab makes; empty when it is broken
        std::vector<Entity> live;  // the entity of each entry of `base`; null when it is gone
    };
    struct Owner {
        Entity entry;
        std::string path;
    };

    void claim_parts(Entity e) {
        AssetId prefab;
        std::string prefix;
        if (const auto* instance = registry_.try_get<PrefabInstance>(e)) {
            prefab = instance->prefab;
        } else if (const auto* part = registry_.try_get<PrefabPart>(e); part && !part->prefab.empty()) {
            // Taken out of its instance, or part of the entity a new prefab is made of.
            prefab = part->prefab;
            prefix = part->path + "/";
        }
        if (prefab.empty()) return;
        Instance instance{prefab, Blueprints(1), {}};
        if (Result<void> r = reader_.read_prefab(prefab, instance.base); !r) {
            log::warn("saving an entity with all its values because its prefab is broken: {}", r.error());
            instance.base.clear();
        }
        std::vector<std::vector<std::size_t>> below(instance.base.size());
        for (std::size_t i = 1; i < instance.base.size(); ++i)
            below[instance.base[i].parent].push_back(i);
        instance.live.resize(instance.base.size());
        std::vector<std::size_t> open;
        if (!instance.base.empty()) {
            instance.live[0] = e;
            open.push_back(0);
        }
        while (!open.empty()) {
            const std::size_t parent = open.back();
            open.pop_back();
            for (std::size_t i : below[parent]) {
                const std::string path = prefix + instance.base[i].part;
                for (Entity child : registry_.children(instance.live[parent])) {
                    const auto* part = registry_.try_get<PrefabPart>(child);
                    if (!part || part->path != path || registry_.has<PrefabInstance>(child) ||
                        registry_.destroy_queued(child) || owners_.contains(child.index))
                        continue;
                    instance.live[i] = child;
                    owners_[child.index] = {e, instance.base[i].part};
                    open.push_back(i);
                    break;
                }
            }
        }
        instances_.emplace(e.index, std::move(instance));
    }

    void name_entries() {
        std::unordered_set<std::string> used;
        for (Entity e : entries_)
            if (const auto* id = registry_.try_get<EntityId>(e); id && is_entity_id(id->value))
                if (used.insert(id->value).second) ids_[e.index] = id->value;
        // Entries that something refers to. In a prefab file every entry needs an ID.
        std::unordered_set<std::uint32_t> needed;
        for (Entity e : entries_) {
            if (root_) needed.insert(e.index);
            const Entity parent = registry_.parent(e);
            if (!parent || parent == root_) continue;
            const auto owner = owners_.find(parent.index);
            needed.insert(owner == owners_.end() ? parent.index : owner->second.entry.index);
        }
        for (Entity e : entries_) {
            if (!needed.contains(e.index) || ids_.contains(e.index)) continue;
            const std::string wanted = suggest_id(e);
            std::string id = wanted;
            for (int n = 2; !used.insert(id).second; ++n)
                id = std::format("{}_{}", wanted, n);
            ids_[e.index] = id;
        }
    }

    // From the place in the old prefab, or the name.
    std::string suggest_id(Entity e) const {
        std::string text;
        if (const auto* part = registry_.try_get<PrefabPart>(e))
            text = part->path.substr(part->path.rfind('/') + 1);
        else if (const auto* name = registry_.try_get<Name>(e))
            text = name->value;
        std::string id;
        for (char c : text) {
            if (is_entity_id({&c, 1}))
                id += c;
            else if (!id.empty() && id.back() != '_')
                id += '_';
        }
        return id.find_first_not_of('_') == std::string::npos ? "entity" : id;
    }

    std::string reference(Entity e) const {
        const auto owner = owners_.find(e.index);
        const auto id = ids_.find(owner == owners_.end() ? e.index : owner->second.entry.index);
        assert(id != ids_.end() && "the parent is saved too");
        if (id == ids_.end()) return "?";
        return owner == owners_.end() ? id->second : id->second + "/" + owner->second.path;
    }

    const Registry& registry_;
    const ComponentRegistry& components_;
    const Reader& reader_;
    Entity root_;
    std::vector<Entity> entries_;
    std::map<std::uint32_t, Instance> instances_;  // by entity index, like the others
    std::map<std::uint32_t, Owner> owners_;  // of entities that are written with an instance
    std::map<std::uint32_t, std::string> ids_;
};

std::vector<Entity> saved_entities(const Registry& registry) {
    std::vector<Entity> result = registry.entities();
    std::erase_if(result, [&](Entity e) { return registry.destroy_queued(e); });
    return result;
}

// `json` supplies the ID and the parent, which must be in the registry.
Result<Entity> add_entity(Registry& registry, const Json& json, Blueprints blueprints, Dimension dimension) {
    if (Result<void> fits = Reader::check_dimension(blueprints, dimension); !fits) return Error{fits.error()};
    Entity parent;
    if (const auto name = json.find("parent"); name != json.end()) {
        if (name->is_string()) parent = find_by_id(registry, name->get_ref<const std::string&>());
        if (!parent)
            return Error{"parent: no entity has the id " + name->dump(-1, ' ', false, Json::error_handler_t::replace)};
    }
    if (const auto id = json.find("id"); id != json.end()) {
        if (!id->is_string() || !is_entity_id(id->get_ref<const std::string&>()))
            return Error{"id: expected a name with the characters a-z A-Z 0-9 _ - ., got " +
                         detail::describe_json(*id)};
        blueprints[0].id = id->get<std::string>();
    }
    return build(registry, blueprints, parent);
}

// The lowest version that has everything in an entry of `entities` or `children`, or in a prefab document.
int version_for(const Json& entity, const ComponentRegistry& components) {
    int version = kSceneVersion;
    if (!entity.is_object()) return version;
    for (const char* key : {"id", "parent", "overrides", "children"})
        if (entity.contains(key)) version = kSceneVersionLatest;
    const auto list = entity.find("components");
    if (list == entity.end() || !list->is_object()) return version;
    for (const auto& [name, fields] : list->items()) {
        const ComponentInfo* info = components.find(name);
        if (!info) continue;
        version = std::max(version, info->since);
        if (!fields.is_object()) continue;
        for (const FieldInfo& field : info->fields)
            if (fields.contains(field.name)) version = std::max(version, field.options.since);
    }
    return version;
}

template <class T> Result<AssetFinish<T>> load_document(const AssetSource& source) {
    const std::string_view text(reinterpret_cast<const char*>(source.data.data()), source.data.size());
    Result<Json> parsed = parse_json(text, source.info.path);
    if (!parsed) return Error{parsed.error()};
    const Json& j = parsed.value();
    if (!j.is_object()) return Error{"expected an object"};
    if (Result<void> known = check_version(j); !known) return Error{known.error()};
    auto asset = std::make_shared<const T>(T{std::move(parsed).value()});
    return AssetFinish<T>([asset]() -> Result<std::shared_ptr<const T>> { return asset; });
}

}  // namespace

const char* to_string(Dimension dimension) { return dimension == Dimension::Three ? "3d" : "2d"; }

Result<Dimension> scene_dimension(const Json& scene) {
    if (!scene.is_object()) return Error{"a scene must be an object"};
    if (Result<void> known = check_version(scene); !known) return Error{known.error()};
    const auto dimension = scene.find("dimension");
    if (scene["version"] == kSceneVersion) {
        if (dimension != scene.end()) return Error{"\"dimension\" needs \"version\": 2"};
        return Dimension::Two;
    }
    if (dimension == scene.end()) return Error{"\"dimension\" is missing; version 2 needs \"2d\" or \"3d\""};
    for (const Dimension known : {Dimension::Two, Dimension::Three})
        if (*dimension == to_string(known)) return known;
    return Error{"dimension: expected \"2d\" or \"3d\", got " + detail::describe_json(*dimension)};
}

void register_scene_assets(AssetManager& assets) {
    assets.register_type<SceneAsset>("scene", load_document<SceneAsset>);
    assets.register_type<PrefabAsset>("prefab", load_document<PrefabAsset>);
}

SceneSerializer::SceneSerializer(const ComponentRegistry& components, AssetManager& assets)
    : components_(&components), assets_(&assets) {}

Result<void> SceneSerializer::validate(const Json& scene) const {
    const Result<Blueprints> read = Reader(*components_, *assets_).read_scene(scene);
    if (!read) return Error{read.error()};
    return {};
}

Result<void> SceneSerializer::load(const Json& scene, Registry& registry) const {
    Result<Blueprints> blueprints = Reader(*components_, *assets_).read_scene(scene);
    if (!blueprints) return Error{blueprints.error()};
    build(registry, blueprints.value());
    return {};
}

Json SceneSerializer::save(const Registry& registry, const Json& base) const {
    Json result = base.is_object() ? base : Json::object();
    const Reader reader(*components_, *assets_);
    const Writer writer(registry, *components_, reader, saved_entities(registry), kNullEntity);
    Json entities = Json::array();
    for (Entity e : writer.entries())
        entities.push_back(writer.write_entry(e));
    result["entities"] = std::move(entities);
    set_version(result);
    return result;
}

void SceneSerializer::set_version(Json& document) const {
    int version = version_for(document, *components_);  // of a prefab; a scene has none of those keys
    const auto entities = document.find("entities");
    if (entities != document.end() && entities->is_array())
        for (const Json& entity : *entities)
            version = std::max(version, version_for(entity, *components_));
    const bool is_3d = document.contains("dimension") && document["dimension"] == to_string(Dimension::Three);
    if (is_3d) version = kSceneVersionLatest;
    document["version"] = version;
    if (version == kSceneVersion)
        document.erase("dimension");
    else if (entities != document.end())
        document["dimension"] = to_string(is_3d ? Dimension::Three : Dimension::Two);
}

Result<Entity> SceneSerializer::create_entity(Registry& registry, const Json& entity) const {
    const Reader reader(*components_, *assets_);
    Result<Blueprints> blueprints = reader.resolve(entity);
    if (!blueprints) return Error{blueprints.error()};
    return add_entity(registry, entity, std::move(blueprints).value(), dimension_);
}

Result<Entity> SceneSerializer::spawn_prefab(Registry& registry, AssetId prefab, const Json& overrides) const {
    const Reader reader(*components_, *assets_);
    Blueprints blueprints(1);
    blueprints[0].prefab = prefab;
    if (Result<void> r = reader.read_prefab(prefab, blueprints); !r) return Error{r.error()};
    if (overrides.is_object() && overrides.contains("prefab")) return Error{"\"prefab\" cannot be overridden"};
    const bool nothing = overrides.is_null() || (overrides.is_array() && overrides.empty());
    const std::string place = std::format("instance of \"{}\"", prefab.str());
    if (!nothing) {
        if (Result<void> r = reader.read_instance(overrides, blueprints); !r) return Error{at(place, r.error())};
    }
    Result<Entity> made = add_entity(registry, nothing ? Json::object() : overrides, std::move(blueprints), dimension_);
    if (!made) return Error{at(place, made.error())};
    return made;
}

Json SceneSerializer::save_entity(const Registry& registry, Entity e) const {
    const Reader reader(*components_, *assets_);
    return Writer(registry, *components_, reader, saved_entities(registry), kNullEntity).write_entry(e);
}

Json SceneSerializer::make_prefab(const Registry& registry, Entity e) const {
    Json result = write(describe_entity(registry, *components_, e), {}, *components_);
    set_version(result);
    std::vector<Entity> below = registry.children(e);
    for (std::size_t i = 0; i < below.size(); ++i) {  // `below` grows while it is walked
        const std::vector<Entity>& more = registry.children(below[i]);
        below.insert(below.end(), more.begin(), more.end());
    }
    std::erase_if(below, [&](Entity child) { return registry.destroy_queued(child); });
    if (below.empty()) return result;
    std::sort(below.begin(), below.end(), [](Entity a, Entity b) { return a.index < b.index; });
    const Reader reader(*components_, *assets_);
    const Writer writer(registry, *components_, reader, below, e);
    Json children = Json::array();
    for (Entity child : writer.entries())
        children.push_back(writer.write_entry(child));
    result["children"] = std::move(children);
    set_version(result);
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
    const auto add_components = [&](const Json& entity) {
        const auto components = entity.find("components");
        if (components == entity.end() || !components->is_object()) return;
        for (const auto& [name, fields] : components->items()) {
            const ComponentInfo* info = components_->find(name);
            if (!info || !fields.is_object()) continue;
            for (const FieldInfo& field : info->fields) {
                const auto value = fields.find(field.name);
                if (value == fields.end()) continue;
                if (field.type == FieldType::Asset) add(*value);
                if (field.type == FieldType::StringList && !field.options.asset_type.empty() && value->is_array())
                    for (const Json& id : *value)
                        add(id);
            }
        }
    };
    const auto add_entity = [&](const Json& entity) {
        if (!entity.is_object()) return;
        if (auto prefab = entity.find("prefab"); prefab != entity.end()) add(*prefab);
        add_components(entity);
        if (auto overrides = entity.find("overrides"); overrides != entity.end() && overrides->is_object())
            for (const Json& change : *overrides)
                if (change.is_object()) add_components(change);
    };
    const auto add_prefab = [&](const Json& prefab) {
        add_entity(prefab);
        if (auto children = prefab.find("children"); children != prefab.end() && children->is_array())
            for (const Json& child : *children)
                add_entity(child);
    };

    if (!document.is_object()) return result;
    if (auto preload = document.find("preload"); preload != document.end() && preload->is_array())
        for (const Json& id : *preload)
            add(id);
    if (auto entities = document.find("entities"); entities != document.end() && entities->is_array())
        for (const Json& entity : *entities)
            add_entity(entity);
    add_prefab(document);  // a prefab document looks like an entity

    // Prefabs found on the way add their own assets. `result` grows while it is walked.
    for (std::size_t i = 0; i < result.size(); ++i) {
        const AssetInfo* info = assets_->info(result[i]);
        if (!info || info->type != "prefab") continue;
        if (const auto prefab = assets_->load_now<PrefabAsset>(result[i]).share()) add_prefab(prefab->document);
    }
    return result;
}

}  // namespace maze

// maze.spawn, maze.create and the functions of entities.
#include <algorithm>

#include "convert.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/physics2d/physics_world.hpp"
#include "maze/render2d/components.hpp"
#include "maze/scene/scene_manager.hpp"

#include "api_entity.hpp"

namespace maze::script {
namespace {

const ComponentInfo& component_info(const Args& a, int i) {
    const std::string name(a.text(i, "component"));
    const ComponentInfo* info = a.host.services.components.find(name);
    if (info == nullptr) a.fail("there is no component \"" + name + "\"");
    return *info;
}

int valid(Args& a) { return a.push(a.host.alive(a.self_or_destroyed())); }

int destroy(Args& a) {
    a.host.destroy_entity(a.self());
    return a.none();
}

int name(Args& a) {
    const Name* n = a.host.registry().try_get<Name>(a.self());
    return a.push(n != nullptr ? n->value : std::string());
}

int set_name(Args& a) {
    const Entity e = a.self();
    a.host.registry().add<Name>(e, Name{std::string(a.text(2, "name"))});
    return a.none();
}

int has_tag_(Args& a) {
    const Entity e = a.self();
    return a.push(has_tag(a.host.registry(), e, a.text(2, "tag")));
}

int add_tag(Args& a) {
    const Entity e = a.self();
    const std::string tag(a.text(2, "tag"));
    Registry& registry = a.host.registry();
    if (!registry.has<Tags>(e)) registry.add<Tags>(e);
    auto& tags = registry.get<Tags>(e).values;
    if (std::find(tags.begin(), tags.end(), tag) == tags.end()) tags.push_back(tag);
    return a.none();
}

int remove_tag(Args& a) {
    const Entity e = a.self();
    const std::string_view tag = a.text(2, "tag");
    if (Tags* tags = a.host.registry().try_get<Tags>(e)) std::erase(tags->values, tag);
    return a.none();
}

int play(Args& a) {
    const Entity e = a.self();
    // In 3D scenes the pictures of a Sprite can be animated too.
    if (a.host.in_3d() && !a.host.registry().has<SpriteAnimation>(e)) return play_3d(a);
    SpriteAnimation& animation = need<SpriteAnimation>(a, e, "SpriteAnimation");
    const std::string clip(a.text(2, "clip"));
    const bool restart = !a.absent(3) && a.boolean(3, "restart");
    bool ended = false;
    if (!animation.animation.empty()) {
        // While the file is still loading nothing can be checked, and nothing has ended.
        const auto set = a.host.services.assets.load<AnimationSet>(animation.animation);
        if (set) {
            const auto it = set->clips.find(clip);
            if (it == set->clips.end()) {
                a.fail("animation \"" + animation.animation.str() + "\" has no clip \"" + clip + "\"");
            }
            const float duration = static_cast<float>(it->second.frames.size()) / it->second.fps;
            ended = !it->second.loop && animation.current == clip && animation.time >= duration;
        }
    }
    if (animation.clip == clip && animation.playing && !ended && !restart) return a.none();
    animation.clip = clip;
    animation.current.clear();
    animation.time = 0.0f;
    animation.playing = true;
    return a.none();
}

int has(Args& a) {
    const Entity e = a.self();
    return a.push(component_info(a, 2).has(a.host.registry(), e));
}

int get(Args& a) {
    const Entity e = a.self();
    const ComponentInfo& info = component_info(a, 2);
    const FieldInfo* field = nullptr;
    if (!a.absent(3)) {
        const std::string field_name(a.text(3, "field"));
        field = info.find_field(field_name);
        if (field == nullptr) a.fail(info.name + " has no field \"" + field_name + "\"");
    }
    const Registry& registry = a.host.registry();
    if (!info.has(registry, e)) return a.nil();
    push_json(a.L, field != nullptr ? field->get(info.const_data(registry, e))
                                    : a.host.services.components.save(registry, e, info));
    return 1;
}

void apply(Args& a, Entity e, const ComponentInfo& info, const Json& fields) {
    const Dimension dimension = a.host.services.scenes.dimension();
    if (info.only_in && *info.only_in != dimension) {
        a.fail(info.name + " is only for " + to_string(*info.only_in) + " scenes, and this scene is " +
               to_string(dimension));
    }
    const Result<void> result = a.host.services.components.apply(a.host.registry(), e, info, fields);
    if (!result) a.fail(result.error());
    if (info.type == typeid(Script)) {
        a.host.set_properties(e, fields.contains("properties") ? fields["properties"] : Json::object());
    }
}

int set(Args& a) {
    const Entity e = a.self();
    const ComponentInfo& info = component_info(a, 2);
    a.table(3, "fields");
    if (!info.has(a.host.registry(), e)) {
        a.fail("entity \"" + a.host.label(e) + "\" has no " + info.name + ", use add");
    }
    apply(a, e, info, fields_to_json(a.host, a.L, 3, info, "fields"));
    return a.none();
}

int add(Args& a) {
    const Entity e = a.self();
    const ComponentInfo& info = component_info(a, 2);
    if (!a.absent(3)) a.table(3, "fields");
    apply(a, e, info, a.absent(3) ? Json::object() : fields_to_json(a.host, a.L, 3, info, "fields"));
    return a.none();
}

int remove(Args& a) {
    const Entity e = a.self();
    const ComponentInfo& info = component_info(a, 2);
    if (info.has(a.host.registry(), e)) info.remove(a.host.registry(), e);
    return a.none();
}

int script(Args& a) {
    const Instance* instance = a.host.ensure_instance(a.self());
    if (instance == nullptr || instance->self == LUA_NOREF) return a.nil();
    lua_rawgeti(a.L, LUA_REGISTRYINDEX, instance->self);
    return 1;
}

int call(Args& a) {
    const Entity e = a.self();
    a.text(2, "name");
    const Instance* instance = a.host.ensure_instance(e);
    if (instance == nullptr || instance->failed) return a.nil();
    lua_rawgeti(a.L, LUA_REGISTRYINDEX, instance->self);
    lua_replace(a.L, 1);
    lua_pushcfunction(a.L, call_method_of);
    lua_insert(a.L, 1);
    return a.tail_call();
}

int to_string(Args& a) {
    const Entity e = a.self_or_destroyed();
    if (!a.host.alive(e)) return a.push(std::string("destroyed entity"));
    return a.push("entity \"" + a.host.label(e) + "\"");
}

constexpr Binding kEntityFunctions[] = {
    {"entity:valid", valid},
    {"entity:destroy", destroy},
    {"entity:name", name},
    {"entity:set_name", set_name},
    {"entity:has_tag", has_tag_},
    {"entity:add_tag", add_tag},
    {"entity:remove_tag", remove_tag},
    {"entity:play", play},
    {"entity:has", has},
    {"entity:get", get},
    {"entity:set", set},
    {"entity:add", add},
    {"entity:remove", remove},
    {"entity:script", script},
    {"entity:call", call},
};
constexpr Binding kToString = {"entity:__tostring", to_string};

}  // namespace

void add_entity_type(sol::state& lua) {
    lua_State* L = lua.lua_state();
    luaL_newmetatable(L, "Entity");
    sol::table functions = lua.create_table();
    add_bindings(functions, kEntityFunctions);
    add_transform_functions(functions);
    add_body_functions(functions);
    functions.push(L);
    lua_setfield(L, -2, "__index");
    push_binding(L, kToString);
    lua_setfield(L, -2, "__tostring");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");   // scripts cannot read or change the type
    lua_pop(L, 1);
}

// --- maze.spawn and maze.create ---

namespace {

constexpr std::string_view kSpawnOptions2D[] = {"x",    "y",  "rotation", "velocity_x", "velocity_y", "name",
                                                "tags", "id", "parent",   "overrides",  "properties", "components"};
constexpr std::string_view kSpawnOptions3D[] = {
    "x",          "y",    "z",    "rotation_x", "rotation_y", "rotation_z", "velocity_x", "velocity_y",
    "velocity_z", "name", "tags", "id",         "parent",     "overrides",  "properties", "components"};

// Changes to the parts of a prefab: a table by part, with `false` for a part to leave out.
Json read_overrides(const Args& a, const Options& options, const std::string& path) {
    lua_State* L = a.L;
    options.push_table("overrides");
    const int table = lua_gettop(L);
    Json result = Json::object();
    lua_pushnil(L);
    while (lua_next(L, table) != 0) {
        if (lua_type(L, -2) != LUA_TSTRING) a.fail(path + " must have the paths of parts as keys");
        const std::string part(a.text(lua_gettop(L) - 1, path.c_str()));
        const std::string place = path + "[\"" + part + "\"]";
        if (lua_isboolean(L, -1) && lua_toboolean(L, -1) == 0) {
            result[part] = nullptr;
        } else {
            if (!lua_istable(L, -1)) a.fail(place + " must be a table, or false to leave the part out");
            const Options change(a, lua_gettop(L), place.c_str(), {"name", "tags", "components"});
            Json& target = result[part] = Json::object();
            if (change.has("name")) target["name"] = change.text("name");
            if (change.has("tags")) target["tags"] = change.text_list("tags");
            if (change.has("components")) {
                change.push_table("components");
                target["components"] = components_to_json(a.host, L, -1, place + ".components");
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return result;
}

// What maze.spawn and maze.create have in common. Returns the parent when it was given as an entity; an ID goes into
// `entity`.
Entity read_common(const Args& a, const Options& options, const std::string& argument, Json& entity) {
    if (options.has("name")) entity["name"] = options.text("name");
    if (options.has("tags")) entity["tags"] = options.text_list("tags");
    if (options.has("components")) {
        options.push_table("components");
        entity["components"] = components_to_json(a.host, a.L, -1, argument + ".components");
        lua_pop(a.L, 1);
    }
    if (options.has("overrides")) entity["overrides"] = read_overrides(a, options, argument + ".overrides");
    if (options.has("id")) {
        const std::string id = options.text("id");
        const Registry& registry = a.host.registry();
        registry.view<EntityId>().each([&](Entity e, const EntityId& other) {
            if (other.value == id && a.host.alive(e)) {
                a.fail(argument + ".id: \"" + id + "\" is used by entity \"" + a.host.label(e) + "\"");
            }
        });
        entity["id"] = id;
    }
    if (!options.has("parent")) return {};
    if (options.is_text("parent")) {
        entity["parent"] = options.text("parent");
        return {};
    }
    const Entity parent = options.entity("parent");
    if (!a.host.alive(parent)) a.fail(argument + ".parent is an entity that was destroyed");
    return parent;
}

void connect(const Args& a, Entity e, Entity parent) {
    if (!parent) return;
    if (const Result<void> done = a.host.registry().set_parent(e, parent); !done) a.fail(done.error());
}

// The script instances of a new entity and its parts.
void make_instances(Host& host, Entity e) {
    std::vector<Entity> made{e};
    for (std::size_t i = 0; i < made.size(); ++i) {
        const std::vector<Entity>& children = host.registry().children(made[i]);
        made.insert(made.end(), children.begin(), children.end());
    }
    for (Entity part : made) {
        if (host.alive(part)) host.ensure_instance(part);
    }
}

}  // namespace

int spawn(Args& a) {
    const AssetId prefab = a.asset(1, "prefab", "prefab");
    const bool three = a.host.in_3d();
    const Options options(a, 2, "options",
                          three ? std::span<const std::string_view>(kSpawnOptions3D) : std::span(kSpawnOptions2D));
    // Read everything before making the entity, so that a wrong option leaves nothing behind.
    Json overrides = Json::object();
    const Entity parent = read_common(a, options, "options", overrides);
    if (options.has("properties")) {
        options.push_table("properties");
        const Json properties = to_json(a.host, a.L, -1, "options.properties");
        if (!properties.is_object()) a.fail("options.properties must have names as keys");
        lua_pop(a.L, 1);
        Json& target = overrides["components"]["Script"]["properties"];
        for (const auto& [key, value] : properties.items())
            target[key] = value;
        if (target.is_null()) target = Json::object();
    }
    struct Number {
        const char* key;
        float value = 0.0f;
        bool given = false;
    };
    Number place[] = {{"x"}, {"y"}, {"z"}};
    Number turn[] = {{"rotation_x"}, {"rotation_y"}, {three ? "rotation_z" : "rotation"}};
    Number speed[] = {{"velocity_x"}, {"velocity_y"}, {"velocity_z"}};
    // Only the known keys can be given, so `z` stays unused in 2D.
    const auto read = [&](std::span<Number, 3> numbers) {
        bool any = false;
        for (Number& n : numbers) {
            n.given = options.has(n.key);
            n.value = options.number(n.key, 0.0f);
            any = any || n.given;
        }
        return any;
    };
    const auto change = [](std::span<Number, 3> numbers, Vec3& target) {
        if (numbers[0].given) target.x = numbers[0].value;
        if (numbers[1].given) target.y = numbers[1].value;
        if (numbers[2].given) target.z = numbers[2].value;
    };
    const bool placed = read(place);
    const bool turned = read(turn);
    const bool moving = read(speed);

    Registry& registry = a.host.registry();
    const Result<Entity> made =
        a.host.uncounted([&] { return a.host.services.scenes.serializer().spawn_prefab(registry, prefab, overrides); });
    if (!made) a.fail(made.error());
    const Entity e = made.value();
    const auto refuse = [&](const std::string& problem) {
        registry.queue_destroy(e);
        a.fail(problem);
    };

    const Script* script_component = registry.try_get<Script>(e);
    if (options.has("properties") && (script_component == nullptr || script_component->script.empty())) {
        refuse("options.properties is given, but \"" + prefab.str() + "\" has no script");
    }
    if (moving && three) {
        Vec3* velocity = velocity_3d(registry, e);
        if (velocity == nullptr) {
            refuse("options.velocity_x, velocity_y or velocity_z is given, but \"" + prefab.str() +
                   "\" has no RigidBody3D or CharacterController3D");
        }
        change(speed, *velocity);
    } else if (moving) {
        RigidBody* body = registry.try_get<RigidBody>(e);
        if (body == nullptr) {
            refuse("options.velocity_x or velocity_y is given, but \"" + prefab.str() + "\" has no RigidBody");
        }
        if (speed[0].given) body->velocity.x = speed[0].value;
        if (speed[1].given) body->velocity.y = speed[1].value;
    }
    if (placed || turned) {
        if (!registry.has<Transform>(e)) registry.add<Transform>(e);
        Transform& t = registry.get<Transform>(e);
        change(place, t.position);
        change(turn, t.rotation);
    }
    connect(a, e, parent);
    make_instances(a.host, e);
    return a.push(e);
}

int create(Args& a) {
    const Options definition(a, 1, "definition", {"name", "tags", "prefab", "components", "id", "parent", "overrides"});
    a.table(1, "definition");
    Json entity = Json::object();
    const Entity parent = read_common(a, definition, "definition", entity);
    if (definition.has("prefab")) entity["prefab"] = definition.text("prefab");
    const Result<Entity> made =
        a.host.uncounted([&] { return a.host.services.scenes.serializer().create_entity(a.host.registry(), entity); });
    if (!made) a.fail(made.error());
    connect(a, made.value(), parent);
    make_instances(a.host, made.value());
    return a.push(made.value());
}

}  // namespace maze::script

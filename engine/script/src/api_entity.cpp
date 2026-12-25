// maze.spawn, maze.create and the functions of entities.
#include <algorithm>

#include "convert.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/physics2d/physics_world.hpp"
#include "maze/render2d/components.hpp"
#include "maze/scene/scene_manager.hpp"

#include "api_entity.hpp"

namespace maze::script {
namespace {

template <class T> T& need(const Args& a, Entity e, const char* component) {
    T* data = a.host.registry().try_get<T>(e);
    if (data == nullptr) a.fail("entity \"" + a.host.label(e) + "\" has no " + component);
    return *data;
}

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

int position(Args& a) { return a.push(need<Transform>(a, a.self(), "Transform").position.xy()); }

int set_position(Args& a) {
    Transform& t = need<Transform>(a, a.self(), "Transform");
    const Vec2 p = a.vec2(2, "x", "y");
    t.position.x = p.x;
    t.position.y = p.y;
    return a.none();
}

int teleport_(Args& a) {
    const Entity e = a.self();
    const Transform& t = need<Transform>(a, e, "Transform");
    const Vec2 p = a.vec2(2, "x", "y");
    teleport(a.host.registry(), e, {p.x, p.y, t.position.z});
    return a.none();
}

int rotation(Args& a) { return a.push(need<Transform>(a, a.self(), "Transform").rotation.z); }

int set_rotation(Args& a) {
    Transform& t = need<Transform>(a, a.self(), "Transform");
    t.rotation.z = a.number(2, "degrees");
    return a.none();
}

int scale(Args& a) { return a.push(need<Transform>(a, a.self(), "Transform").scale.xy()); }

int set_scale(Args& a) {
    Transform& t = need<Transform>(a, a.self(), "Transform");
    const Vec2 s = a.vec2(2, "x", "y");
    t.scale.x = s.x;
    t.scale.y = s.y;
    return a.none();
}

int velocity(Args& a) { return a.push(need<RigidBody>(a, a.self(), "RigidBody").velocity); }

int set_velocity(Args& a) {
    RigidBody& body = need<RigidBody>(a, a.self(), "RigidBody");
    body.velocity = a.vec2(2, "x", "y");
    return a.none();
}

int apply_impulse(Args& a) {
    const Entity e = a.self();
    need<RigidBody>(a, e, "RigidBody");
    a.host.services.physics.apply_impulse(e, a.vec2(2, "x", "y"));
    return a.none();
}

int apply_force(Args& a) {
    const Entity e = a.self();
    need<RigidBody>(a, e, "RigidBody");
    a.host.services.physics.apply_force(e, a.vec2(2, "x", "y"));
    return a.none();
}

int mass(Args& a) {
    const Entity e = a.self();
    need<RigidBody>(a, e, "RigidBody");
    return a.push(a.host.services.physics.mass(e));
}

int play(Args& a) {
    SpriteAnimation& animation = need<SpriteAnimation>(a, a.self(), "SpriteAnimation");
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
    {"entity:position", position},
    {"entity:set_position", set_position},
    {"entity:teleport", teleport_},
    {"entity:rotation", rotation},
    {"entity:set_rotation", set_rotation},
    {"entity:scale", scale},
    {"entity:set_scale", set_scale},
    {"entity:velocity", velocity},
    {"entity:set_velocity", set_velocity},
    {"entity:apply_impulse", apply_impulse},
    {"entity:apply_force", apply_force},
    {"entity:mass", mass},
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
    functions.push(L);
    lua_setfield(L, -2, "__index");
    push_binding(L, kToString);
    lua_setfield(L, -2, "__tostring");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");   // scripts cannot read or change the type
    lua_pop(L, 1);
}

int spawn(Args& a) {
    const AssetId prefab = a.asset(1, "prefab", "prefab");
    const Options options(
        a, 2, "options",
        {"x", "y", "rotation", "velocity_x", "velocity_y", "name", "tags", "properties", "components"});
    // Read everything before making the entity, so that a wrong option leaves nothing behind.
    Json overrides = Json::object();
    if (options.has("name")) overrides["name"] = options.text("name");
    if (options.has("tags")) overrides["tags"] = options.text_list("tags");
    if (options.has("components")) {
        options.push_table("components");
        overrides["components"] = components_to_json(a.host, a.L, -1, "options.components");
        lua_pop(a.L, 1);
    }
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
    const Transform zero;
    const float x = options.number("x", zero.position.x);
    const float y = options.number("y", zero.position.y);
    const float angle = options.number("rotation", 0.0f);
    const Vec2 speed{options.number("velocity_x", 0.0f), options.number("velocity_y", 0.0f)};

    Registry& registry = a.host.registry();
    const Result<Entity> made =
        a.host.uncounted([&] { return a.host.services.scenes.serializer().spawn_prefab(registry, prefab, overrides); });
    if (!made) a.fail(made.error());
    const Entity e = made.value();

    const Script* script_component = registry.try_get<Script>(e);
    if (options.has("properties") && (script_component == nullptr || script_component->script.empty())) {
        registry.queue_destroy(e);
        a.fail("options.properties is given, but \"" + prefab.str() + "\" has no script");
    }
    if (options.has("velocity_x") || options.has("velocity_y")) {
        RigidBody* body = registry.try_get<RigidBody>(e);
        if (body == nullptr) {
            registry.queue_destroy(e);
            a.fail("options.velocity_x or velocity_y is given, but \"" + prefab.str() + "\" has no RigidBody");
        }
        if (options.has("velocity_x")) body->velocity.x = speed.x;
        if (options.has("velocity_y")) body->velocity.y = speed.y;
    }
    if (options.has("x") || options.has("y") || options.has("rotation")) {
        if (!registry.has<Transform>(e)) registry.add<Transform>(e);
        Transform& t = registry.get<Transform>(e);
        if (options.has("x")) t.position.x = x;
        if (options.has("y")) t.position.y = y;
        if (options.has("rotation")) t.rotation.z = angle;
    }
    a.host.ensure_instance(e);
    return a.push(e);
}

int create(Args& a) {
    const Options definition(a, 1, "definition", {"name", "tags", "prefab", "components"});
    a.table(1, "definition");
    Json entity = Json::object();
    if (definition.has("name")) entity["name"] = definition.text("name");
    if (definition.has("tags")) entity["tags"] = definition.text_list("tags");
    if (definition.has("prefab")) entity["prefab"] = definition.text("prefab");
    if (definition.has("components")) {
        definition.push_table("components");
        entity["components"] = components_to_json(a.host, a.L, -1, "definition.components");
        lua_pop(a.L, 1);
    }
    const Result<Entity> made =
        a.host.uncounted([&] { return a.host.services.scenes.serializer().create_entity(a.host.registry(), entity); });
    if (!made) a.fail(made.error());
    a.host.ensure_instance(made.value());
    return a.push(made.value());
}

}  // namespace maze::script

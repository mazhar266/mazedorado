// Place, direction and family of entities. In a 2D scene positions have two numbers and rotation one, in a 3D scene
// all have three.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "api_entity.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/scene/scene.hpp"

namespace maze::script {
namespace {

int push_place(const Args& a, Vec3 v) { return a.host.in_3d() ? a.push(v) : a.push(v.xy()); }

// Two numbers in 2D, where z stays as it is.
Vec3 read_place(const Args& a, int i, Vec3 old) {
    if (a.host.in_3d()) return a.vec3(i, "x", "y", "z");
    const Vec2 v = a.vec2(i, "x", "y");
    return {v.x, v.y, old.z};
}

// --- Relative to the parent ---

int position(Args& a) { return push_place(a, need<Transform>(a, a.self(), "Transform").position); }

int set_position(Args& a) {
    Transform& t = need<Transform>(a, a.self(), "Transform");
    t.position = read_place(a, 2, t.position);
    return a.none();
}

int teleport_(Args& a) {
    const Entity e = a.self();
    const Vec3 old = need<Transform>(a, e, "Transform").position;
    teleport(a.host.registry(), e, read_place(a, 2, old));
    return a.none();
}

int rotation(Args& a) {
    const Transform& t = need<Transform>(a, a.self(), "Transform");
    return a.host.in_3d() ? a.push(t.rotation) : a.push(t.rotation.z);
}

int set_rotation(Args& a) {
    Transform& t = need<Transform>(a, a.self(), "Transform");
    if (a.host.in_3d()) {
        t.rotation = a.vec3(2, "x", "y", "z");
    } else {
        t.rotation.z = a.number(2, "degrees");
    }
    return a.none();
}

int scale(Args& a) { return push_place(a, need<Transform>(a, a.self(), "Transform").scale); }

int set_scale(Args& a) {
    Transform& t = need<Transform>(a, a.self(), "Transform");
    t.scale = read_place(a, 2, t.scale);
    return a.none();
}

// --- In the world ---

Transform world_of(const Args& a, Entity e) {
    need<Transform>(a, e, "Transform");
    return world_transform(a.host.registry(), e);
}

int world_position(Args& a) { return push_place(a, world_of(a, a.self()).position); }
int world_scale(Args& a) { return push_place(a, world_of(a, a.self()).scale); }
int world_rotation(Args& a) {
    const Transform world = world_of(a, a.self());
    return a.host.in_3d() ? a.push(world.rotation) : a.push(world.rotation.z);
}

// Changes only the position or only the rotation of Transform, so that the other numbers stay exactly as they are.
int set_world_position(Args& a) {
    const Entity e = a.self();
    Transform world = world_of(a, e);
    world.position = read_place(a, 2, world.position);
    Registry& registry = a.host.registry();
    const Entity parent = registry.parent(e);
    Transform& t = registry.get<Transform>(e);
    const Vec3 local = parent ? relative(world_transform(registry, parent), world).position : world.position;
    t.position = a.host.in_3d() ? local : Vec3{local.x, local.y, t.position.z};
    return a.none();
}

int set_world_rotation(Args& a) {
    const Entity e = a.self();
    Transform world = world_of(a, e);
    if (a.host.in_3d()) {
        world.rotation = a.vec3(2, "x", "y", "z");
    } else {
        world.rotation.z = a.number(2, "degrees");
    }
    Registry& registry = a.host.registry();
    const Entity parent = registry.parent(e);
    registry.get<Transform>(e).rotation =
        parent ? relative(world_transform(registry, parent), world).rotation : world.rotation;
    return a.none();
}

// --- Directions and turning, only in 3D ---

Entity self_3d(const Args& a) {
    const Entity e = a.self();
    a.need_3d();
    need<Transform>(a, e, "Transform");
    return e;
}

int push_direction(const Args& a, Vec3 axis) {
    const Entity e = self_3d(a);
    return a.push(normalize(rotate(world_pose(a.host.registry(), e).rotation, axis)));
}
int forward(Args& a) { return push_direction(a, {0.0f, 0.0f, -1.0f}); }
int right(Args& a) { return push_direction(a, {1.0f, 0.0f, 0.0f}); }
int up(Args& a) { return push_direction(a, {0.0f, 1.0f, 0.0f}); }

void set_world_quat(Registry& registry, Entity e, Quat rotation) {
    Pose world = world_pose(registry, e);
    world.rotation = normalize(rotation);
    const Entity parent = registry.parent(e);
    registry.get<Transform>(e).rotation =
        (parent ? relative(world_pose(registry, parent), world) : world).rotation.to_euler();
}

// Turns -z to `direction`, by at most the argument `most`. Pushes the angle that is left.
int turn_to(const Args& a, Entity e, Vec3 direction, int most) {
    constexpr float kDegrees = 180.0f / std::numbers::pi_v<float>;
    const float limit = a.absent(most) ? 360.0f : a.number(most, "max_degrees");
    if (limit < 0.0f) a.fail("max_degrees must not be negative");
    direction = normalize(direction);
    if (direction == Vec3{}) return a.push(0.0f);   // no direction: stay
    Registry& registry = a.host.registry();
    const Quat now = world_pose(registry, e).rotation;
    const Quat target = Quat::look_rotation(direction);
    const Quat way = conjugate(now) * target;
    const float angle = 2.0f * std::atan2(length(Vec3{way.x, way.y, way.z}), std::abs(way.w)) * kDegrees;
    if (angle <= limit) {
        set_world_quat(registry, e, target);
        return a.push(0.0f);
    }
    set_world_quat(registry, e, slerp(now, target, limit / angle));
    return a.push(angle - limit);
}

int look_at(Args& a) {
    const Entity e = self_3d(a);
    const Vec3 target = a.vec3(2, "x", "y", "z");
    return turn_to(a, e, target - world_pose(a.host.registry(), e).position, 5);
}

int face(Args& a) {
    const Entity e = self_3d(a);
    return turn_to(a, e, a.vec3(2, "x", "y", "z"), 5);
}

Quat read_turn(const Args& a) {
    const Vec3 axis = normalize(a.vec3(2, "x", "y", "z"));
    if (axis == Vec3{}) a.fail("the axis x, y, z must not be 0, 0, 0");
    return Quat::from_axis_angle(axis, a.number(5, "degrees"));
}

int turn(Args& a) {
    const Entity e = self_3d(a);
    const Quat by = read_turn(a);
    set_world_quat(a.host.registry(), e, by * world_pose(a.host.registry(), e).rotation);
    return a.none();
}

int turn_local(Args& a) {
    const Entity e = self_3d(a);
    const Quat by = read_turn(a);
    Transform& t = a.host.registry().get<Transform>(e);
    t.rotation = normalize(Quat::from_euler(t.rotation) * by).to_euler();
    return a.none();
}

int to_world(Args& a) {
    const Entity e = self_3d(a);
    Pose point;
    point.position = a.vec3(2, "x", "y", "z");
    return a.push(combine(world_pose(a.host.registry(), e), point).position);
}

int to_local(Args& a) {
    const Entity e = self_3d(a);
    Pose point;
    point.position = a.vec3(2, "x", "y", "z");
    return a.push(relative(world_pose(a.host.registry(), e), point).position);
}

// --- Family ---

int parent(Args& a) {
    const Entity up = a.host.registry().parent(a.self());
    return up ? a.push(up) : a.nil();
}

int set_parent_(Args& a) {
    const Entity e = a.self();
    // A missing argument is more likely a mistake than a wish for no parent.
    if (lua_isnone(a.L, 2)) a.bad(2, "parent", "an entity or nil");
    const Entity up = a.absent(2) ? kNullEntity : a.entity(2, "parent");
    const bool keep = a.absent(3) || a.boolean(3, "keep_world");
    const Result<void> done = set_parent(a.host.registry(), e, up, keep ? KeepWorld::Yes : KeepWorld::No);
    if (!done) a.fail(done.error());
    return a.none();
}

int children(Args& a) {
    std::vector<Entity> list = a.host.registry().children(a.self());
    std::erase_if(list, [&](Entity e) { return !a.host.findable(e); });
    return a.push(list);
}

int find_below(Args& a) {
    const Entity e = a.self();
    const std::string_view name = a.text(2, "name");
    const Registry& registry = a.host.registry();
    // Parts have a path from the top of their prefab. Below a part that is itself a prefab, "hand" means "arm/hand".
    const PrefabPart* own = registry.has<PrefabInstance>(e) ? nullptr : registry.try_get<PrefabPart>(e);
    const bool has_parts = own != nullptr || registry.has<PrefabInstance>(e);
    std::string path;
    if (own != nullptr) path = own->prefab.empty() ? own->path.substr(0, own->path.rfind('/') + 1) : own->path + "/";
    path += name;

    struct Below {
        Entity entity;
        bool part;  // still of the same prefab instance
    };
    std::vector<Below> below;
    const auto add = [&](Entity parent, bool part) {
        for (Entity child : registry.children(parent))
            below.push_back({child, part && !registry.has<PrefabInstance>(child)});
    };
    Entity found_part;
    add(e, has_parts);
    for (std::size_t i = 0; i < below.size(); ++i) {  // grows while it is walked: near ones first
        const auto [entity, part] = below[i];
        if (!a.host.findable(entity)) continue;
        if (const Name* n = registry.try_get<Name>(entity); n != nullptr && n->value == name) return a.push(entity);
        if (part && !found_part) {
            const PrefabPart* data = registry.try_get<PrefabPart>(entity);
            if (data != nullptr && data->path == path) found_part = entity;
        }
        add(entity, part);
    }
    return found_part ? a.push(found_part) : a.nil();
}

constexpr Binding kFunctions[] = {
    {"entity:position", position},
    {"entity:set_position", set_position},
    {"entity:teleport", teleport_},
    {"entity:rotation", rotation},
    {"entity:set_rotation", set_rotation},
    {"entity:scale", scale},
    {"entity:set_scale", set_scale},
    {"entity:world_position", world_position},
    {"entity:set_world_position", set_world_position},
    {"entity:world_rotation", world_rotation},
    {"entity:set_world_rotation", set_world_rotation},
    {"entity:world_scale", world_scale},
    {"entity:forward", forward},
    {"entity:right", right},
    {"entity:up", up},
    {"entity:look_at", look_at},
    {"entity:face", face},
    {"entity:turn", turn},
    {"entity:turn_local", turn_local},
    {"entity:to_world", to_world},
    {"entity:to_local", to_local},
    {"entity:parent", parent},
    {"entity:set_parent", set_parent_},
    {"entity:children", children},
    {"entity:find", find_below},
};

}  // namespace

void add_transform_functions(sol::table& functions) { add_bindings(functions, kFunctions); }

}  // namespace maze::script

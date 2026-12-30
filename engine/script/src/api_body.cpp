// Physics and animation of entities. In 2D scenes they work on RigidBody; what is only for 3D scenes says so.
#include "api_entity.hpp"
#include "maze/physics2d/physics_world.hpp"

namespace maze::script {
namespace {

int velocity(Args& a) {
    const Entity e = a.self();
    if (!a.host.in_3d()) return a.push(need<RigidBody>(a, e, "RigidBody").velocity);
    const Vec3* v = velocity_3d(a.host.registry(), e);
    if (v == nullptr) a.fail("entity \"" + a.host.label(e) + "\" has no RigidBody3D or CharacterController3D");
    return a.push(*v);
}

int set_velocity(Args& a) {
    const Entity e = a.self();
    if (!a.host.in_3d()) {
        RigidBody& body = need<RigidBody>(a, e, "RigidBody");
        body.velocity = a.vec2(2, "x", "y");
        return a.none();
    }
    Vec3* v = velocity_3d(a.host.registry(), e);
    if (v == nullptr) a.fail("entity \"" + a.host.label(e) + "\" has no RigidBody3D or CharacterController3D");
    *v = a.vec3(2, "x", "y", "z");
    return a.none();
}

int apply_impulse(Args& a) {
    const Entity e = a.self();
    if (a.host.in_3d()) return apply_impulse_3d(a);
    need<RigidBody>(a, e, "RigidBody");
    a.host.services.physics.apply_impulse(e, a.vec2(2, "x", "y"));
    return a.none();
}

int apply_force(Args& a) {
    const Entity e = a.self();
    if (a.host.in_3d()) return apply_force_3d(a);
    need<RigidBody>(a, e, "RigidBody");
    a.host.services.physics.apply_force(e, a.vec2(2, "x", "y"));
    return a.none();
}

int mass(Args& a) {
    const Entity e = a.self();
    if (a.host.in_3d()) return mass_3d(a);
    need<RigidBody>(a, e, "RigidBody");
    return a.push(a.host.services.physics.mass(e));
}

template <int (*function)(Args&)> int only_3d(Args& a) {
    a.self();
    a.need_3d();
    return function(a);
}

constexpr Binding kFunctions[] = {
    {"entity:velocity", velocity},
    {"entity:set_velocity", set_velocity},
    {"entity:apply_impulse", apply_impulse},
    {"entity:apply_force", apply_force},
    {"entity:mass", mass},
    {"entity:apply_torque", only_3d<apply_torque_3d>},
    {"entity:angular_velocity", only_3d<angular_velocity_3d>},
    {"entity:set_angular_velocity", only_3d<set_angular_velocity_3d>},
    {"entity:on_ground", only_3d<on_ground_3d>},
    {"entity:play_overlay", only_3d<play_overlay_3d>},
    {"entity:stop_overlay", only_3d<stop_overlay_3d>},
    {"entity:set_blend", only_3d<set_blend_3d>},
    {"entity:animation_length", only_3d<animation_length_3d>},
    {"entity:node_position", only_3d<node_position_3d>},
    {"entity:node_rotation", only_3d<node_rotation_3d>},
    {"entity:attach", only_3d<attach_3d>},
    {"entity:detach", only_3d<detach_3d>},
    {"entity:hold", only_3d<hold_3d>},
    {"entity:let_go", only_3d<let_go_3d>},
    {"entity:watch", only_3d<watch_3d>},
    {"entity:stop_watching", only_3d<stop_watching_3d>},
    {"entity:aim", only_3d<aim_3d>},
    {"entity:aim_at", only_3d<aim_at_3d>},
    {"entity:stop_aiming", only_3d<stop_aiming_3d>},
    {"entity:stop_animation", only_3d<stop_animation_3d>},
    {"entity:play_layer", only_3d<play_layer_3d>},
    {"entity:stop_layer", only_3d<stop_layer_3d>},
    {"entity:set_layer_weight", only_3d<set_layer_weight_3d>},
    {"entity:set_stance", only_3d<set_stance_3d>},
    {"entity:stance", only_3d<stance_3d>},
    {"entity:set_movement", only_3d<set_movement_3d>},
    {"entity:animation_speed", only_3d<animation_speed_3d>},
    {"entity:speak", only_3d<speak_3d>},
    {"entity:set_expression", only_3d<set_expression_3d>},
    {"entity:blink", only_3d<blink_3d>},
};

}  // namespace

void add_body_functions(sol::table& functions) { add_bindings(functions, kFunctions); }

}  // namespace maze::script

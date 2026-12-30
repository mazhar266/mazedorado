#pragma once
#include "host.hpp"

namespace maze::script {

// The component of an entity, or an error that names both.
template <class T> T& need(const Args& a, Entity e, const char* component) {
    T* data = a.host.registry().try_get<T>(e);
    if (data == nullptr) a.fail("entity \"" + a.host.label(e) + "\" has no " + component);
    return *data;
}

int spawn(Args& a);
int create(Args& a);

// Parts of the type of entities.
void add_transform_functions(sol::table& functions);
void add_body_functions(sol::table& functions);

// --- api_3d.cpp: what needs the 3D modules. Without them these functions fail, and nothing calls them, because then
// no scene is 3D. The caller has checked that the scene is.

// The velocity in RigidBody3D or CharacterController3D, nullptr without both.
Vec3* velocity_3d(Registry& registry, Entity e);
int apply_impulse_3d(Args& a);
int apply_force_3d(Args& a);
int apply_torque_3d(Args& a);
int mass_3d(Args& a);
int angular_velocity_3d(Args& a);
int set_angular_velocity_3d(Args& a);
int on_ground_3d(Args& a);

int play_3d(Args& a);
int play_overlay_3d(Args& a);
int stop_overlay_3d(Args& a);
int set_blend_3d(Args& a);
int animation_length_3d(Args& a);
int node_position_3d(Args& a);
int node_rotation_3d(Args& a);
int attach_3d(Args& a);
int detach_3d(Args& a);
int hold_3d(Args& a);
int let_go_3d(Args& a);
int watch_3d(Args& a);
int stop_watching_3d(Args& a);
int aim_3d(Args& a);
int aim_at_3d(Args& a);
int stop_aiming_3d(Args& a);
int stop_animation_3d(Args& a);
int play_layer_3d(Args& a);
int stop_layer_3d(Args& a);
int set_layer_weight_3d(Args& a);
int set_stance_3d(Args& a);
int stance_3d(Args& a);
int set_movement_3d(Args& a);
int animation_speed_3d(Args& a);
int speak_3d(Args& a);
int set_expression_3d(Args& a);
int blink_3d(Args& a);

int raycast_3d(Args& a);
int sphere_cast_3d(Args& a);
int overlap_box_3d(Args& a);
int overlap_sphere_3d(Args& a);
int set_gravity_3d(Args& a);
int gravity_3d(Args& a);

}  // namespace maze::script

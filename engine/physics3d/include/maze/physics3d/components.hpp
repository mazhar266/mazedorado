#pragma once
// JSON names and units are listed in docs/components.md. Lengths are metres, masses kilograms, angles degrees.
// The three components work only in 3D scenes and need a Transform.
#include <string>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/math.hpp"

namespace maze {

enum class BodyType3D { Static, Kinematic, Dynamic };

// Moves an entity by physics. Its form is that of the Collider3D on the same entity and of all below it, up to the
// next RigidBody3D. Without any collider nothing happens. A Collider3D without a RigidBody3D is static.
struct RigidBody3D {
    BodyType3D type = BodyType3D::Dynamic;
    float mass = 0.0f;                  // 0: from the density of the colliders
    Vec3 velocity;                      // metres per second in the world, of the centre of mass; updated by physics
    Vec3 angular_velocity;              // degrees per second about the world's axes; updated by physics
    float linear_damping = 0.0f;
    float angular_damping = 0.05f;
    float gravity_scale = 1.0f;
    bool lock_rotation_x = false;       // about the axes of the world
    bool lock_rotation_y = false;
    bool lock_rotation_z = false;
    bool continuous = false;            // for small and fast bodies: they do not pass through others
    bool operator==(const RigidBody3D&) const = default;
};

enum class ColliderShape3D { Box, Sphere, Capsule, Cylinder, Convex, Mesh };

struct Collider3D {
    ColliderShape3D shape = ColliderShape3D::Box;
    Vec3 size{1.0f, 1.0f, 1.0f};        // sphere: x is the diameter. capsule, cylinder: x diameter, y whole height
    Vec3 offset;                        // centre of the shape relative to the entity
    AssetId model;                      // convex and mesh: the model; they do not use size
    std::string node;                   // only this node of the model and what is below it; empty: all
    float density = 1000.0f;            // kilograms per cubic metre
    float friction = 0.5f;
    float restitution = 0.0f;
    bool sensor = false;                // reports contacts but does not block
    std::string layer = "default";      // any name; at most 64 different names per game
    std::vector<std::string> collides_with;   // layer names; empty: all. Both sides must accept each other
    bool operator==(const Collider3D&) const = default;
};

// An upright capsule that a script moves. It walks on slopes and steps, goes with moving platforms and slides along
// walls. The position of the entity is the point between its feet; rotation does not matter. No RigidBody3D and no
// Collider3D on the same entity. It does not collide with colliders below it that have no RigidBody3D.
struct CharacterController3D {
    float radius = 0.3f;
    float height = 1.8f;                // the whole height
    float max_slope = 50.0f;            // steeper ground is a wall, on which it slides down
    float step_height = 0.3f;
    float gravity_scale = 1.0f;
    float mass = 70.0f;                 // for what it stands on, and for apply_impulse and apply_force
    float push_force = 300.0f;          // newton, against dynamic bodies in its way
    std::string layer = "default";
    std::vector<std::string> collides_with;
    // Set by the script, relative to the ground it stands on; y more than 0 leaves the ground. Physics adds gravity.
    // After the step: what was left of it. On the ground y is 0.
    Vec3 velocity;
    bool on_ground = false;  // result of the last step
    bool operator==(const CharacterController3D&) const = default;
};

class ComponentRegistry;
void register_physics3d_components(ComponentRegistry& components);

}  // namespace maze

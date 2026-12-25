#pragma once
// JSON names and units are listed in docs/components.md. Lengths are world units, angles degrees.
#include <string>
#include <vector>

#include "maze/core/math.hpp"

namespace maze {

enum class BodyType { Static, Kinematic, Dynamic };

// A Collider without a RigidBody is static.
struct RigidBody {
    BodyType type = BodyType::Dynamic;
    Vec2 velocity;                      // units per second; updated by physics after each step
    float angular_velocity = 0.0f;      // degrees per second
    float linear_damping = 0.0f;
    float angular_damping = 0.0f;
    float gravity_scale = 1.0f;
    bool fixed_rotation = false;
    bool bullet = false;                // continuous collision against dynamic bodies, for fast projectiles
    bool operator==(const RigidBody&) const = default;
};

enum class ColliderShape { Box, Circle, Capsule };

struct Collider {
    ColliderShape shape = ColliderShape::Box;
    Vec2 size{32.0f, 32.0f};            // circle: size.x is the diameter. capsule: total width and height, upright
    Vec2 offset;                        // centre relative to the entity
    float density = 1.0f;
    float friction = 0.3f;
    float restitution = 0.0f;
    bool sensor = false;                // reports contacts but does not block
    std::string layer = "default";      // any name; at most 64 different names per game
    std::vector<std::string> collides_with;   // layer names; empty: all. Both sides must accept each other
    bool operator==(const Collider&) const = default;
};

class ComponentRegistry;
void register_physics_components(ComponentRegistry& components);

}  // namespace maze

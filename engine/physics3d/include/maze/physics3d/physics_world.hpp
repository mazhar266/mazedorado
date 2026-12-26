#pragma once
// Jolt behind the ECS. Components are the only state game code changes, as in physics2d:
//  - Before a step, new, changed or removed components and Transforms are applied. A place or velocity that differs
//    from what the last step wrote is taken as set by the game.
//  - After a step, Transforms and velocities are written back.
//  - Bodies live in the world. For an entity with a parent the world transform counts; a body stays where it is when
//    its parent moves by physics, while a collider without RigidBody3D goes with its parent.
//  - The same input gives the same result, with any number of threads and on every system.
// Main thread only. The simulation itself runs on the job system.
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "maze/core/math3d.hpp"
#include "maze/ecs/entity.hpp"
#include "maze/physics3d/components.hpp"

namespace maze {

class AssetManager;
class JobSystem;
class Registry;

// One pair of entities, reported once: that of the colliders, not of the bodies. One of them can be a character.
// Sensors detect all other colliders and characters, but not other sensors and not the body they belong to.
struct ContactEvent3D {
    enum class Kind { Begin, End };
    Kind kind = Kind::Begin;
    Entity a;                           // with sensor: the sensor. May already be destroyed in End events
    Entity b;
    bool sensor = false;
    Vec3 point;                         // in the world; Begin events that are not sensor events only
    Vec3 normal;                        // from a to b, length 1; as above
    float speed = 0.0f;                 // metres per second towards each other; as above
};

struct QueryFilter3D {
    std::vector<std::string> layers;    // empty: all
    Entity ignore;
    bool sensors = false;               // include sensors
};

struct RayHit3D {
    Entity entity;
    Vec3 point;
    Vec3 normal;                        // of the surface
    float distance = 0.0f;
};

class PhysicsWorld3D {
public:
    // Follows one registry for its whole life; clearing the registry removes all bodies.
    PhysicsWorld3D(Registry& registry, AssetManager& assets, JobSystem& jobs, Vec3 gravity);
    ~PhysicsWorld3D();
    PhysicsWorld3D(const PhysicsWorld3D&) = delete;
    PhysicsWorld3D& operator=(const PhysicsWorld3D&) = delete;

    void step(float dt);
    std::span<const ContactEvent3D> contacts() const;   // of the last step, in a fixed order; valid until the next

    // For the entity of a dynamic body or of a character; ignored for others. Impulses change the velocity in the
    // component at once, or in the next step when the entity is new.
    void apply_impulse(Entity e, Vec3 impulse);         // newton seconds, at the centre of mass
    void apply_impulse_at(Entity e, Vec3 impulse, Vec3 point);
    void apply_force(Entity e, Vec3 force);             // newton, for the next step
    void apply_torque(Entity e, Vec3 torque);           // newton metres, for the next step
    float mass(Entity e) const;                         // 0 when static, kinematic or before the first step

    void set_gravity(Vec3 gravity);                     // metres per second squared
    Vec3 gravity() const;

    // Queries see the bodies as they were after the last step. What is inside a mesh does not touch it.
    // A ray does not hit a shape that it starts in; a sphere that touches something at the start hits it at 0.
    std::optional<RayHit3D> raycast(Vec3 from, Vec3 to, const QueryFilter3D& filter = {}) const;   // closest hit
    std::optional<RayHit3D> sphere_cast(Vec3 from, Vec3 to, float radius, const QueryFilter3D& filter = {}) const;
    // Sorted by entity.
    std::vector<Entity> overlap_box(Vec3 center, Vec3 size, Vec3 rotation, const QueryFilter3D& filter = {}) const;
    std::vector<Entity> overlap_sphere(Vec3 center, float radius, const QueryFilter3D& filter = {}) const;

    // Outlines of all colliders and characters. Colours as in 2D.
    void debug_lines(const std::function<void(Vec3 from, Vec3 to, Color)>& line) const;

    struct Impl;                        // private to the module

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

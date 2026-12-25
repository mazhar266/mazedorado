#pragma once
// Box2D behind the ECS. Components are the only state game code changes:
//  - Before a step, new, changed or removed RigidBody, Collider, Tilemap and Transform scale values are applied.
//    A Transform or velocity that differs from what the last step wrote is taken as set by the game.
//  - After a step, Transform (position, rotation z) and RigidBody velocities are written back.
//  - Transform scale multiplies Collider size and offset. Tilemap colliders are chains, so bodies do not
//    catch on the edges between tiles.
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "maze/core/math.hpp"
#include "maze/ecs/entity.hpp"
#include "maze/physics2d/components.hpp"

namespace maze {

class AssetManager;
class Registry;
class Renderer2D;

struct PhysicsConfig {
    Vec2 gravity;                       // units per second squared, y down. Default: none
    float units_per_meter = 32.0f;      // Box2D works best with objects of 0.1 to 10 meters
    int substeps = 4;
};

// One pair, reported once. Sensors detect all non-sensor colliders, static ones and tilemaps included,
// but not other sensors.
struct ContactEvent {
    enum class Kind { Begin, End };
    Kind kind = Kind::Begin;
    Entity a;                           // may already be destroyed in End events
    Entity b;
    bool sensor = false;                // a or b is a sensor
    Vec2 point;                         // world position; Begin events that are not sensor events only
    Vec2 normal;                        // from a to b, length 1; as above
};

struct QueryFilter {
    std::vector<std::string> layers;    // empty: all
    Entity ignore;
    bool sensors = false;               // include sensors
};

struct RayHit {
    Entity entity;
    Vec2 point;
    Vec2 normal;
    float distance = 0.0f;
};

class PhysicsWorld {
public:
    // Follows one registry for its whole life; clearing the registry removes all bodies.
    PhysicsWorld(Registry& registry, AssetManager& assets, const PhysicsConfig& config);
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    void step(float dt);
    std::span<const ContactEvent> contacts() const;     // of the last step; valid until the next

    // Mass is density times area in square meters. Ignored for entities without a dynamic body.
    void apply_impulse(Entity e, Vec2 impulse);         // changes velocity by impulse / mass, in units per second
    void apply_force(Entity e, Vec2 force);             // for the next step
    float mass(Entity e) const;                         // 0 when static, kinematic or without body

    void set_gravity(Vec2 gravity);
    Vec2 gravity() const;

    // Queries see the bodies as they were after the last step. Results are in no special order.
    std::optional<RayHit> raycast(Vec2 from, Vec2 to, const QueryFilter& filter = {}) const;   // closest hit
    std::vector<Entity> overlap_box(Vec2 center, Vec2 size, const QueryFilter& filter = {}) const;
    std::vector<Entity> overlap_circle(Vec2 center, float radius, const QueryFilter& filter = {}) const;

    void debug_draw(Renderer2D& renderer) const;        // outlines in the current view

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

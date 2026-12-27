// Bodies and colliders below other entities.
#include <doctest/doctest.h>

#include <cmath>
#include <limits>

#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/physics2d/components.hpp"
#include "maze/physics2d/physics_world.hpp"
#include "maze/render2d/components.hpp"
#include "maze/render2d/scene_renderer.hpp"

using namespace maze;

namespace {

constexpr float kStep = 1.0f / 60.0f;

struct World {
    JobSystem jobs{1};
    EventBus events;
    AssetManager assets{jobs, events};
    Registry registry;
    PhysicsWorld physics;

    explicit World(Vec2 gravity = {}) : physics(registry, assets, PhysicsConfig{gravity, 32.0f, 4}) {}
    Entity add(Vec2 position, Entity parent = {}) {
        const Entity e = registry.create();
        registry.add<Transform>(e, {{position.x, position.y, 0.0f}, {}, {1.0f, 1.0f, 1.0f}});
        REQUIRE(registry.set_parent(e, parent).ok());
        return e;
    }
    Collider& collider(Entity e, Vec2 size) {
        Collider c;
        c.size = size;
        return registry.add<Collider>(e, c);
    }
    std::vector<ContactEvent> run(int steps) {
        std::vector<ContactEvent> all;
        for (int i = 0; i < steps; ++i) {
            physics.step(kStep);
            all.insert(all.end(), physics.contacts().begin(), physics.contacts().end());
        }
        return all;
    }
    Vec2 position(Entity e) { return world_transform(registry, e).position.xy(); }
};

bool near(Vec2 a, Vec2 b, float most = 0.5f) { return length(a - b) <= most; }

}  // namespace

TEST_CASE("parents: a body falls in the world, not in its parent") {
    World w{{0.0f, 500.0f}};
    const Entity floor = w.add({0.0f, 300.0f});
    w.collider(floor, {2000.0f, 20.0f});
    const Entity group = w.add({100.0f, 50.0f});
    w.registry.get<Transform>(group).rotation.z = 90.0f;
    w.registry.get<Transform>(group).scale = {2.0f, 2.0f, 1.0f};
    const Entity box = w.add({10.0f, 0.0f}, group);
    w.registry.get<Transform>(box).position.z = 7.0f;
    w.collider(box, {16.0f, 16.0f});
    w.registry.add<RigidBody>(box);
    CHECK(near(w.position(box), {100.0f, 70.0f}, 0.001f));
    w.physics.apply_impulse(box, {32.0f, 0.0f});  // 1 kg: a square of 32 units, which is 1 metre
    CHECK(near(w.registry.get<RigidBody>(box).velocity, {32.0f, 0.0f}, 0.01f));
    w.registry.get<RigidBody>(box).velocity = {};
    w.run(180);
    CHECK(near(w.position(box), {100.0f, 274.0f}, 1.0f));
    CHECK(near(w.registry.get<Transform>(box).position.xy(), {112.0f, 0.0f}));
    CHECK(w.registry.get<Transform>(box).position.z == 7.0f);
    // It sleeps, and rounding does not wake it.
    const Transform asleep = w.registry.get<Transform>(box);
    w.run(60);
    CHECK(w.registry.get<Transform>(box) == asleep);
    CHECK(w.registry.get<RigidBody>(box).velocity == Vec2{});
    // The game moves the parent.
    w.registry.get<Transform>(group).position.x = 400.0f;
    w.run(1);
    CHECK(near(w.position(box), {400.0f, 274.0f}, 1.0f));
    CHECK(w.physics.raycast({400.0f, 0.0f}, {400.0f, 280.0f})->entity == box);
}

TEST_CASE("parents: bodies below a moving body stay, colliders go with it") {
    World w;
    const Entity ship = w.add({0.0f, 0.0f});
    w.collider(ship, {32.0f, 32.0f});
    w.registry.add<RigidBody>(ship).velocity = {60.0f, 0.0f};
    w.registry.get<RigidBody>(ship).type = BodyType::Kinematic;
    w.registry.get<RigidBody>(ship).angular_velocity = 90.0f;
    const Entity crate = w.add({0.0f, 100.0f}, ship);
    w.collider(crate, {10.0f, 10.0f});
    w.registry.add<RigidBody>(crate);
    const Entity arm = w.add({50.0f, 0.0f}, ship);  // without collider
    const Entity hand = w.add({10.0f, 0.0f}, arm);
    w.collider(hand, {10.0f, 10.0f}).sensor = true;
    const Entity target = w.add({60.0f, 60.0f});
    w.collider(target, {4.0f, 4.0f});
    const auto events = w.run(60);
    CHECK(near(w.position(ship), {60.0f, 0.0f}));
    CHECK(near(w.position(crate), {0.0f, 100.0f}));
    CHECK(near(w.position(hand), {60.0f, 60.0f}, 1.0f));
    REQUIRE(events.size() == 1);
    CHECK(events[0].a == hand);
    CHECK(events[0].b == target);
    CHECK(w.registry.get<Transform>(hand).position == Vec3{10.0f, 0.0f, 0.0f});
    // In the same step, not one later.
    CHECK(w.physics.raycast(w.position(hand) - Vec2{0.0f, 20.0f}, w.position(hand), QueryFilter{{}, target, true})
              ->entity == hand);
    w.registry.destroy(ship);
    w.run(1);
    CHECK_FALSE(w.physics.raycast({-50.0f, 100.0f}, {50.0f, 100.0f}));
}

TEST_CASE("parents: a new parent and bad values") {
    World w;
    const Entity a = w.add({100.0f, 0.0f}), box = w.add({5.0f, 5.0f});
    w.collider(box, {10.0f, 10.0f});
    w.registry.add<RigidBody>(box);
    w.run(1);
    REQUIRE(set_parent(w.registry, box, a, KeepWorld::Yes).ok());
    w.run(5);
    CHECK(near(w.position(box), {5.0f, 5.0f}, 0.001f));
    REQUIRE(set_parent(w.registry, box, {}, KeepWorld::No).ok());
    w.run(5);
    CHECK(near(w.position(box), {-95.0f, 5.0f}, 0.001f));
    REQUIRE(set_parent(w.registry, box, a, KeepWorld::Yes).ok());
    const Entity child = w.add({5.0f, 5.0f}, a), middle = w.add({1.0f, 1.0f}, a), wall = w.add({9.0f, 0.0f}, middle);
    w.collider(child, {4.0f, 4.0f});
    w.registry.add<RigidBody>(child).velocity = {3.0f, 1.0f};
    w.collider(wall, {4.0f, 4.0f});
    constexpr float kInfinity = std::numeric_limits<float>::infinity();
    for (const float bad : {0.0f, 1e-38f, 1e-20f, 1e30f, 3e38f, -3e38f, kInfinity, std::nanf("")}) {
        CAPTURE(bad);
        for (const Entity parent : {a, middle}) {
            const Transform good = w.registry.get<Transform>(parent);
            for (float Vec3::*axis : {&Vec3::x, &Vec3::y, &Vec3::z}) {
                for (Vec3 Transform::*part : {&Transform::scale, &Transform::position, &Transform::rotation}) {
                    w.registry.get<Transform>(parent).*part.*axis = bad;
                    w.run(3);
                    w.registry.get<Transform>(parent) = good;
                    w.run(1);
                }
            }
        }
    }
    // With good values everything works again.
    w.registry.destroy(child);
    for (const Entity e : {a, box, middle, wall})
        w.registry.get<Transform>(e) = {{20.0f, 0.0f, 0.0f}, {}, {1.0f, 1.0f, 1.0f}};
    w.registry.get<Transform>(a).position.x = 100.0f;
    w.registry.get<RigidBody>(box) = {};
    w.run(1);
    CHECK(near(w.position(box), {120.0f, 0.0f}, 0.001f));
    CHECK(w.physics.overlap_circle({120.0f, 0.0f}, 1.0f) == std::vector<Entity>{box});
    CHECK(w.physics.overlap_circle({140.0f, 0.0f}, 1.0f) == std::vector<Entity>{wall});
}

// render2d has no hierarchy tests of its own.
TEST_CASE("parents: cameras and bounds") {
    World w;
    const Vec2 viewport{100.0f, 100.0f};
    const Entity ship = w.add({200.0f, 0.0f});
    w.registry.get<Transform>(ship).rotation.z = 90.0f;
    const Entity head = w.add({50.0f, 0.0f}, ship);
    w.registry.add<Name>(head).value = "head";
    const Entity rig = w.add({1000.0f, 0.0f});
    w.registry.get<Transform>(rig).scale = {2.0f, 2.0f, 1.0f};
    const Entity eye = w.add({0.0f, 0.0f}, rig);
    w.registry.add<Camera>(eye).follow = "head";
    update_cameras(w.registry, viewport, kStep);
    CHECK(near(w.position(eye), {200.0f, 50.0f}, 0.001f));
    CHECK(near(w.registry.get<Transform>(eye).position.xy(), {-400.0f, 25.0f}, 0.001f));

    // Between two steps it moves like its target, also when only the parents move.
    store_previous_transforms(w.registry);
    w.registry.get<Transform>(ship).position.x = 220.0f;
    w.registry.get<Transform>(rig).position.y = 30.0f;
    update_cameras(w.registry, viewport, kStep);
    CHECK(near(active_camera_view(w.registry, viewport, 0.0f).center, {200.0f, 50.0f}, 0.001f));
    CHECK(near(active_camera_view(w.registry, viewport, 0.5f).center, {210.0f, 50.0f}, 0.001f));
    CHECK(near(active_camera_view(w.registry, viewport, 1.0f).center, {220.0f, 50.0f}, 0.001f));

    // Something below the camera cannot be followed: it would run away.
    REQUIRE(w.registry.set_parent(head, eye).ok());
    const Vec2 before = w.position(eye);
    update_cameras(w.registry, viewport, kStep);
    CHECK(w.position(eye) == before);

    const Entity picture = w.add({10.0f, 0.0f}, ship);
    Shape shape;
    shape.size = {20.0f, 4.0f};
    w.registry.add<Shape>(picture, shape);
    const Rect r = entity_bounds(w.assets, w.registry, picture);
    CHECK(near({r.x, r.y}, {218.0f, 0.0f}, 0.001f));
    CHECK(near({r.w, r.h}, {4.0f, 20.0f}, 0.001f));
}

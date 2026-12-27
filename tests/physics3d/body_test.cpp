#include "maze/ecs/component_registry.hpp"
#include "world.hpp"

using namespace test;

TEST_CASE("components: names, defaults and versions") {
    ComponentRegistry components;
    register_ecs_components(components);
    register_physics3d_components(components);
    Registry registry;
    const Entity e = registry.create();
    for (const char* name : {"RigidBody3D", "Collider3D", "CharacterController3D"}) {
        CAPTURE(name);
        const ComponentInfo* info = components.find(name);
        REQUIRE(info);
        CHECK(info->since == 2);
        CHECK(info->only_in == Dimension::Three);
        info->add_default(registry, e);
        const Json saved = components.save(registry, e, *info);
        CHECK(components.apply(registry, e, *info, saved).ok());
        CHECK(components.save(registry, e, *info) == saved);
        CHECK_FALSE(components.apply(registry, e, *info, Json{{"bad", 1}}).ok());
    }
    const ComponentInfo& collider = *components.find("Collider3D");
    REQUIRE(components
                .apply(registry, e, collider,
                       Json{{"shape", "mesh"}, {"model", "models/level"}, {"collides_with", {"a", "b"}}})
                .ok());
    CHECK(registry.get<Collider3D>(e).shape == ColliderShape3D::Mesh);
    CHECK(registry.get<Collider3D>(e).model.str() == "models/level");
    CHECK_FALSE(components.apply(registry, e, collider, Json{{"restitution", 2}}).ok());
    CHECK_FALSE(components.find("CharacterController3D")->find_field("on_ground"));
}

TEST_CASE("bodies: free fall") {
    World w;
    const Entity e = w.add({0, 100, 0}, World::box({1, 1, 1}), World::body());
    w.run(60);
    CHECK(w.at(e).position.y == doctest::Approx(100.0f - 0.5f * 9.81f).epsilon(0.002));
    CHECK(w.rigid(e).velocity.y == doctest::Approx(-9.81f).epsilon(0.001));
    CHECK(w.at(e).rotation == Vec3{});
}

TEST_CASE("bodies: every shape comes to rest on the floor and sleeps") {
    struct Case {
        ColliderShape3D shape;
        Vec3 size;
        float rest;
    };
    const Case cases[] = {
        {ColliderShape3D::Box, {1, 2, 1}, 1.0f},     {ColliderShape3D::Sphere, {1, 9, 9}, 0.5f},
        {ColliderShape3D::Capsule, {1, 3, 9}, 1.5f}, {ColliderShape3D::Cylinder, {2, 1, 9}, 0.5f},
        {ColliderShape3D::Capsule, {2, 1, 9}, 0.5f}, {ColliderShape3D::Box, {0.1f, 0.1f, 0.1f}, 0.05f}};
    for (const Case& c : cases) {
        CAPTURE(static_cast<int>(c.shape));
        World w;
        w.floor();
        const Entity e = w.add({0, c.rest + 0.5f, 0}, World::shape(c.shape, c.size), World::body());
        w.run(300);
        CHECK(near(w.at(e).position, {0, c.rest, 0}, 0.025f));
        CHECK(w.rigid(e).velocity == Vec3{});
        const Transform asleep = w.at(e);
        w.run(60);
        CHECK(w.at(e) == asleep);
    }
}

TEST_CASE("bodies: types") {
    World w;
    const Entity still = w.add({0, 5, 0}, World::box({1, 1, 1}), World::body(BodyType3D::Static, {1, 0, 0}));
    const Entity lift = w.add({5, 5, 0}, World::box({1, 1, 1}), World::body(BodyType3D::Kinematic, {0, 1, 0}));
    w.rigid(lift).angular_velocity = {0, 90, 0};
    w.run(60);
    CHECK(w.at(still).position == Vec3{0, 5, 0});
    CHECK(near(w.at(lift).position, {5, 6, 0}));
    CHECK(w.at(lift).rotation.y == doctest::Approx(90.0f).epsilon(0.001));
    CHECK(w.rigid(lift).velocity == Vec3{0, 1, 0});
    CHECK(w.physics->mass(still) == 0.0f);
    CHECK(w.physics->mass(lift) == 0.0f);
    w.rigid(lift).type = BodyType3D::Dynamic;  // goes on with its velocity
    w.run(1);
    CHECK(w.rigid(lift).velocity.y == doctest::Approx(1.0f - 9.81f * kStep).epsilon(0.01));
    CHECK(w.physics->mass(lift) == doctest::Approx(1000.0f));
    w.registry.remove<RigidBody3D>(lift);
    const Vec3 before = w.at(lift).position;
    w.run(10);
    CHECK(w.at(lift).position == before);
}

TEST_CASE("bodies: mass, impulses, forces and torques") {
    World w{Vec3{}};
    Collider3D c = World::box({1, 2, 0.5f});
    c.density = 100.0f;
    RigidBody3D free = World::body();
    free.angular_damping = 0.0f;
    const Entity e = w.add({0, 0, 0}, c, free);
    CHECK(w.physics->mass(e) == 0.0f);
    w.physics->apply_impulse(e, {50, 0, 0});  // new: with the next step
    w.run(1);
    CHECK(w.physics->mass(e) == doctest::Approx(100.0f));
    CHECK(near(w.rigid(e).velocity, {0.5f, 0, 0}, 1e-5f));
    w.physics->apply_impulse(e, {0, 100, 0});
    CHECK(near(w.rigid(e).velocity, {0.5f, 1, 0}, 1e-5f));  // at once
    for (int i = 0; i < 60; ++i) {
        w.physics->apply_force(e, {0, 0, 100});
        w.physics->apply_force(e, {0, 0, 100});
        w.run(1);
    }
    CHECK(near(w.rigid(e).velocity, {0.5f, 1, 2}, 1e-3f));
    w.rigid(e).mass = 10.0f;
    w.rigid(e).velocity = {};
    w.run(1);
    CHECK(w.physics->mass(e) == doctest::Approx(10.0f));
    // About y: 10 / 12 * (1 + 0.25) = 1.0417 kg m^2.
    w.physics->apply_impulse_at(e, {0, 0, -2}, w.at(e).position + Vec3{0.5f, 0, 0});
    CHECK(w.rigid(e).angular_velocity.y == doctest::Approx(to_degrees(1.0f / 1.0417f)).epsilon(0.001));
    CHECK(w.rigid(e).velocity.z == doctest::Approx(-0.2f));
    w.rigid(e).angular_velocity = {};
    for (int i = 0; i < 60; ++i) {
        w.physics->apply_torque(e, {0, 1.0417f, 0});
        w.run(1);
    }
    CHECK(w.rigid(e).angular_velocity.y == doctest::Approx(to_degrees(1.0f)).epsilon(0.01));
}

TEST_CASE("bodies: damping, gravity scale, locked rotation") {
    World w;
    const Entity slow = w.add({0, 0, 0}, World::box({1, 1, 1}), World::body(BodyType3D::Dynamic, {10, 0, 0}));
    w.rigid(slow).gravity_scale = 0.0f;
    w.rigid(slow).linear_damping = 1.0f;
    const Entity up = w.add({9, 0, 0}, World::box({1, 1, 1}), World::body());
    w.rigid(up).gravity_scale = -1.0f;
    const Entity locked = w.add({0, 0, 20}, World::box({1, 1, 1}), World::body());
    w.rigid(locked).gravity_scale = 0.0f;
    w.rigid(locked).lock_rotation_x = w.rigid(locked).lock_rotation_z = true;
    w.run(1);
    w.physics->apply_impulse_at(locked, {500, 0, 700}, {0.5f, 0.4f, 20.3f});
    w.run(60);
    CHECK(w.rigid(slow).velocity.x == doctest::Approx(10.0f * std::exp(-1.0f)).epsilon(0.03));
    CHECK(w.rigid(up).velocity.y > 9.0f);
    CHECK(std::abs(w.at(locked).rotation.y) > 1.0f);
    CHECK(std::abs(w.at(locked).rotation.x) < 0.01f);
    CHECK(std::abs(w.at(locked).rotation.z) < 0.01f);
    w.rigid(locked).lock_rotation_y = true;
    w.rigid(locked).angular_velocity = {0, 90, 0};
    w.at(locked).rotation = {0, 270, 0};
    w.run(30);
    CHECK(w.at(locked).rotation == Vec3{0, 270, 0});  // the numbers stay as the game wrote them
}

TEST_CASE("bodies: friction and restitution") {
    World w;
    const Entity floor = w.floor();
    w.collider(floor).friction = 1.0f;
    Collider3D ice = World::box({1, 1, 1}), rough = ice, ball = World::shape(ColliderShape3D::Sphere);
    ice.friction = 0.0f;
    rough.friction = 1.0f;
    ball.restitution = 1.0f;
    const Entity a = w.add({0, 0.5f, 0}, ice, World::body(BodyType3D::Dynamic, {5, 0, 0}));
    const Entity b = w.add({0, 0.5f, 10}, rough, World::body(BodyType3D::Dynamic, {5, 0, 0}));
    const Entity c = w.add({0, 3.5f, 20}, ball, World::body());
    float highest = 0.0f;
    for (int i = 0; i < 120; ++i) {
        w.run(1);
        if (i > 60) highest = std::max(highest, w.at(c).position.y);
    }
    CHECK(w.rigid(a).velocity.x == doctest::Approx(5.0f).epsilon(0.01));
    CHECK(near(w.rigid(b).velocity, {}, 0.05f));
    CHECK(w.at(b).position.x == doctest::Approx(25.0f / (2.0f * 9.81f)).epsilon(0.1));
    CHECK(highest > 3.0f);
    // Values can change while they touch.
    w.collider(a).friction = 1.0f;
    w.run(60);
    CHECK(near(w.rigid(a).velocity, {}, 0.05f));
}

TEST_CASE("bodies: a fast one passes through a thin wall unless it is continuous") {
    for (const bool continuous : {false, true}) {
        World w{Vec3{}};
        const Entity wall = w.add({10, 0, 0}, World::box({0.05f, 10, 10}));
        const Entity bullet = w.add({0, 0, 0}, World::shape(ColliderShape3D::Sphere, {0.1f, 0, 0}),
                                    World::body(BodyType3D::Dynamic, {403, 0, 0}));
        w.rigid(bullet).continuous = continuous;
        const auto events = w.run(10);
        CHECK((w.at(bullet).position.x < 10.0f) == continuous);
        CHECK(count(events, kBegin) == (continuous ? 1 : 0));
        if (!continuous) continue;
        CHECK(events[0].a == wall);
        CHECK(events[0].b == bullet);
        CHECK(near(events[0].normal, {-1, 0, 0}));
        CHECK(events[0].speed == doctest::Approx(403.0f).epsilon(0.01));
    }
}

TEST_CASE("bodies: the game moves them") {
    World w;
    w.floor();
    const Entity e = w.add({0, 0.5f, 0}, World::box({1, 1, 1}), World::body());
    w.run(120);  // asleep
    w.at(e).position = {20, 5, 0};
    w.at(e).rotation = {0, 45, 0};
    w.run(1);
    CHECK(near(w.at(e).position, {20, 5, 0}));
    CHECK(near(w.at(e).rotation, {0, 45, 0}));
    w.run(180);
    CHECK(near(w.at(e).position, {20, 0.5f, 0}, 0.03f));
    w.rigid(e).velocity = {0, 5, 0};
    w.run(5);
    CHECK(w.at(e).position.y > 0.8f);
    // Something under a sleeping body goes away.
    World v;
    const Entity table = v.add({0, 0, 0}, World::box({2, 1, 2}));
    const Entity cup = v.add({0, 1, 0}, World::box({1, 1, 1}), World::body());
    v.run(120);
    CHECK(v.rigid(cup).velocity == Vec3{});
    SUBCASE("destroyed") { v.registry.queue_destroy(table); }
    SUBCASE("moved") { v.at(table).position.x = 50.0f; }
    SUBCASE("smaller") { v.collider(table).size = {2, 0.1f, 2}; }
    SUBCASE("a sensor") { v.collider(table).sensor = true; }
    SUBCASE("other layers") { v.collider(table).collides_with = {"nobody"}; }
    SUBCASE("the collider is removed") { v.registry.remove<Collider3D>(table); }
    v.run(30);
    CHECK(v.at(cup).position.y < 0.6f);
}

TEST_CASE("bodies: scale and offset") {
    World w;
    w.floor();
    const Entity e = w.entity({0, 5, 0}, {}, {2, 3, 1});
    Collider3D c = World::box({1, 1, 1});
    c.offset = {0, 0.5f, 0};  // stands on its origin
    w.registry.add<Collider3D>(e, c);
    w.registry.add<RigidBody3D>(e, World::body());
    w.run(180);
    CHECK(near(w.at(e).position, {}, 0.03f));
    CHECK(w.at(e).scale == Vec3{2, 3, 1});
    CHECK(w.physics->mass(e) == doctest::Approx(6000.0f));
    CHECK(w.physics->raycast({0, 9, 0}, {0, 0, 0})->distance == doctest::Approx(6.0f).epsilon(0.01));
    w.at(e).scale = {1, 1, 1};
    w.run(2);
    CHECK(w.physics->mass(e) == doctest::Approx(1000.0f));
    CHECK(w.physics->raycast({0, 9, 0}, {0, 0, 0})->distance == doctest::Approx(8.0f).epsilon(0.01));
}

TEST_CASE("bodies: gravity can change") {
    World w{Vec3{}};
    const Entity e = w.add({0, 0, 0}, World::box({1, 1, 1}), World::body());
    w.run(60);
    CHECK(w.at(e).position == Vec3{});
    w.physics->set_gravity({3, 0, 0});  // it sleeps
    w.run(60);
    CHECK(w.rigid(e).velocity.x == doctest::Approx(3.0f).epsilon(0.01));
    CHECK(w.physics->gravity() == Vec3{3, 0, 0});
}

TEST_CASE("bodies: a stack stands") {
    World w;
    w.floor();
    std::vector<Entity> boxes;
    for (int i = 0; i < 10; ++i)
        boxes.push_back(w.add({0, 0.5f + static_cast<float>(i), 0}, World::box({1, 1, 1}), World::body()));
    w.run(600);
    for (int i = 0; i < 10; ++i) {
        CHECK(near(w.at(boxes[static_cast<std::size_t>(i)]).position, {0, 0.5f + static_cast<float>(i), 0}, 0.2f));
        CHECK(w.rigid(boxes[static_cast<std::size_t>(i)]).velocity == Vec3{});
    }
}

// --- Compound bodies and parents -----------------------------------------------

TEST_CASE("compound: colliders below a body belong to it") {
    World w;
    w.floor();
    // A table: a plate on four legs. The legs are two levels down.
    const Entity table = w.add({0, 3, 0}, World::box({2, 0.1f, 2}), World::body(), {0, 30, 0});
    const Entity group = w.registry.create();  // without Transform
    REQUIRE(w.registry.set_parent(group, table).ok());
    std::vector<Entity> legs;
    for (int i = 0; i < 4; ++i) {
        const Entity leg =
            w.add({i % 2 == 0 ? -0.9f : 0.9f, -0.55f, i < 2 ? -0.9f : 0.9f}, World::box({0.1f, 1, 0.1f}));
        REQUIRE(w.registry.set_parent(leg, group).ok());
        legs.push_back(leg);
    }
    const auto events = w.run(180);
    CHECK(near(w.at(table).position, {0, 1.05f, 0}, 0.03f));
    CHECK(w.at(table).rotation.y == doctest::Approx(30.0f).epsilon(0.01));
    CHECK(w.at(legs[0]).position == Vec3{-0.9f, -0.55f, -0.9f});
    CHECK(w.physics->mass(table) == doctest::Approx(1000.0f * (0.4f + 4 * 0.01f)));
    // The contacts are those of the legs.
    CHECK(count(events, kBegin) == 4);
    for (const ContactEvent3D& e : events)
        CHECK(std::find(legs.begin(), legs.end(), e.b) != legs.end());
    const Vec3 foot = w.position(legs[3]);
    const auto hit = w.physics->raycast(foot + Vec3{0, 0, 5}, foot);
    REQUIRE(hit);
    CHECK(hit->entity == legs[3]);

    SUBCASE("without two legs it falls over") {
        w.registry.queue_destroy(legs[0]);
        w.registry.queue_destroy(legs[2]);
        w.run(120);
        CHECK(std::abs(w.at(table).rotation.z) + std::abs(w.at(table).rotation.x) > 10.0f);
    }
    SUBCASE("a leg with its own body falls off") {
        w.registry.add<RigidBody3D>(legs[0], World::body());
        w.run(1);
        CHECK(w.physics->mass(table) == doctest::Approx(1000.0f * (0.4f + 3 * 0.01f)));
        CHECK(w.physics->mass(legs[0]) == doctest::Approx(10.0f));
    }
    SUBCASE("a leg that leaves is a static collider") {
        REQUIRE(set_parent(w.registry, legs[0], {}, KeepWorld::Yes).ok());
        w.rigid(table).velocity = {0, 5, 0};
        w.run(20);
        CHECK(near(w.position(legs[0]), {}, 1.6f));
        CHECK(w.position(legs[1]).y > 1.0f);
        CHECK(w.physics->mass(legs[0]) == 0.0f);
    }
}

TEST_CASE("compound: colliders with different layers") {
    World w;
    const Entity floor = w.floor();
    w.collider(floor).layer = "ground";
    // The sphere passes through the floor, the box does not.
    Collider3D ghost = World::shape(ColliderShape3D::Sphere, {1, 0, 0});
    ghost.collides_with = {"other"};
    const Entity body = w.add({0, 2, 0}, World::box({2, 0.2f, 2}), World::body());
    const Entity ball = w.add({0, -0.5f, 0}, ghost);
    REQUIRE(w.registry.set_parent(ball, body).ok());
    const auto events = w.run(120);
    CHECK(w.at(body).position.y == doctest::Approx(0.1f).epsilon(0.3));
    REQUIRE(count(events, kBegin) == 1);
    CHECK(events[0].b == body);
    // A query sees one of them.
    QueryFilter3D filter;
    filter.layers = {"ground"};
    CHECK(w.physics->overlap_sphere({0, 0, 0}, 3.0f, filter) == std::vector<Entity>{floor});
}

TEST_CASE("parents: a body below others stays in the world") {
    World w;
    w.floor();
    const Entity group = w.entity({10, 0, 0}, {0, 90, 0}, {2, 2, 2});
    const Entity e = w.add({0, 3, 1}, World::box({0.5f, 0.5f, 0.5f}), World::body());
    REQUIRE(w.registry.set_parent(e, group).ok());
    CHECK(near(w.position(e), {12, 6, 0}));
    w.run(240);
    CHECK(near(w.position(e), {12, 0.5f, 0}, 0.03f));
    CHECK(near(w.at(e).position, {0, 0.25f, 1}, 0.02f));
    const Transform asleep = w.at(e);
    w.run(10);
    CHECK(w.at(e) == asleep);  // rounding does not wake it
    // The game moves the group: the body goes with it.
    w.at(group).position.x = 20.0f;
    w.run(1);
    CHECK(near(w.position(e), {22, 0.5f, 0}, 0.03f));

    // A body below a body: each moves on its own.
    const Entity ship = w.add({0, 50, 0}, World::box({5, 1, 5}), World::body(BodyType3D::Kinematic, {3, 0, 0}));
    const Entity crate = w.add({0, 1, 0}, World::box({1, 1, 1}), World::body());
    REQUIRE(w.registry.set_parent(crate, ship).ok());
    w.rigid(crate).gravity_scale = 0.0f;
    w.run(60);
    CHECK(near(w.position(crate), {0, 51, 0}, 0.05f));
    CHECK(near(w.at(crate).position, {-3, 1, 0}, 0.05f));
    // Destroying the parent destroys the bodies below.
    w.registry.queue_destroy(ship);
    w.run(2);
    CHECK_FALSE(w.physics->raycast({0, 60, 0}, {0, 45, 0}));
}

TEST_CASE("parents: a collider without body goes with its parent") {
    World w;
    const Entity door = w.entity({0, 0, 0});
    const Entity panel = w.add({1, 0, 0}, World::box({2, 2, 0.1f}));
    REQUIRE(w.registry.set_parent(panel, door).ok());
    w.run(1);
    CHECK(w.physics->raycast({1, 0, 5}, {1, 0, -5}));
    w.at(door).rotation.y = 90.0f;
    w.run(1);
    CHECK_FALSE(w.physics->raycast({1, 0, 5}, {1, 0, -5}));
    CHECK(w.physics->raycast({5, 0, -1}, {-5, 0, -1})->entity == panel);
    // Deep below something that moves by physics it is there in the same step.
    const Entity cart = w.add({0, 10, 0}, World::box({1, 1, 1}), World::body(BodyType3D::Kinematic, {60, 0, 0}));
    REQUIRE(w.registry.set_parent(door, cart).ok());
    w.registry.add<RigidBody3D>(panel, World::body(BodyType3D::Static));
    w.run(5);
    const Vec3 at = w.position(panel);
    CHECK(at.x == doctest::Approx(5.0f).epsilon(0.01));
    CHECK(w.physics->overlap_box(at, {0.01f, 0.5f, 0.5f}, {}) == std::vector<Entity>{panel});
}

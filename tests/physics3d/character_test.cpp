#include "world.hpp"

using namespace test;

namespace {

// Walks as a script does: x and z in every step, y left alone.
void walk(World& w, Entity e, Vec3 way, int steps) {
    for (int i = 0; i < steps; ++i) {
        w.walker(e).velocity.x = way.x;
        w.walker(e).velocity.z = way.z;
        w.run(1);
    }
}

}  // namespace

TEST_CASE("character: falls, lands without a jump and stands still") {
    World w;
    const Entity floor = w.floor();
    const Entity e = w.character({0, 3, 0});
    w.run(30);
    CHECK_FALSE(w.walker(e).on_ground);
    CHECK(w.walker(e).velocity.y == doctest::Approx(-9.81f * 0.5f).epsilon(0.001));
    const auto events = w.run(60);
    REQUIRE(events.size() == 1);
    CHECK(events[0].a == floor);
    CHECK(events[0].b == e);
    CHECK(near(events[0].normal, {0, 1, 0}));
    CHECK(events[0].speed == doctest::Approx(std::sqrt(2 * 9.81f * 3)).epsilon(0.03));
    CHECK(w.walker(e).on_ground);
    CHECK(w.walker(e).velocity == Vec3{});
    CHECK(std::abs(w.at(e).position.y) < 0.003f);
    const Vec3 stands = w.at(e).position;
    for (int i = 0; i < 300; ++i) {
        CHECK(w.run(1).empty());
        REQUIRE(w.walker(e).on_ground);
        REQUIRE(near(w.at(e).position, stands, 1e-3f));
    }
}

TEST_CASE("character: walks, and keeps a velocity that nobody changes") {
    World w;
    w.floor();
    const Entity e = w.character({0, 0, 0});
    w.run(2);
    w.walker(e).velocity = {3, 0, 4};
    for (int i = 0; i < 120; ++i) {
        w.run(1);
        REQUIRE(w.walker(e).velocity == Vec3{3, 0, 4});
        REQUIRE(w.walker(e).on_ground);
    }
    CHECK(near(w.at(e).position, {6, 0, 8}, 0.02f));
}

TEST_CASE("character: jumps") {
    World w;
    w.floor();
    const Entity e = w.character({0, 0, 0});
    w.run(5);
    w.walker(e).velocity = {2, 5, 0};
    float highest = 0.0f;
    int steps = 0;
    do {
        w.run(1);
        highest = std::max(highest, w.at(e).position.y);
        ++steps;
    } while (!w.walker(e).on_ground && steps < 200);
    CHECK(highest == doctest::Approx(25.0f / (2 * 9.81f)).epsilon(0.05));
    CHECK(static_cast<float>(steps) * kStep == doctest::Approx(10.0f / 9.81f).epsilon(0.04));
    CHECK(w.walker(e).velocity == Vec3{2, 0, 0});
    // Against a ceiling.
    w.add({0, 2.4f + 0.5f, 0}, World::box({100, 1, 100}));
    w.walker(e).velocity = {0, 9, 0};
    w.run(8);
    CHECK(w.walker(e).velocity.y < 0.5f);
    CHECK(w.at(e).position.y < 0.61f);
}

TEST_CASE("character: walls") {
    World w;
    w.floor();
    const Entity wall = w.add({5, 0, 0}, World::box({1, 10, 100}));
    const Entity e = w.character({0, 0, 0});
    walk(w, e, {4, 0, 0}, 120);
    CHECK(w.at(e).position.x == doctest::Approx(4.2f).epsilon(0.005));
    CHECK(w.walker(e).velocity.x < 0.05f);
    CHECK(w.walker(e).on_ground);
    walk(w, e, {3, 0, 3}, 60);  // slides along
    CHECK(w.at(e).position.x == doctest::Approx(4.2f).epsilon(0.005));
    CHECK(w.at(e).position.z == doctest::Approx(3.0f).epsilon(0.03));
    CHECK(w.walker(e).velocity.z == doctest::Approx(3.0f).epsilon(0.03));
    CHECK(w.physics->raycast({0, 1, 3}, {9, 1, 3})->entity == e);
    // Very fast, against a thin wall.
    w.collider(wall).size.x = 0.02f;
    w.at(e).position = {-20, 0, 0};
    walk(w, e, {2000, 0, 0}, 10);
    CHECK(w.at(e).position.x < 5.0f);
}

TEST_CASE("character: slopes") {
    struct Case {
        float angle, max_slope;
        bool climbs;
    };
    for (const Case& c : {Case{30, 50, true}, Case{45, 50, true}, Case{60, 50, false}, Case{30, 20, false}}) {
        CAPTURE(c.angle);
        CAPTURE(c.max_slope);
        World w;
        w.floor();
        // A ramp that starts at x = 2 and rises to the right.
        const float r = to_radians(c.angle);
        const Vec3 along{std::cos(r), std::sin(r), 0}, up{-std::sin(r), std::cos(r), 0};
        w.add(Vec3{2, 0, 0} + along * 10.0f - up * 0.5f, World::box({20, 1, 20}), {0, 0, c.angle});
        CharacterController3D settings;
        settings.max_slope = c.max_slope;
        settings.step_height = 0.1f;
        const Entity e = w.character({0, 0, 0}, settings);
        walk(w, e, {3, 0, 0}, 120);
        if (!c.climbs) {
            CHECK(w.at(e).position.y < 0.3f);
            continue;
        }
        const Vec3 climbed = w.at(e).position;
        CHECK(climbed.y > 1.0f);
        CHECK(w.walker(e).on_ground);
        // The same speed along the slope as on the floor.
        walk(w, e, {3, 0, 0}, 30);
        CHECK(length(w.at(e).position - climbed) == doctest::Approx(1.5f).epsilon(0.05));
        // It does not slide when it stands.
        const Vec3 stands = w.at(e).position;
        walk(w, e, {}, 120);
        CHECK(near(w.at(e).position, stands, 0.02f));
        CHECK(w.walker(e).on_ground);
        // Downhill it stays on the ground.
        for (int i = 0; i < 40; ++i) {
            walk(w, e, {-5, 0, 0}, 1);
            REQUIRE(w.walker(e).on_ground);
        }
    }
}

TEST_CASE("character: slides down steep ground") {
    World w;
    const float r = to_radians(65.0f);
    const Vec3 up{-std::sin(r), std::cos(r), 0};
    w.add(-up * 0.5f, World::box({60, 1, 20}), {0, 0, 65});
    const Entity e = w.character(Vec3{0, 0.4f, 0});
    w.run(60);
    CHECK_FALSE(w.walker(e).on_ground);
    CHECK(w.at(e).position.y < -2.0f);  // free fall would be -4.9
    CHECK(w.at(e).position.x < -1.0f);
}

TEST_CASE("character: steps") {
    for (const float height : {0.1f, 0.28f, 0.5f}) {
        CAPTURE(height);
        World w;
        w.floor();
        for (int i = 0; i < 5; ++i) {
            const float top = height * static_cast<float>(i + 1);
            w.add({2.0f + static_cast<float>(i), top * 0.5f, 0}, World::box({1, top, 10}));
        }
        const Entity e = w.character({0, 0, 0});
        walk(w, e, {3, 0, 0}, 122);
        if (height > 0.3f) {
            CHECK(w.at(e).position.y < 0.05f);
            CHECK(w.at(e).position.x < 1.3f);
            continue;
        }
        CHECK(w.at(e).position.y == doctest::Approx(5 * height).epsilon(0.02));
        CHECK(w.at(e).position.x > 5.0f);
        // Down again, without falling.
        for (int i = 0; i < 100; ++i) {
            walk(w, e, {-3, 0, 0}, 1);
            REQUIRE(w.walker(e).on_ground);
        }
        CHECK(std::abs(w.at(e).position.y) < 0.02f);
    }
}

TEST_CASE("character: over a mesh of triangles") {
    World w;
    w.models["hills"] = ground(60, 60, [](float x, float z) { return 0.6f * std::sin(x * 0.7f) * std::cos(z * 0.5f); });
    w.open_models();
    Collider3D c = World::shape(ColliderShape3D::Mesh);
    c.model = AssetId("models/hills");
    w.add({0, 0, 0}, c);
    const Entity e = w.character({-20, 1.5f, -20});
    w.run(60);
    int in_air = 0;
    for (int i = 0; i < 400; ++i) {
        walk(w, e, {4, 0, 3}, 1);
        in_air += w.walker(e).on_ground ? 0 : 1;
    }
    CHECK(in_air == 0);
    CHECK(w.at(e).position.x > 4.0f);
}

TEST_CASE("character: goes with moving platforms") {
    World w;
    const Entity lift = w.add({0, -0.5f, 0}, World::box({6, 1, 6}), World::body(BodyType3D::Kinematic, {2, 0, 0}));
    const Entity e = w.character({0, 0.01f, 0});
    w.run(10);
    const float ahead = w.at(e).position.x - w.at(lift).position.x;
    w.run(60);
    CHECK(w.walker(e).on_ground);
    CHECK(w.walker(e).velocity == Vec3{});  // relative to the platform
    CHECK(w.at(e).position.x - w.at(lift).position.x == doctest::Approx(ahead).epsilon(0.01));
    // Up and down.
    for (const float speed : {3.0f, -3.0f}) {
        w.rigid(lift).velocity = {0, speed, 0};
        for (int i = 0; i < 60; ++i) {
            w.run(1);
            if (i < 3) continue;  // it starts at once, which nobody can follow
            REQUIRE(w.walker(e).on_ground);
            REQUIRE(w.at(e).position.y - w.at(lift).position.y - 0.5f < 0.06f);
        }
    }
    // It turns.
    w.rigid(lift).velocity = {};
    w.rigid(lift).angular_velocity = {0, 90, 0};
    w.at(e).position = w.at(lift).position + Vec3{2, 0.5f, 0};
    w.run(60);
    CHECK(near(w.at(e).position - w.at(lift).position, {0, 0.5f, -2}, 0.1f));
    // A jump on a moving platform lands on the same place of it.
    w.rigid(lift).angular_velocity = {};
    w.rigid(lift).velocity = {3, 0, 0};
    w.run(10);
    const float before = w.at(e).position.x - w.at(lift).position.x;
    w.walker(e).velocity.y = 4.0f;
    w.run(20);
    CHECK_FALSE(w.walker(e).on_ground);
    w.run(60);
    CHECK(w.walker(e).on_ground);
    CHECK(w.at(e).position.x - w.at(lift).position.x == doctest::Approx(before).epsilon(0.05));
}

TEST_CASE("character: is pushed by a moving wall, and pushes boxes") {
    World w;
    w.floor();
    const Entity wall = w.add({-3, 2, 0}, World::box({1, 4, 4}), World::body(BodyType3D::Kinematic, {2, 0, 0}));
    const Entity e = w.character({0, 0, 0});
    w.run(180);
    CHECK(w.at(e).position.x == doctest::Approx(w.at(wall).position.x + 0.8f).epsilon(0.02));
    w.registry.destroy(wall);

    Collider3D light = World::box({0.8f, 0.8f, 0.8f}), heavy = light;
    light.density = 20.0f;
    const Entity a = w.add({10, 0.4f, 0}, light, World::body());
    const Entity b = w.add({10, 0.4f, 9}, heavy, World::body());
    w.at(e).position = {8, 0, 0};
    walk(w, e, {3, 0, 0}, 120);
    CHECK(w.at(a).position.x > 12.0f);
    w.at(e).position = {8, 0, 9};
    walk(w, e, {3, 0, 0}, 120);
    CHECK(w.at(b).position.x < 10.05f);
    CHECK(w.at(e).position.x < 9.4f);
}

TEST_CASE("character: things fall on it and do not pass through") {
    World w;
    w.floor();
    const Entity e = w.character({0, 0, 0});
    Collider3D c = World::shape(ColliderShape3D::Sphere, {0.3f, 0, 0});
    c.density = 500.0f;
    const Entity ball = w.add({0.05f, 4, 0}, c, World::body());
    const auto events = w.run(60);
    CHECK(count(events, kBegin) >= 2);
    CHECK(near(w.at(e).position, {}, 0.01f));
    const Vec3 at = w.at(ball).position;
    CHECK(((at.y > 1.8f) || std::hypot(at.x, at.z) > 0.4f));
    // It stands on a box that can move.
    const Entity crate = w.add({5, 0.5f, 0}, World::box({1, 1, 1}), World::body());
    w.at(e).position = {5, 1.05f, 0};
    w.run(120);
    CHECK(w.walker(e).on_ground);
    CHECK(w.at(e).position.y == doctest::Approx(1.0f).epsilon(0.03));
    CHECK(near(w.at(crate).position, {5, 0.5f, 0}, 0.05f));
}

TEST_CASE("character: two of them block each other") {
    World w;
    w.floor();
    const Entity a = w.character({0, 0, 0}), b = w.character({3, 0, 0});
    std::vector<ContactEvent3D> events;
    for (int i = 0; i < 90; ++i) {
        w.walker(a).velocity.x = 2.0f;
        w.walker(b).velocity.x = -2.0f;
        const auto now = w.run(1);
        events.insert(events.end(), now.begin(), now.end());
    }
    CHECK(w.at(b).position.x - w.at(a).position.x == doctest::Approx(0.6f).epsilon(0.05));
    int pairs = 0;
    for (const ContactEvent3D& e : events)
        pairs += e.a == a && e.b == b && e.kind == kBegin ? 1 : 0;
    CHECK(pairs == 1);
    CHECK(count(events, kEnd) == 0);
}

TEST_CASE("character: layers, parts and changes at run time") {
    World w;
    w.floor();
    const Entity e = w.character({0, 0, 0});
    // A shield and an area belong to it: they go with it and do not block it.
    const Entity shield = w.add({0.4f, 1, 0}, World::box({0.1f, 1, 1}));
    const Entity reach = w.add({1, 1, 0}, World::sensor({1, 1, 1}));
    REQUIRE(w.registry.set_parent(shield, e).ok());
    REQUIRE(w.registry.set_parent(reach, e).ok());
    const Entity target = w.add({6, 1, 0}, World::box({1, 2, 1}));
    std::vector<ContactEvent3D> events;
    for (int i = 0; i < 100; ++i) {
        w.walker(e).velocity.x = 3.0f;
        const auto now = w.run(1);
        events.insert(events.end(), now.begin(), now.end());
    }
    CHECK(near(w.position(shield), w.at(e).position + Vec3{0.4f, 1, 0}));
    int found = 0;
    for (const ContactEvent3D& event : events)
        found += event.sensor && event.a == reach && event.b == target ? 1 : 0;
    CHECK(found == 1);
    CHECK(w.at(e).position.x == doctest::Approx(5.0f).epsilon(0.01));
    CHECK(w.physics->overlap_box(w.at(e).position + Vec3{0.4f, 1, 0}, {0.02f, 0.5f, 0.5f}, {}) ==
          std::vector<Entity>{shield});

    w.walker(e).collides_with = {"nothing"};
    walk(w, e, {3, 0, 0}, 20);
    CHECK(w.at(e).position.y < -0.1f);
    w.walker(e).collides_with = {};
    w.at(e).position = {0, 0, 5};
    w.walker(e).velocity = {};
    w.run(5);
    CHECK(w.walker(e).on_ground);
    // It ducks below a table, and stands up only where there is room.
    w.add({3, 1.5f, 5}, World::box({2, 0.4f, 4}));
    w.walker(e).height = 1.0f;
    walk(w, e, {3, 0, 0}, 60);
    CHECK(w.at(e).position.x == doctest::Approx(3.0f).epsilon(0.03));
    w.walker(e).height = 1.8f;
    walk(w, e, {}, 10);
    CHECK(w.walker(e).on_ground);
    CHECK_FALSE(w.physics->raycast({3, 1.2f, 0}, {3, 1.2f, 9}));
    walk(w, e, {3, 0, 0}, 60);
    CHECK(w.physics->raycast(w.at(e).position + Vec3{0, 1.5f, -3}, w.at(e).position + Vec3{0, 1.5f, 3})->entity == e);
    // Impulses and forces.
    CHECK(w.physics->mass(e) == doctest::Approx(70.0f));
    w.physics->apply_impulse(e, {0, 350, 0});
    CHECK(w.walker(e).velocity.y == doctest::Approx(5.0f));
    w.registry.remove<CharacterController3D>(e);
    w.run(2);
    CHECK_FALSE(w.physics->raycast(w.at(e).position + Vec3{0, 9, 0.7f}, w.at(e).position + Vec3{0, 0.1f, 0.7f}));
}

TEST_CASE("character: below a parent") {
    World w;
    w.floor();
    const Entity group = w.entity({10, 0, 0}, {0, 90, 0});
    const Entity e = w.character({0, 0, 0});
    REQUIRE(w.registry.set_parent(e, group).ok());
    w.at(e).rotation.y = 33.0f;
    walk(w, e, {2, 0, 0}, 60);  // velocities are those of the world
    CHECK(near(w.position(e), {12, 0, 0}, 0.05f));
    CHECK(near(w.at(e).position, {0, 0, 2}, 0.05f));
    CHECK(w.at(e).rotation == Vec3{0, 33, 0});
    // Teleport.
    w.at(group).position.x = 30.0f;
    walk(w, e, {}, 2);
    CHECK(near(w.position(e), {32, 0, 0}, 0.05f));
}

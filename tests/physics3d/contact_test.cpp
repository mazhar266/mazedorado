#include "world.hpp"

using namespace test;

TEST_CASE("contacts: begin and end once") {
    World w;
    const Entity floor = w.floor();
    const Entity e = w.add({3, 2, 0}, World::box({1, 1, 1}), World::body());
    auto events = w.run(400);  // long enough to sleep
    REQUIRE(events.size() == 1);
    CHECK(events[0].kind == kBegin);
    CHECK(events[0].a == floor);
    CHECK(events[0].b == e);
    CHECK_FALSE(events[0].sensor);
    CHECK(near(events[0].normal, {0, 1, 0}));
    CHECK(near(events[0].point, {3, 0, 0}, 0.05f));
    CHECK(events[0].speed == doctest::Approx(std::sqrt(2 * 9.81f * 1.5f)).epsilon(0.03));
    // It wakes up and touches still: nothing new.
    w.rigid(e).velocity = {0.5f, 0, 0};
    CHECK(w.run(200).empty());
    w.at(e).position = {3, 5, 0};
    events = w.run(5);
    REQUIRE(events.size() == 1);
    CHECK(events[0].kind == kEnd);
    CHECK(w.run(300).size() == 1);
    SUBCASE("destroyed while it sleeps") {
        w.registry.destroy(e);
        events = w.run(3);
        REQUIRE(events.size() == 1);
        CHECK(events[0].kind == kEnd);
        CHECK(events[0].b == e);
    }
    SUBCASE("the floor changes its form") {
        w.collider(floor).size = {50, 1, 50};
        CHECK(w.run(100).empty());
    }
    SUBCASE("the floor is teleported while it sleeps") {
        w.at(floor).position.y = -30.0f;
        events = w.run(20);
        REQUIRE(events.size() == 1);
        CHECK(events[0].kind == kEnd);
    }
}

TEST_CASE("contacts: destroy in a handler") {
    World w;
    w.floor();
    for (int i = 0; i < 50; ++i)
        w.add({static_cast<float>(i % 7), 1.0f + static_cast<float>(i) * 0.3f, static_cast<float>(i % 5)},
              World::box({0.8f, 0.8f, 0.8f}), World::body());
    int begins = 0;
    for (int i = 0; i < 300; ++i) {
        w.physics->step(kStep);
        for (const ContactEvent3D& e : w.physics->contacts()) {
            begins += e.kind == kBegin ? 1 : 0;
            if (e.kind == kBegin && w.registry.valid(e.b)) w.registry.queue_destroy(e.b);
        }
        w.registry.flush_destroyed();
    }
    CHECK(w.registry.size() == 1);  // all hit the floor or another box at last
    CHECK(begins >= 40);
    w.registry.clear();  // also in a full world
    w.run(2);
    CHECK_FALSE(w.physics->raycast({0, 9, 0}, {0, -9, 0}));
}

TEST_CASE("contacts: layers") {
    World w;
    Collider3D ground = World::box({50, 1, 50});
    ground.layer = "ground";
    ground.collides_with = {"player", "ground"};
    const Entity floor = w.add({0, -0.5f, 0}, ground);
    Collider3D player = World::box({1, 1, 1}), ghost = player, picky = player;
    player.layer = "player";
    ghost.layer = "ghost";
    picky.layer = "player";
    picky.collides_with = {"ghost"};
    const Entity a = w.add({0, 1, 0}, player, World::body());
    const Entity b = w.add({5, 1, 0}, ghost, World::body());
    const Entity c = w.add({10, 1, 0}, picky, World::body());
    const auto events = w.run(60);
    CHECK(w.at(a).position.y > 0.4f);
    CHECK(w.at(b).position.y < -1.0f);
    CHECK(w.at(c).position.y < -1.0f);
    REQUIRE(events.size() == 1);
    CHECK(events[0].a == floor);
    QueryFilter3D filter;
    filter.layers = {"player"};
    CHECK(w.physics->raycast({0, 9, 0}, {0, -9, 0}, filter)->entity == a);
    filter.layers = {"unknown"};
    CHECK_FALSE(w.physics->raycast({0, 9, 0}, {0, -9, 0}, filter));
}

TEST_CASE("sensors: enter and leave") {
    World w{Vec3{}};
    const Entity area = w.add({5, 0, 0}, World::sensor({2, 2, 2}));
    const Entity e = w.add({0, 0, 0}, World::box({1, 1, 1}), World::body(BodyType3D::Dynamic, {6, 0, 0}));
    const auto events = w.run(120);
    REQUIRE(events.size() == 2);
    for (const ContactEvent3D& event : events) {
        CHECK(event.sensor);
        CHECK(event.a == area);
        CHECK(event.b == e);
    }
    CHECK(events[0].kind == kBegin);
    CHECK(events[1].kind == kEnd);
    CHECK(w.rigid(e).velocity == Vec3{6, 0, 0});
}

TEST_CASE("sensors: what they find") {
    World w{Vec3{}};
    const Entity still = w.add({0, 0, 0}, World::box({1, 1, 1}));
    const Entity area = w.add({0.5f, 0, 0}, World::sensor({1, 1, 1}));
    w.add({0.2f, 0, 0}, World::sensor({1, 1, 1}));  // sensors do not find each other
    const Entity walker = w.character({0.9f, -0.2f, 0});
    Collider3D other = World::box({1, 1, 1});
    other.layer = "other";
    other.collides_with = {"nobody"};
    w.add({0, 0, 0}, other);
    auto events = w.run(1);
    REQUIRE(events.size() == 4);
    CHECK(events[0].a == area);
    CHECK(events[0].b == still);
    CHECK(events[1].b == walker);
    // It sleeps, or does not move: still inside.
    CHECK(w.run(100).empty());
    SUBCASE("the other one is destroyed") {
        w.registry.destroy(still);
        events = w.run(1);
        REQUIRE(events.size() == 2);
        CHECK(events[0].kind == kEnd);
        CHECK(events[0].b == still);
    }
    SUBCASE("the sensor is destroyed") {
        w.registry.destroy(area);
        events = w.run(1);
        REQUIRE(events.size() == 2);
        CHECK(events[0].a == area);
        CHECK(events[0].kind == kEnd);
    }
    SUBCASE("the sensor becomes solid") {
        w.collider(area).sensor = false;
        events = w.run(1);
        REQUIRE(events.size() >= 2);
        CHECK(events[0].kind == kEnd);
        CHECK(events[0].a == area);
    }
    SUBCASE("a changed size does not end what goes on") {
        w.collider(area).size = {1.1f, 1, 1};
        CHECK(w.run(1).empty());
    }
}

TEST_CASE("sensors: part of a body") {
    World w{Vec3{}};
    const Entity wall = w.add({5, 0, 0}, World::box({1, 9, 9}));
    const Entity car = w.add({0, 0, 0}, World::box({1, 1, 1}), World::body(BodyType3D::Kinematic, {6, 0, 0}));
    const Entity nose = w.add({1, 0, 0}, World::sensor({1, 1, 1}));
    REQUIRE(w.registry.set_parent(nose, car).ok());
    const auto events = w.run(36);  // 3.6 metres
    REQUIRE(events.size() == 1);    // not the car itself, although it overlaps the sensor
    CHECK(events[0].a == nose);
    CHECK(events[0].b == wall);
    CHECK(w.physics->mass(car) == 0.0f);
    // A body of only sensors moves too, and has their mass.
    const Entity cloud = w.add({0, 20, 0}, World::sensor({1, 1, 1}), World::body(BodyType3D::Dynamic, {0, 1, 0}));
    w.run(60);
    CHECK(near(w.at(cloud).position, {0, 21, 0}));
    CHECK(w.physics->mass(cloud) == doctest::Approx(1000.0f));
}

TEST_CASE("sensors: a fast one finds everything on its way, nearest first") {
    World w{Vec3{}};
    const Entity far = w.add({5, 0, 0}, World::box({0.1f, 1, 1}));
    const Entity close = w.add({2, 0, 0}, World::box({0.1f, 1, 1}));
    const Entity shot =
        w.add({0, 0, 0}, World::sensor({0.1f, 0.1f, 0.1f}), World::body(BodyType3D::Dynamic, {600, 0, 0}));
    w.rigid(shot).continuous = true;
    const auto events = w.run(1);
    REQUIRE(events.size() == 2);
    CHECK(events[0].b == close);
    CHECK(events[1].b == far);
    // A teleport is not a way.
    w.rigid(shot).velocity = {};
    w.at(shot).position = {-5, 0, 0};
    CHECK(count(w.run(1), kEnd) == 2);
    w.at(shot).position = {15, 0, 0};
    CHECK(w.run(1).empty());
}

TEST_CASE("contacts: order and layers of many") {
    World w;
    w.floor();
    for (int i = 0; i < 100; ++i)
        w.add({static_cast<float>(i % 10) * 2, 0.6f, static_cast<float>(i / 10) * 2}, World::box({1, 1, 1}),
              World::body());
    const auto events = w.run(30);
    REQUIRE(events.size() == 100);
    for (std::size_t i = 1; i < events.size(); ++i)
        CHECK(events[i - 1].b.index < events[i].b.index);
    World many;
    for (int i = 0; i < 70; ++i) {
        Collider3D c = World::box({1, 1, 1});
        c.layer = "layer" + std::to_string(i);
        many.add({static_cast<float>(i) * 3, 0, 0}, c);
    }
    many.run(1);
    CHECK(many.physics->raycast({207, 9, 0}, {207, -9, 0}));
}

// --- Queries ---------------------------------------------------------------------

TEST_CASE("queries: rays") {
    World w{Vec3{}};
    const Entity a = w.add({5, 0, 0}, World::box({2, 2, 2}));
    const Entity b = w.add({10, 0, 0}, World::shape(ColliderShape3D::Sphere, {2, 0, 0}));
    CHECK_FALSE(w.physics->raycast({}, {20, 0, 0}));  // bodies appear with the next step
    w.run(1);
    auto hit = w.physics->raycast({}, {20, 0, 0});
    REQUIRE(hit);
    CHECK(hit->entity == a);
    CHECK(hit->distance == doctest::Approx(4.0f));
    CHECK(near(hit->point, {4, 0, 0}));
    CHECK(near(hit->normal, {-1, 0, 0}));
    QueryFilter3D filter;
    filter.ignore = a;
    hit = w.physics->raycast({}, {20, 0, 0}, filter);
    REQUIRE(hit);
    CHECK(hit->entity == b);
    CHECK(hit->distance == doctest::Approx(9.0f));
    CHECK(w.physics->raycast({5, 0, 0}, {20, 0, 0})->entity == b);  // starts inside a
    CHECK_FALSE(w.physics->raycast({}, {3.9f, 0, 0}));
    CHECK_FALSE(w.physics->raycast({}, {}));
    const Entity area = w.add({2, 0, 0}, World::sensor({1, 1, 1}));
    w.run(1);
    CHECK(w.physics->raycast({}, {20, 0, 0})->entity == a);
    filter = {};
    filter.sensors = true;
    CHECK(w.physics->raycast({}, {20, 0, 0}, filter)->entity == area);
    w.registry.queue_destroy(a);  // not destroyed yet, but no longer found
    CHECK(w.physics->raycast({}, {20, 0, 0})->entity == b);
}

TEST_CASE("queries: spheres and boxes") {
    World w{Vec3{}};
    const Entity a = w.add({5, 0, 0}, World::box({2, 2, 2}));
    const Entity b = w.add({5, 2.5f, 0}, World::box({2, 2, 2}), {0, 0, 45});
    w.run(1);
    const auto hit = w.physics->sphere_cast({0, 0, 0}, {20, 0, 0}, 0.5f);
    REQUIRE(hit);
    CHECK(hit->entity == a);
    CHECK(hit->distance == doctest::Approx(3.5f).epsilon(0.001));
    CHECK(near(hit->point, {4, 0, 0}));
    CHECK(near(hit->normal, {-1, 0, 0}));
    CHECK_FALSE(w.physics->raycast({0, -1.2f, 0}, {20, -1.2f, 0}));
    CHECK(w.physics->sphere_cast({0, -1.2f, 0}, {20, -1.2f, 0}, 0.5f));
    CHECK(w.physics->sphere_cast({5, 0, 0}, {20, 0, 0}, 0.5f)->distance == 0.0f);
    CHECK(w.physics->overlap_sphere({5, 1.1f, 0}, 0.3f) == std::vector<Entity>{a, b});
    CHECK(w.physics->overlap_sphere({7, 0, 0}, 1.0f).empty());  // only touches
    CHECK(w.physics->overlap_box({7, 0, 0}, {2, 2, 2}, {}).empty());
    CHECK(w.physics->overlap_box({7, 0, 0}, {2, 2, 2}, {0, 45, 0}) == std::vector<Entity>{a});
    CHECK(w.physics->overlap_box({7, 0, 0}, {2, 9, 2}, {0, 45, 0}) == std::vector<Entity>{a, b});
}

TEST_CASE("queries: huge and bad values") {
    World w{Vec3{}};
    const Entity a = w.add({5, 0, 0}, World::box({2, 2, 2}));
    w.run(1);
    constexpr float kInfinity = std::numeric_limits<float>::infinity(), kNan = std::numeric_limits<float>::quiet_NaN();
    for (const float bad : {kInfinity, -kInfinity, kNan}) {
        CHECK_FALSE(w.physics->raycast({bad, 0, 0}, {1, 1, 1}));
        CHECK_FALSE(w.physics->sphere_cast({}, {1, bad, 1}, 1));
        CHECK_FALSE(w.physics->sphere_cast({}, {1, 1, 1}, bad));
        CHECK(w.physics->overlap_box({}, {1, bad, 1}, {}).empty());
        CHECK(w.physics->overlap_box({}, {1, 1, 1}, {0, 0, bad}).empty());
        CHECK(w.physics->overlap_sphere({0, 0, bad}, 1).empty());
    }
    for (const float far : {1e6f, 1e20f, 3e38f}) {
        CAPTURE(far);
        CHECK(w.physics->raycast({-far, 0, 0}, {far, 0, 0})->entity == a);
        CHECK(w.physics->raycast({0, 0, 0}, {far, 0, 0})->entity == a);
        CHECK_FALSE(w.physics->raycast({0, far, 0}, {far, far, 0}));
        CHECK_FALSE(w.physics->raycast({}, {-far, -far, -far}));
        CHECK(w.physics->sphere_cast({-far, 0, 0}, {far, 0, 0}, 1)->entity == a);
        CHECK(w.physics->sphere_cast({}, {far, 0, 0}, far));
        CHECK(w.physics->overlap_box({}, {far, far, far}, {10, 20, 30}) == std::vector<Entity>{a});
        CHECK(w.physics->overlap_sphere({}, far) == std::vector<Entity>{a});
        CHECK(w.physics->overlap_sphere({far * 2, 0, 0}, 1).empty());
    }
    CHECK(w.physics->overlap_box({5, 0, 0}, {}, {}) == std::vector<Entity>{a});
}

TEST_CASE("debug lines") {
    World w;
    w.models["hill"] = ground(4, 10, [](float x, float) { return x * 0.1f; });
    w.open_models();
    int lines = 0;
    Vec3 low{1e9f, 1e9f, 1e9f};
    const auto count_lines = [&](Vec3 a, Vec3 b, Color) {
        ++lines;
        REQUIRE((std::isfinite(length(a)) && std::isfinite(length(b))));
        low = {std::min({low.x, a.x, b.x}), std::min({low.y, a.y, b.y}), std::min({low.z, a.z, b.z})};
    };
    w.physics->debug_lines(count_lines);
    CHECK(lines == 0);
    const Entity e = w.add({10, 0, 0}, World::box({1, 1, 1}));
    w.run(1);
    w.physics->debug_lines(count_lines);
    CHECK(lines == 12);
    CHECK(near(low, {9.5f, -0.5f, -0.5f}, 1e-4f));
    w.registry.destroy(e);
    Collider3D c = World::shape(ColliderShape3D::Mesh);
    c.model = AssetId("models/hill");
    const Entity hill = w.add({0, 0, 0}, c);
    w.at(hill).scale = {2, 1, 1};
    w.run(1);
    lines = 0;
    low = {1e9f, 1e9f, 1e9f};
    w.physics->debug_lines(count_lines);
    CHECK(lines == 4 * 4 * 2 * 3);
    CHECK(near(low, {-10, -0.5f, -5}, 0.01f));
    for (const auto kind : {ColliderShape3D::Sphere, ColliderShape3D::Capsule, ColliderShape3D::Cylinder})
        w.add({0, 50, 0}, World::shape(kind, {1, 2, 1}), World::body());
    w.add({0, 20, 0}, World::sensor({1, 1, 1}));
    w.character({0, 30, 0});
    w.run(1);
    lines = 0;
    w.physics->debug_lines(count_lines);
    CHECK(lines > 300);
}

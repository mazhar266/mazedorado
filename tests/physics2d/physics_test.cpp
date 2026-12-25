#include <doctest/doctest.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/physics2d/components.hpp"
#include "maze/physics2d/physics_world.hpp"
#include "maze/platform/window.hpp"
#include "maze/render2d/components.hpp"
#include "maze/render2d/renderer.hpp"
#include "maze/render2d/tilemap.hpp"
#include "recorder.hpp"

using namespace maze;

namespace {

constexpr float kStep = 1.0f / 60.0f;

// A world whose tilemaps are made from text: '#' is a solid tile of 32 units.
struct World {
    JobSystem jobs{1};
    EventBus events;
    AssetManager assets{jobs, events};
    Registry registry;
    std::unique_ptr<PhysicsWorld> physics;
    std::filesystem::path root;

    explicit World(Vec2 gravity = {}, float units_per_meter = 32.0f) {
        assets.register_type<TilemapData>("tilemap", [](const AssetSource& source) -> Result<AssetFinish<TilemapData>> {
            auto map = std::make_shared<TilemapData>();
            TileLayer layer;
            layer.collision = true;
            for (const std::byte b : source.data) {
                if (static_cast<char>(b) == '\n') {
                    ++map->height;
                    continue;
                }
                layer.tiles.push_back({static_cast<char>(b) == '#' ? 1u : 0u});
            }
            map->width = static_cast<int>(layer.tiles.size()) / map->height;
            map->tile_size = {32.0f, 32.0f};
            map->layers.push_back(layer);
            return AssetFinish<TilemapData>([map]() -> Result<std::shared_ptr<const TilemapData>> {
                return std::shared_ptr<const TilemapData>(map);
            });
        });
        physics = std::make_unique<PhysicsWorld>(registry, assets, PhysicsConfig{gravity, units_per_meter, 4});
    }
    void open_map(const std::string& text) {
        static int count = 0;
        root = std::filesystem::absolute("physics_map_" + std::to_string(count++));
        std::filesystem::remove_all(root);
        REQUIRE(write_text(root / "level.txt", text).ok());
        REQUIRE(write_text(root / "assets.json",
                           R"({"version":1,"assets":[{"id":"level","type":"tilemap","path":"level.txt"}]})")
                    .ok());
        REQUIRE(assets.open_manifest(root, "assets.json").ok());
        map = assets.load_now<TilemapData>(AssetId("level"));
        REQUIRE(map);
    }
    AssetHandle<TilemapData> map;

    Entity add(Vec2 position, const Collider& collider, const RigidBody* body = nullptr) {
        const Entity e = registry.create();
        Transform t;
        t.position = {position.x, position.y, 0.0f};
        registry.add<Transform>(e, t);
        registry.add<Collider>(e, collider);
        if (body) registry.add<RigidBody>(e, *body);
        return e;
    }
    Entity add_map(Vec2 position = {}) {
        const Entity e = registry.create();
        Transform t;
        t.position = {position.x, position.y, 0.0f};
        registry.add<Transform>(e, t);
        registry.add<Tilemap>(e).map = AssetId("level");
        return e;
    }
    void steps(int n) {
        for (int i = 0; i < n; ++i)
            physics->step(kStep);
    }
    // Steps, and counts the events between two entities. The first Begin event is kept in `first`.
    struct Count {
        int begins = 0;
        int ends = 0;
        int first_step = -1;
        ContactEvent first;
    };
    Count watch(int n, Entity a, Entity b) {
        Count count;
        for (int i = 0; i < n; ++i) {
            physics->step(kStep);
            for (const ContactEvent& e : physics->contacts()) {
                if (!((e.a == a && e.b == b) || (e.a == b && e.b == a))) continue;
                if (e.kind == ContactEvent::Kind::End) {
                    ++count.ends;
                } else if (count.begins++ == 0) {
                    count.first = e;
                    count.first_step = i;
                }
            }
        }
        return count;
    }
    Vec2 at(Entity e) { return registry.get<Transform>(e).position.xy(); }
    Vec2 velocity(Entity e) { return registry.get<RigidBody>(e).velocity; }
};

Collider box(float w, float h) {
    Collider c;
    c.size = {w, h};
    return c;
}
Collider sensor(float w, float h) {
    Collider c = box(w, h);
    c.sensor = true;
    return c;
}
RigidBody dynamic(Vec2 velocity = {}) {
    RigidBody b;
    b.velocity = velocity;
    return b;
}
RigidBody kinematic(Vec2 velocity = {}) {
    RigidBody b = dynamic(velocity);
    b.type = BodyType::Kinematic;
    return b;
}
// Equal within `margin`.
struct Near {
    float value, margin;
    friend bool operator==(float a, const Near& n) { return std::abs(a - n.value) <= n.margin; }
    friend doctest::String toString(const Near& n) { return doctest::toString(n.value); }
};
Near near(float value, float margin) { return {value, margin}; }

}  // namespace

TEST_CASE("physics: velocity, gravity and units") {
    World w({0.0f, 320.0f});
    RigidBody body = dynamic({60.0f, 0.0f});
    const Entity falling = w.add({0.0f, 0.0f}, box(32, 32), &body);
    body.gravity_scale = 0.0f;
    body.angular_velocity = 90.0f;
    const Entity turning = w.add({-900.0f, 1000.0f}, box(32, 32), &body);
    w.registry.get<Transform>(turning).position.z = 5.0f;
    w.steps(60);
    CHECK(w.at(falling).x == near(60.0f, 0.1f));
    CHECK(w.at(falling).y == near(160.0f, 3.0f));               // half of g t^2
    CHECK(w.velocity(falling).y == near(320.0f, 0.5f));
    CHECK(w.at(turning).y == near(1000.0f, 0.01f));
    CHECK(w.registry.get<Transform>(turning).rotation.z == near(90.0f, 0.1f));
    CHECK(w.registry.get<Transform>(turning).position.z == 5.0f);
    CHECK(w.physics->mass(falling) == near(1.0f, 0.001f));      // one square meter
    CHECK(w.physics->gravity() == Vec2{0.0f, 320.0f});
    // The angle goes on past 180 degrees.
    w.steps(180);
    CHECK(w.registry.get<Transform>(turning).rotation.z == near(360.0f, 0.5f));
}

TEST_CASE("physics: a body comes to rest on a static collider") {
    World w({0.0f, 600.0f});
    const Entity floor = w.add({0.0f, 100.0f}, box(400, 20));
    const RigidBody body = dynamic();
    const Entity e = w.add({0.0f, 0.0f}, box(20, 20), &body);
    const auto count = w.watch(180, e, floor);
    CHECK(w.at(e).y == near(80.0f, 0.5f));
    CHECK(count.begins == 1);
    CHECK(count.ends == 0);
    CHECK_FALSE(count.first.sensor);
    const float sign = count.first.a == e ? 1.0f : -1.0f;
    CHECK(count.first.normal.y * sign == near(1.0f, 0.01f));
    CHECK(count.first.point.y == near(90.0f, 5.0f));
    CHECK(w.at(floor) == Vec2{0.0f, 100.0f});

    // Removing the floor wakes the body and reports the end, once.
    w.registry.destroy(floor);
    const auto after = w.watch(30, e, floor);
    CHECK(after.ends == 1);
    CHECK(after.begins == 0);
    CHECK(w.at(e).y > 85.0f);
}

TEST_CASE("physics: changes by the game are taken over") {
    World w;
    const RigidBody body = dynamic({100.0f, 0.0f});
    const Entity e = w.add({0.0f, 0.0f}, box(10, 10), &body);
    w.steps(10);
    w.registry.get<Transform>(e).position = {500.0f, 50.0f, 0.0f};
    w.registry.get<Transform>(e).rotation.z = 270.0f;
    w.registry.get<RigidBody>(e).velocity = {0.0f, 60.0f};
    w.steps(60);
    CHECK(w.at(e).x == near(500.0f, 0.01f));
    CHECK(w.at(e).y == near(110.0f, 0.1f));
    CHECK(w.registry.get<Transform>(e).rotation.z == near(270.0f, 0.01f));

    // A sleeping body moves again.
    w.registry.get<RigidBody>(e).velocity = {};
    w.steps(120);
    w.registry.get<RigidBody>(e).velocity = {60.0f, 0.0f};
    w.steps(60);
    CHECK(w.at(e).x == near(560.0f, 0.1f));

    w.registry.get<RigidBody>(e).type = BodyType::Static;
    w.steps(10);
    CHECK(w.at(e).x == near(560.0f, 0.1f));
    CHECK(w.physics->mass(e) == 0.0f);
    w.registry.get<RigidBody>(e).type = BodyType::Dynamic;
    w.registry.get<RigidBody>(e).velocity = {0.0f, -60.0f};
    w.steps(60);
    CHECK(w.at(e).y == near(50.0f, 0.1f));

    // Without a RigidBody it is static; without a Collider it is no body.
    w.registry.remove<RigidBody>(e);
    w.steps(5);
    CHECK(w.physics->overlap_circle(w.at(e), 1.0f).size() == 1);
    w.registry.remove<Collider>(e);
    w.steps(1);
    CHECK(w.physics->overlap_circle(w.at(e), 1.0f).empty());
}

TEST_CASE("physics: slow bodies do not stop by themselves") {
    World w;
    const RigidBody slow = dynamic({1.0f, 0.0f}), slow_kinematic = kinematic({1.0f, 0.0f});
    const Entity a = w.add({0.0f, 0.0f}, box(10, 10), &slow), b = w.add({0.0f, 100.0f}, box(10, 10), &slow_kinematic);
    w.steps(300);
    CHECK(w.at(a).x == near(5.0f, 0.05f));
    CHECK(w.at(b).x == near(5.0f, 0.05f));
}

TEST_CASE("physics: shape, offset and scale") {
    World w;
    Collider c = box(20, 10);
    c.offset = {30.0f, 0.0f};
    const Entity e = w.add({0.0f, 0.0f}, c);
    w.registry.get<Transform>(e).scale = {2.0f, 1.0f, 1.0f};
    const auto hit = [&](float x, float y) { return !w.physics->overlap_box({x, y}, {1.0f, 1.0f}).empty(); };
    w.steps(1);
    CHECK_FALSE(hit(0.0f, 0.0f));
    CHECK(hit(42.0f, 0.0f));                 // 40..80
    CHECK(hit(78.0f, 0.0f));
    CHECK_FALSE(hit(82.0f, 0.0f));
    w.registry.get<Transform>(e).scale.x = 1.0f;
    w.registry.get<Transform>(e).rotation.z = 90.0f;
    w.steps(1);
    CHECK_FALSE(hit(30.0f, 0.0f));
    CHECK(hit(0.0f, 30.0f));
    CHECK(hit(4.0f, 21.5f));

    Collider& now = w.registry.get<Collider>(e);
    now.offset = {};
    now.shape = ColliderShape::Circle;
    now.size = {20.0f, 0.0f};
    w.steps(1);
    CHECK(hit(9.0f, 0.0f));
    CHECK_FALSE(hit(9.0f, 9.0f));
    now.shape = ColliderShape::Capsule;
    now.size = {20.0f, 60.0f};
    w.registry.get<Transform>(e).rotation.z = 0.0f;
    w.steps(1);
    CHECK(hit(9.0f, 19.0f));
    CHECK(hit(0.0f, 29.0f));
    CHECK_FALSE(hit(0.0f, 31.0f));
    CHECK_FALSE(hit(9.0f, 29.0f));
    now.size = {20.0f, 20.0f};               // as high as wide: a circle
    w.steps(1);
    CHECK(hit(0.0f, 9.0f));
    now.size = {0.0f, 20.0f};                // nothing
    w.steps(2);
    CHECK_FALSE(hit(0.0f, 0.0f));
}

TEST_CASE("physics: impulse, force and mass") {
    World w;
    const RigidBody body = dynamic();
    Collider heavy = box(64, 32);
    heavy.density = 2.0f;
    const Entity e = w.add({0.0f, 0.0f}, heavy, &body);
    CHECK(w.physics->mass(e) == 0.0f);                      // no body yet
    w.physics->apply_impulse(e, {400.0f, 0.0f});            // also works before the first step
    CHECK(w.velocity(e).x == near(100.0f, 0.001f));
    w.steps(1);
    CHECK(w.physics->mass(e) == near(4.0f, 0.001f));
    CHECK(w.velocity(e).x == near(100.0f, 0.001f));
    for (int i = 0; i < 60; ++i) {
        w.physics->apply_force(e, {0.0f, 400.0f});
        w.steps(1);
    }
    CHECK(w.velocity(e).y == near(100.0f, 0.1f));
    w.steps(10);
    CHECK(w.velocity(e).y == near(100.0f, 0.1f));           // only for one step

    const Entity wall = w.add({500.0f, 500.0f}, box(10, 10));
    w.steps(1);
    CHECK(w.physics->mass(wall) == 0.0f);
    w.physics->apply_impulse(wall, {100.0f, 0.0f});
    w.physics->apply_force(wall, {100.0f, 0.0f});
    w.physics->apply_impulse(kNullEntity, {1.0f, 0.0f});
    w.physics->apply_force(kNullEntity, {1.0f, 0.0f});
    w.steps(1);
    CHECK(w.at(wall) == Vec2{500.0f, 500.0f});

    // The mass for apply_impulse is the same as Box2D's for every shape.
    for (const ColliderShape shape : {ColliderShape::Box, ColliderShape::Circle, ColliderShape::Capsule}) {
        Collider c = box(20, 50);
        c.shape = shape;
        const Entity x = w.add({0.0f, 5000.0f}, c, &body);
        w.registry.get<Transform>(x).scale = {1.5f, 2.0f, 1.0f};
        w.physics->apply_impulse(x, {10.0f, 0.0f});
        w.physics->step(kStep);
        CHECK(10.0f / w.velocity(x).x == doctest::Approx(w.physics->mass(x)).epsilon(0.001));
        w.registry.destroy(x);
    }
}

TEST_CASE("physics: layers") {
    World w;
    Collider bullet = box(4, 4);
    bullet.layer = "bullet";
    bullet.collides_with = {"enemy"};
    Collider enemy = box(20, 20), wall = box(20, 20), shy = box(20, 20);
    enemy.layer = "enemy";
    wall.layer = "wall";
    shy.layer = "enemy";
    shy.collides_with = {"wall"};                             // does not accept bullets
    const RigidBody body = dynamic({100.0f, 0.0f});
    const Entity b = w.add({0.0f, 0.0f}, bullet, &body);
    const Entity first = w.add({30.0f, 0.0f}, wall), second = w.add({60.0f, 0.0f}, shy),
                 third = w.add({100.0f, 0.0f}, enemy);
    int hits = 0;
    for (int i = 0; i < 120; ++i) {
        w.steps(1);
        for (const ContactEvent& e : w.physics->contacts()) {
            CHECK(e.a != first);
            CHECK(e.b != first);
            CHECK(e.a != second);
            CHECK(e.b != second);
            if (e.kind == ContactEvent::Kind::Begin) ++hits;
        }
    }
    CHECK(hits == 1);
    CHECK(w.at(b).x < 90.0f);
    QueryFilter only_enemies;
    only_enemies.layers = {"enemy"};
    CHECK(w.physics->overlap_box({60.0f, 0.0f}, {200.0f, 50.0f}, only_enemies) == std::vector<Entity>{second, third});
    only_enemies.layers = {"no such layer"};
    CHECK(w.physics->overlap_box({60.0f, 0.0f}, {200.0f, 50.0f}, only_enemies).empty());
    // A changed layer counts at once.
    w.registry.get<Collider>(third).layer = "wall";
    w.steps(120);
    CHECK(w.physics->contacts().empty());
}

TEST_CASE("physics: sensors detect every kind of collider, but not other sensors") {
    World w;
    w.open_map("..#\n..#\n");
    const Entity map = w.add_map({200.0f, 200.0f});            // solid part: 264..296, 200..264
    const RigidBody moving = kinematic(), falling = dynamic();
    const Entity wall = w.add({0.0f, 0.0f}, box(20, 20));
    const Entity platform = w.add({40.0f, 0.0f}, box(20, 20), &moving);
    const Entity crate = w.add({80.0f, 0.0f}, box(20, 20), &falling);
    const Entity other = w.add({120.0f, 0.0f}, sensor(20, 20));
    for (const bool with_body : {false, true}) {
        for (const bool dynamic_sensor : {false, true}) {
            if (!with_body && dynamic_sensor) continue;
            const RigidBody body = dynamic_sensor ? falling : moving;
            const Entity probe = w.add({500.0f, 0.0f}, sensor(4, 4), with_body ? &body : nullptr);
            CHECK(w.watch(1, probe, wall).begins == 0);
            for (const Entity target : {wall, platform, crate, map}) {
                const Vec2 p = target == map ? Vec2{280.0f, 232.0f} : w.at(target);     // deep inside the tiles
                w.registry.get<Transform>(probe).position = {p.x, p.y, 0.0f};
                const auto in = w.watch(5, probe, target);
                CHECK(in.begins == 1);
                CHECK(in.ends == 0);
                CHECK(in.first.sensor);
                CHECK(in.first.a == probe);
                w.registry.get<Transform>(probe).position = {500.0f, 0.0f, 0.0f};
                const auto out = w.watch(5, probe, target);
                CHECK(out.begins == 0);
                CHECK(out.ends == 1);
                CHECK(w.at(target) == (target == map ? Vec2{200.0f, 200.0f} : w.at(target)));
            }
            w.registry.get<Transform>(probe).position = {120.0f, 0.0f, 0.0f};
            CHECK(w.watch(5, probe, other).begins == 0);
            // Growing keeps the contact, removal ends it.
            w.registry.get<Transform>(probe).position = {0.0f, 0.0f, 0.0f};
            CHECK(w.watch(2, probe, wall).begins == 1);
            w.registry.get<Collider>(probe).size = {8.0f, 8.0f};
            const auto grown = w.watch(2, probe, wall);
            CHECK(grown.begins + grown.ends == 0);
            w.registry.destroy(probe);
            CHECK(w.watch(2, probe, wall).ends == 1);
        }
    }
    CHECK(w.at(crate).x == near(80.0f, 0.001f));                 // sensors push nothing
}

TEST_CASE("physics: a fast bullet sensor does not jump over thin things") {
    World w;
    const Entity near_wall = w.add({103.0f, 0.0f}, box(4, 40));
    const Entity far_wall = w.add({113.0f, 0.0f}, box(4, 40));
    RigidBody fast = dynamic({6000.0f, 0.0f});                    // 100 units per step
    fast.bullet = true;
    const Entity bullet = w.add({50.0f, 0.0f}, sensor(4, 4), &fast);
    std::vector<Entity> order;
    for (int i = 0; i < 5; ++i) {
        w.steps(1);
        for (const ContactEvent& e : w.physics->contacts()) {
            if (e.kind == ContactEvent::Kind::Begin) order.push_back(e.b);
        }
    }
    CHECK(order == std::vector<Entity>{near_wall, far_wall});     // in the order it reached them
    // And the other way round.
    w.registry.get<Transform>(bullet).position = {180.0f, 0.0f, 0.0f};
    w.registry.get<RigidBody>(bullet).velocity = {-6000.0f, 0.0f};
    order.clear();
    w.steps(1);
    for (const ContactEvent& e : w.physics->contacts())
        order.push_back(e.b);
    CHECK(order == std::vector<Entity>{far_wall, near_wall});
    // A teleport is no movement.
    w.registry.get<RigidBody>(bullet).velocity = {};
    w.registry.get<Transform>(bullet).position = {50.0f, 0.0f, 0.0f};
    w.steps(3);
    w.registry.get<Transform>(bullet).position = {180.0f, 0.0f, 0.0f};
    w.steps(1);
    CHECK(w.physics->contacts().empty());
}

TEST_CASE("physics: fast solid bodies do not pass walls") {
    World w;
    w.open_map("#\n#\n#\n");
    w.add_map({300.0f, -48.0f});
    RigidBody fast = dynamic({9000.0f, 0.0f});
    fast.bullet = true;
    const Entity e = w.add({0.0f, 0.0f}, box(8, 8), &fast);
    w.steps(30);
    CHECK(w.at(e).x < 300.0f);
}

TEST_CASE("physics: bodies slide over the seams of a tilemap") {
    for (const ColliderShape shape : {ColliderShape::Box, ColliderShape::Circle, ColliderShape::Capsule}) {
        World w({0.0f, 900.0f});
        w.open_map(std::string(60, '.') + "\n" + std::string(60, '#') + "\n" + std::string(60, '#') + "\n");
        const Entity map = w.add_map();
        RigidBody body = dynamic();
        body.fixed_rotation = true;
        Collider c = box(20, 28);
        c.shape = shape;
        c.friction = 0.0f;
        const Entity e = w.add({40.0f, 10.0f}, c, &body);
        w.steps(60);
        const float height = w.at(e).y;
        w.registry.get<RigidBody>(e).velocity.x = 200.0f;
        World::Count count;
        for (int i = 0; i < 480; ++i) {
            const auto one = w.watch(1, e, map);
            count.begins += one.begins;
            count.ends += one.ends;
            REQUIRE(w.velocity(e).x == near(200.0f, 0.1f));
            REQUIRE(w.at(e).y == near(height, 0.1f));
            REQUIRE(std::abs(w.velocity(e).y) < 1.0f);
        }
        CHECK(count.begins + count.ends == 0);                     // one contact all the way
        CHECK(w.at(e).x > 1500.0f);
    }
}

TEST_CASE("physics: walls and corners of a tilemap") {
    World w({0.0f, 900.0f});
    w.open_map("#....#\n"
               "#....#\n"
               "#.##.#\n"
               "######\n");
    const Entity map = w.add_map();
    const RigidBody body = dynamic({-300.0f, 0.0f});
    const Entity left = w.add({60.0f, 40.0f}, box(20, 20), &body);
    const RigidBody still = dynamic();
    const Entity top = w.add({96.0f, 20.0f}, box(20, 20), &still);
    w.steps(120);
    CHECK(w.at(left).x >= 41.5f);
    CHECK(w.at(left).y == near(86.0f, 0.5f));
    CHECK(w.at(top).y == near(54.0f, 0.5f));

    // Solid tiles are found also deep inside, by the entity of the map.
    CHECK(w.physics->overlap_box({96.0f, 112.0f}, {2.0f, 2.0f}) == std::vector<Entity>{map});
    CHECK(w.physics->overlap_box({48.0f, 80.0f}, {31.0f, 31.0f}) == std::vector<Entity>{left});
    CHECK(w.physics->overlap_box({144.0f, 48.0f}, {32.0f, 96.0f}).empty());  // fills the gap exactly, touches nothing
    CHECK(w.physics->overlap_circle({144.0f, 80.0f}, 15.0f).empty());
    CHECK(w.physics->overlap_circle({144.0f, 80.0f}, 17.0f) == std::vector<Entity>{map});
    const auto hit = w.physics->raycast({150.0f, 0.0f}, {150.0f, 500.0f});
    REQUIRE(hit);
    CHECK(hit->entity == map);
    CHECK(hit->point.y == near(96.0f, 0.01f));
    CHECK(hit->normal == Vec2{0.0f, -1.0f});

    // Moving, switching off and removing the map.
    w.registry.get<Transform>(map).position = {1000.0f, 0.0f, 0.0f};
    w.steps(30);
    CHECK(w.at(top).y > 60.0f);
    CHECK(w.physics->overlap_box({1096.0f, 112.0f}, {2.0f, 2.0f}).size() == 1);
    w.registry.get<Tilemap>(map).collision = false;
    w.steps(1);
    CHECK(w.physics->overlap_box({1096.0f, 112.0f}, {2.0f, 2.0f}).empty());
    w.registry.get<Tilemap>(map).collision = true;
    w.registry.get<Transform>(map).scale = {2.0f, 2.0f, 1.0f};
    w.steps(1);
    CHECK(w.physics->overlap_box({1010.0f + 5.0f * 64.0f, 20.0f}, {2.0f, 2.0f}).size() == 1);
    w.registry.destroy(map);
    w.steps(1);
    CHECK(w.physics->overlap_box({1010.0f, 20.0f}, {2.0f, 2.0f}).empty());
}

TEST_CASE("physics: a changed tilemap file rebuilds the colliders") {
    World w;
    w.open_map("#.\n");
    w.add_map();
    w.steps(1);
    CHECK(w.physics->overlap_circle({16.0f, 16.0f}, 2.0f).size() == 1);
    CHECK(w.physics->overlap_circle({48.0f, 16.0f}, 2.0f).empty());
    REQUIRE(write_text(w.root / "level.txt", ".#\n").ok());
    w.assets.reload(AssetId("level"));
    w.assets.wait_all();
    w.steps(1);
    CHECK(w.physics->overlap_circle({16.0f, 16.0f}, 2.0f).empty());
    CHECK(w.physics->overlap_circle({48.0f, 16.0f}, 2.0f).size() == 1);
}

TEST_CASE("physics: queries") {
    World w;
    const Entity a = w.add({50.0f, 0.0f}, box(20, 20)), b = w.add({100.0f, 0.0f}, box(20, 20));
    const Entity area = w.add({75.0f, 0.0f}, sensor(10, 10));
    CHECK_FALSE(w.physics->raycast({0.0f, 0.0f}, {200.0f, 0.0f}));  // bodies appear with the next step
    w.steps(1);
    auto hit = w.physics->raycast({0.0f, 5.0f}, {200.0f, 5.0f});
    REQUIRE(hit);
    CHECK(hit->entity == a);
    CHECK(hit->point.x == near(40.0f, 0.01f));
    CHECK(hit->normal == Vec2{-1.0f, 0.0f});
    CHECK(hit->distance == near(40.0f, 0.01f));
    QueryFilter filter;
    filter.ignore = a;
    hit = w.physics->raycast({0.0f, 0.0f}, {200.0f, 0.0f}, filter);
    REQUIRE(hit);
    CHECK(hit->entity == b);
    filter.sensors = true;
    CHECK(w.physics->raycast({0.0f, 0.0f}, {200.0f, 0.0f}, filter)->entity == area);
    CHECK_FALSE(w.physics->raycast({0.0f, 0.0f}, {39.0f, 0.0f}));
    CHECK_FALSE(w.physics->raycast({0.0f, 0.0f}, {0.0f, 0.0f}));
    CHECK(w.physics->overlap_box({75.0f, 0.0f}, {100.0f, 10.0f}) == std::vector<Entity>{a, b});
    CHECK(w.physics->overlap_box({75.0f, 0.0f}, {100.0f, 10.0f}, filter) == std::vector<Entity>{b, area});
    CHECK(w.physics->overlap_circle({75.0f, 0.0f}, 14.0f).empty());
    CHECK(w.physics->overlap_circle({75.0f, 0.0f}, 16.0f) == std::vector<Entity>{a, b});
    w.registry.queue_destroy(a);
    CHECK(w.physics->overlap_circle({75.0f, 0.0f}, 16.0f) == std::vector<Entity>{b});
    const float bad = std::numeric_limits<float>::quiet_NaN();
    CHECK(w.physics->overlap_box({bad, 0.0f}, {1.0f, 1.0f}).empty());
    CHECK(w.physics->overlap_circle({0.0f, 0.0f}, bad).empty());
    CHECK_FALSE(w.physics->raycast({bad, 0.0f}, {1.0f, 1.0f}));
}

TEST_CASE("physics: ground check from the Lua documentation") {
    World w({0.0f, 900.0f});
    w.open_map("..\n##\n");
    const Entity map = w.add_map();
    const RigidBody body = dynamic();
    const Entity player = w.add({32.0f, 0.0f}, box(20, 32), &body);
    QueryFilter filter;
    filter.ignore = player;
    const auto on_ground = [&] {
        return w.physics->overlap_box(w.at(player) + Vec2{0.0f, 17.0f}, {20.0f, 4.0f}, filter);
    };
    w.steps(1);
    CHECK(on_ground().empty());
    w.steps(60);
    CHECK(on_ground() == std::vector<Entity>{map});
}

TEST_CASE("physics: kinematic bodies push, and are not pushed") {
    World w;
    const RigidBody mover = kinematic({60.0f, 0.0f}), loose = dynamic();
    const Entity platform = w.add({0.0f, 0.0f}, box(20, 20), &mover);
    const Entity crate = w.add({30.0f, 0.0f}, box(20, 20), &loose);
    w.add({60.0f, 100.0f}, box(20, 20));
    w.steps(60);
    CHECK(w.at(platform).x == near(60.0f, 0.1f));
    CHECK(w.at(crate).x >= 79.0f);
}

TEST_CASE("physics: restitution and damping") {
    World w;
    Collider ball = box(20, 20);
    ball.shape = ColliderShape::Circle;
    ball.restitution = 1.0f;
    ball.friction = 0.0f;
    RigidBody body = dynamic({200.0f, 0.0f});
    const Entity e = w.add({0.0f, 0.0f}, ball, &body);
    w.add({100.0f, 0.0f}, box(20, 100));
    w.steps(60);
    CHECK(w.velocity(e).x == near(-200.0f, 2.0f));
    body.linear_damping = 2.0f;
    const Entity slow = w.add({0.0f, 500.0f}, box(10, 10), &body);
    w.steps(60);
    CHECK(w.velocity(slow).x == near(200.0f * std::exp(-2.0f), 2.0f));
}

TEST_CASE("physics: a new wall stops a body that it touches, and events survive destroyed entities") {
    World w;
    const RigidBody body = dynamic();
    const Entity e = w.add({0.0f, 0.0f}, box(20, 20), &body);
    w.steps(120);  // asleep
    const Entity wall = w.add({19.0f, 0.0f}, box(20, 20));
    CHECK(w.watch(5, e, wall).begins == 1);
    w.registry.destroy(e);
    const auto after = w.watch(3, e, wall);
    CHECK(after.ends == 1);
    CHECK_FALSE(w.registry.valid(e));
    w.registry.clear();
    w.steps(2);
    CHECK(w.physics->contacts().empty());
}

TEST_CASE("physics: values that are not numbers do no harm") {
    World w;
    const RigidBody body = dynamic({10.0f, 0.0f});
    const Entity e = w.add({5.0f, 5.0f}, box(20, 20), &body);
    w.steps(1);
    const float bad = std::numeric_limits<float>::quiet_NaN();
    w.registry.get<Transform>(e).position.x = bad;
    w.registry.get<RigidBody>(e).velocity = {bad, 0.0f};
    w.steps(2);
    CHECK(std::isfinite(w.at(e).x));
    CHECK(std::isfinite(w.velocity(e).x));
    w.registry.get<Transform>(e).scale.x = bad;
    w.steps(1);
    CHECK(w.registry.get<Transform>(e).scale.x == 1.0f);
    const Entity fresh = w.add({bad, 0.0f}, box(20, 20), &body);
    w.steps(1);
    CHECK(std::isfinite(w.at(fresh).x));
    w.physics->step(0.0f);
    w.physics->step(-1.0f);
}

TEST_CASE("physics: the same steps give the same result, bit for bit") {
    const auto run = [] {
        World w({0.0f, 900.0f});
        w.open_map("..........\n..........\n#........#\n#...##...#\n##########\n");
        w.add_map();
        std::vector<Entity> bodies;
        for (int i = 0; i < 60; ++i) {
            RigidBody body = dynamic({static_cast<float>(i % 7) * 20.0f - 60.0f, 0.0f});
            Collider c = box(8.0f + static_cast<float>(i % 5), 10.0f);
            c.shape = static_cast<ColliderShape>(i % 3);
            c.sensor = i % 10 == 9;
            bodies.push_back(
                w.add({50.0f + static_cast<float>(i % 12) * 18.0f, -static_cast<float>(i / 12) * 20.0f}, c, &body));
        }
        std::vector<float> values;
        for (int i = 0; i < 400; ++i) {
            if (i == 100) w.registry.destroy(bodies[7]);
            if (i == 150) w.physics->apply_impulse(bodies[3], {5.0f, -20.0f});
            w.steps(1);
            for (const ContactEvent& e : w.physics->contacts()) {
                values.push_back(static_cast<float>(e.a.index * 1000 + e.b.index));
                values.push_back(e.point.x);
            }
        }
        for (const Entity e : w.registry.view<RigidBody, Transform>().entities()) {
            values.push_back(w.at(e).x);
            values.push_back(w.at(e).y);
            values.push_back(w.registry.get<Transform>(e).rotation.z);
            CHECK((w.registry.get<Collider>(e).sensor || w.at(e).y < 130.0f));  // nobody fell through the floor
        }
        return values;
    };
    const std::vector<float> first = run(), second = run();
    REQUIRE(first.size() == second.size());
    CHECK(first.size() > 200);
    CHECK(std::memcmp(first.data(), second.data(), first.size() * sizeof(float)) == 0);
}

TEST_CASE("physics: other sizes of a meter") {
    World w({0.0f, 1000.0f}, 100.0f);
    const RigidBody body = dynamic();
    const Entity e = w.add({0.0f, 0.0f}, box(100, 100), &body);
    w.add({0.0f, 300.0f}, box(1000, 100));
    w.steps(1);
    CHECK(w.physics->mass(e) == near(1.0f, 0.001f));
    w.steps(120);
    CHECK(w.at(e).y == near(200.0f, 1.0f));
    w.physics->set_gravity({0.0f, -1000.0f});  // wakes it up
    w.steps(30);
    CHECK(w.at(e).y < 150.0f);
}

TEST_CASE("physics: debug drawing shows every shape") {
    World w;
    w.open_map("#.\n.#\n");
    w.add_map();
    w.add({10.0f, 10.0f}, box(20, 20));
    Collider c = box(20, 40);
    c.shape = ColliderShape::Circle;
    w.add({50.0f, 10.0f}, c);
    c.shape = ColliderShape::Capsule;
    w.add({90.0f, 10.0f}, c);
    w.steps(1);
    test::Recorder recorder;
    w.physics->debug_draw(recorder);
    CHECK(recorder.rects == 1);
    CHECK(recorder.circles == 1);
    CHECK(recorder.lines > 8 + 2);
}

TEST_CASE("physics: debug drawing lies on the edges of the colliders") {
    WindowConfig window_config;
    window_config.width = window_config.height = 128;
    window_config.hidden = true;
    auto window = Window::create(window_config);
    REQUIRE(window.ok());
    RendererConfig config;
    config.virtual_width = config.virtual_height = 128;
    auto renderer = create_renderer(*window.value(), config);
    REQUIRE(renderer.ok());
    World w;
    w.open_map("#..\n##.\n");
    w.add_map({8.0f, 8.0f});
    w.add({100.0f, 30.0f}, box(20, 20));
    Collider c = box(20, 30);
    c.shape = ColliderShape::Capsule;
    const Entity capsule = w.add({100.0f, 90.0f}, c);
    w.registry.get<Transform>(capsule).rotation.z = 45.0f;
    c.shape = ColliderShape::Circle;
    c.sensor = true;
    w.add({40.0f, 100.0f}, c);
    w.steps(1);
    Renderer2D& r = *renderer.value();
    r.begin_frame({0, 0, 0, 255});
    r.set_screen_space();
    w.physics->debug_draw(r);
    auto image = r.read_pixels();
    REQUIRE(image.ok());
    const auto lit = [&](int x, int y) {  // within a pixel
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const std::size_t at = static_cast<std::size_t>((y + dy) * 128 + x + dx) * 4;
                if (image.value().rgba[at] || image.value().rgba[at + 1] || image.value().rgba[at + 2]) return true;
            }
        }
        return false;
    };
    CHECK(lit(24, 8));  // top of the map
    CHECK(lit(40, 24));  // its step
    CHECK_FALSE(lit(24, 40));  // no line between two solid tiles
    CHECK(lit(90, 30));
    CHECK_FALSE(lit(100, 30));
    CHECK(lit(30, 100));
    CHECK_FALSE(lit(36, 100));  // left of the center; a line to the right shows the angle
    if (const char* folder = std::getenv("MAZE_TEST_PICTURES")) {
        CHECK(write_png(image.value(), std::string(folder) + "/physics.png").ok());
    }
}

TEST_CASE("physics: component names and defaults as documented") {
    ComponentRegistry components;
    register_physics_components(components);
    Registry registry;
    const Entity e = registry.create();
    for (const char* name : {"RigidBody", "Collider"}) {
        REQUIRE(components.find(name));
        REQUIRE(components.apply(registry, e, *components.find(name), Json::object()).ok());
    }
    CHECK(components.save(registry, e, *components.find("RigidBody")) ==
          Json::parse(R"({"type":"dynamic","velocity":[0,0],
        "angular_velocity":0,"linear_damping":0,"angular_damping":0,"gravity_scale":1,"fixed_rotation":false,"bullet":false})"));
    Json collider = components.save(registry, e, *components.find("Collider"));
    CHECK(collider.at("friction").get<float>() == 0.3f);
    collider.erase("friction");
    CHECK(collider == Json::parse(R"({"shape":"box","size":[32,32],"offset":[0,0],"density":1,
        "restitution":0,"sensor":false,"layer":"default","collides_with":[]})"));
}

TEST_CASE("physics: huge, infinite and invalid values are limited, with one warning for each body") {
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    const float most = std::numeric_limits<float>::max();
    for (const float bad : {1e7f, -1e7f, 1e30f, -1e30f, most, -most, inf, -inf, nan}) {
        CAPTURE(bad);
        for (const BodyType type : {BodyType::Dynamic, BodyType::Kinematic, BodyType::Static}) {
            for (const bool is_sensor : {false, true}) {
                for (int what = 0; what < 16; ++what) {
                    CAPTURE(what);
                    World w({0.0f, 300.0f});
                    RigidBody body = dynamic({10.0f, 0.0f});
                    body.type = type;
                    body.bullet = true;
                    Collider c = box(20, 20);
                    c.sensor = is_sensor;
                    const Entity other = w.add({25.0f, 0.0f}, box(20, 20), &body);
                    const auto spoil = [&](Entity e) {
                        Transform& t = w.registry.get<Transform>(e);
                        RigidBody& b = w.registry.get<RigidBody>(e);
                        Collider& k = w.registry.get<Collider>(e);
                        switch (what) {
                        case 0: t.position.x = bad; break;
                        case 1: t.position = {bad, bad, 0.0f}; break;
                        case 2: t.scale.x = bad; break;
                        case 3: t.scale = {bad, bad, 1.0f}; break;
                        case 4: t.rotation.z = bad; break;
                        case 5: b.velocity = {bad, bad}; break;
                        case 6: b.angular_velocity = bad; break;
                        case 7: b.linear_damping = b.angular_damping = bad; break;
                        case 8: b.gravity_scale = bad; break;
                        case 9: k.size = {bad, bad}; break;
                        case 10:
                            k.size.x = bad;
                            k.shape = ColliderShape::Capsule;
                            break;
                        case 11: k.offset = {bad, bad}; break;
                        case 12: k.density = bad; break;
                        case 13: k.friction = k.restitution = bad; break;
                        case 14: w.physics->apply_force(e, {bad, bad}); break;
                        case 15: w.physics->apply_impulse(e, {bad, bad}); break;
                        default: break;
                        }
                    };
                    const auto log_before = log::recent();
                    const std::uint64_t after = log_before.empty() ? 0 : log_before.back().sequence;
                    const Entity late = w.add({0.0f, 0.0f}, c, &body), early = w.add({0.0f, 60.0f}, c, &body);
                    spoil(early);  // before it has a body
                    w.steps(2);
                    for (int i = 0; i < 3; ++i) {
                        spoil(late);
                        w.steps(1);
                    }
                    w.steps(3);
                    for (const Entity e : {late, early, other}) {
                        CHECK(std::isfinite(w.at(e).x));
                        CHECK(std::isfinite(w.at(e).y));
                        CHECK(std::isfinite(w.velocity(e).x));
                        CHECK(std::isfinite(w.velocity(e).y));
                        CHECK(std::isfinite(w.registry.get<Transform>(e).rotation.z));
                    }
                    int warnings = 0;
                    for (const log::Message& m : log::recent(after)) {
                        warnings += m.text.find("entity " + std::to_string(late.index) + ":") != std::string::npos;
                    }
                    CHECK(warnings <= 1);
                    if (what == 0) CHECK(warnings == 1);
                }
            }
        }
    }
}

TEST_CASE("physics: queries with huge values") {
    World w;
    const Entity e = w.add({100.0f, 0.0f}, box(20, 20));
    w.steps(1);
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    const float most = std::numeric_limits<float>::max();
    for (const float far : {1e7f, 1e30f, most}) {
        CAPTURE(far);
        const auto right = w.physics->raycast({0.0f, 0.0f}, {far, 0.0f});
        REQUIRE(right);
        CHECK(right->entity == e);
        CHECK(right->point.x == near(90.0f, 1.0f));
        CHECK(right->distance == near(90.0f, 1.0f));
        CHECK(w.physics->raycast({-far, 0.0f}, {far, 0.0f}).has_value());
        CHECK_FALSE(w.physics->raycast({0.0f, far}, {far, far}));
        CHECK_FALSE(w.physics->raycast({0.0f, 0.0f}, {-far, -far}));
        CHECK(w.physics->overlap_box({0.0f, 0.0f}, {far, far}) == std::vector<Entity>{e});
        CHECK(w.physics->overlap_box({far, 0.0f}, {10.0f, 10.0f}).empty());
        CHECK(w.physics->overlap_circle({0.0f, 0.0f}, far) == std::vector<Entity>{e});
        CHECK(w.physics->overlap_circle({far, far}, 10.0f).empty());
    }
    for (const float bad : {nan, inf, -inf}) {
        CHECK_FALSE(w.physics->raycast({bad, 0.0f}, {1.0f, 1.0f}));
        CHECK_FALSE(w.physics->raycast({0.0f, 0.0f}, {1.0f, bad}));
        CHECK(w.physics->overlap_box({0.0f, bad}, {1.0f, 1.0f}).empty());
        CHECK(w.physics->overlap_box({0.0f, 0.0f}, {bad, 1.0f}).empty());
        CHECK(w.physics->overlap_circle({bad, 0.0f}, 1.0f).empty());
        w.physics->set_gravity({bad, 0.0f});
        CHECK(w.physics->gravity() == Vec2{});
    }
    w.physics->set_gravity({0.0f, most});
    const RigidBody body = dynamic();
    const Entity falling = w.add({0.0f, 0.0f}, box(20, 20), &body);
    w.steps(10);
    CHECK(std::isfinite(w.at(falling).y));
    w.physics->step(most);
    CHECK(std::isfinite(w.at(falling).y));
}

TEST_CASE("physics: a body that flies on for ever stops at the edge of the world") {
    World w;
    RigidBody body = kinematic({1e6f, 0.0f});
    const Entity e = w.add({0.0f, 0.0f}, box(20, 20), &body);
    for (int i = 0; i < 300; ++i) {
        w.registry.get<RigidBody>(e).velocity = {1e6f, 0.0f};
        w.physics->step(1.0f);  // Box2D allows 400 meters per second
    }
    CHECK(w.at(e).x == near(40'000.0f * 32.0f, 1.0f));
    w.registry.get<RigidBody>(e).velocity = {-320.0f, 0.0f};
    w.steps(60);
    CHECK(w.at(e).x < 40'000.0f * 32.0f - 200.0f);  // and can come back
}

TEST_CASE("physics: tilemaps at bad places and with bad scales") {
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    for (const float bad : {1e7f, 1e30f, inf, nan, 0.0f, 1e-30f, -1e30f}) {
        CAPTURE(bad);
        World w;
        w.open_map("##\n.#\n");
        const Entity moved = w.add_map(), scaled = w.add_map(), fresh = w.add_map({bad, bad});
        w.steps(1);
        w.registry.get<Transform>(moved).position.x = bad;
        w.registry.get<Transform>(scaled).scale = {bad, bad, 1.0f};
        w.steps(2);
        w.registry.get<Transform>(moved).position = {0.0f, 0.0f, 0.0f};
        w.registry.get<Transform>(scaled).scale = {0.0f, 0.0f, 0.0f};
        w.registry.destroy(fresh);
        w.steps(1);
        CHECK(w.physics->overlap_circle({16.0f, 16.0f}, 4.0f) == std::vector<Entity>{moved});
    }
}

TEST_CASE("physics: a small collider far from its entity has the right mass") {
    World w;
    RigidBody body = dynamic();
    for (const ColliderShape shape : {ColliderShape::Box, ColliderShape::Circle, ColliderShape::Capsule}) {
        Collider c = box(4, 8);
        c.shape = shape;
        const Entity plain = w.add({0.0f, 0.0f}, c, &body);
        c.offset = {5000.0f, -3000.0f};
        const Entity distant = w.add({0.0f, 500.0f}, c, &body);
        w.steps(1);
        CHECK(w.physics->mass(distant) == doctest::Approx(w.physics->mass(plain)));
        w.registry.get<RigidBody>(distant).fixed_rotation = true;
        w.registry.get<Collider>(distant).density = w.registry.get<Collider>(plain).density = 2.0f;
        w.steps(1);
        CHECK(w.physics->mass(distant) == doctest::Approx(w.physics->mass(plain)));
        w.registry.get<RigidBody>(distant).type = BodyType::Kinematic;
        w.steps(1);
        w.registry.get<RigidBody>(distant).type = BodyType::Dynamic;
        w.registry.get<RigidBody>(distant).fixed_rotation = false;
        w.steps(1);
        CHECK(w.physics->mass(distant) == doctest::Approx(w.physics->mass(plain)));
        w.physics->apply_impulse(distant, {0.1f, 0.0f});
        w.steps(60);
        CHECK(w.at(distant).x > 1.0f);
        CHECK(w.at(distant).y == near(500.0f, 0.5f));
        w.registry.destroy(plain);
        w.registry.destroy(distant);
    }
}

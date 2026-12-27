// The same input gives the same result; extreme input does no harm; and a measurement.
#include <bit>
#include <chrono>
#include <cstdlib>

#include "world.hpp"

using namespace test;

namespace {

// The same numbers on every system, unlike the distributions of the standard library.
struct Random {
    std::uint32_t state = 1;
    std::uint32_t next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    float value(float low, float high) { return low + (high - low) * static_cast<float>(next() >> 8) / 16777216.0f; }
    Vec3 vector(float low, float high) {
        const float x = value(low, high), y = value(low, high), z = value(low, high);
        return {x, y, z};
    }
    bool one_in(std::uint32_t n) { return next() % n == 0; }
};

struct Hash {
    std::uint64_t value = 14695981039346656037ull;
    void add(std::uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            value = (value ^ (v & 0xff)) * 1099511628211ull;
            v >>= 8;
        }
    }
    void add(float v) { add(std::bit_cast<std::uint32_t>(v + 0.0f)); }
    void add(Vec3 v) {
        add(v.x);
        add(v.y);
        add(v.z);
    }
};

// Everything at once: falling things of all shapes, compound bodies, sensors, a lift, characters, a mesh, parents, and
// changes by the game that depend on contacts.
std::uint64_t play(unsigned threads, int steps, bool other_scene_first = false) {
    World w{kGravity, threads};
    if (other_scene_first) {
        for (int i = 0; i < 50; ++i)
            w.add({static_cast<float>(i), 1, 0}, World::box({2, 1, 1}), World::body());
        w.run(30);
        w.registry.clear();
    }
    w.models["hills"] = ground(20, 60, [](float x, float z) {
        return 0.01f * (x * x + z * z) * 0.3f + 0.25f * static_cast<float>((static_cast<int>(x + z + 100) % 3));
    });
    w.models["rock"] = model({{0, 0, 0}, {1, 0, 0.2f}, {0.1f, 1.1f, 0}, {0, 0.1f, 0.9f}, {0.7f, 0.8f, 0.7f}},
                             {0, 1, 2, 0, 2, 3, 0, 3, 1, 1, 4, 2, 2, 4, 3, 3, 4, 1});
    w.open_models();
    Random random;
    Collider3D hills = World::shape(ColliderShape3D::Mesh);
    hills.model = AssetId("models/hills");
    w.add({0, 0, 0}, hills);
    std::vector<Entity> things;
    // One random number per statement: compilers evaluate the arguments of a call in different orders.
    const auto spawn = [&](Vec3 at) {
        Collider3D c;
        c.shape = static_cast<ColliderShape3D>(random.next() % 5);
        c.size = random.vector(0.4f, 1.2f);
        c.model = AssetId("models/rock");
        c.restitution = random.value(0, 0.6f);
        c.friction = random.value(0, 1);
        if (random.one_in(5)) c.layer = "red";
        if (random.one_in(7)) c.collides_with = {"default"};
        RigidBody3D b = World::body(BodyType3D::Dynamic, random.vector(-3, 3));
        b.continuous = random.one_in(4);
        const Entity e = w.add(at, c, b, random.vector(-180, 180));
        if (random.one_in(4)) {
            Collider3D more;
            more.shape = static_cast<ColliderShape3D>(random.next() % 4);
            more.size = random.vector(0.3f, 0.8f);
            more.sensor = random.one_in(3);
            const Vec3 place = random.vector(-0.6f, 0.6f);
            const Entity part = w.add(place, more, random.vector(-90, 90));
            (void)w.registry.set_parent(part, random.one_in(3) && !things.empty() ? things.back() : e);
        }
        things.push_back(e);
    };
    for (int i = 0; i < 120; ++i)
        spawn(random.vector(-8, 8) + Vec3{0, 14, 0});
    w.add({0, 2, 0}, World::sensor({6, 4, 6}));
    const Entity lift = w.add({5, 1, 5}, World::box({4, 0.5f, 4}), World::body(BodyType3D::Kinematic, {0, 1, 0}));
    std::vector<Entity> walkers;
    for (int i = 0; i < 4; ++i)
        walkers.push_back(w.character({static_cast<float>(i) * 3 - 5, 12, -4}));

    Hash hash;
    for (int step = 0; step < steps; ++step) {
        w.rigid(lift).velocity.y = step / 120 % 2 == 0 ? 1.0f : -1.0f;
        w.rigid(lift).angular_velocity.y = 20.0f;
        for (std::size_t i = 0; i < walkers.size(); ++i) {
            CharacterController3D& c = w.walker(walkers[i]);
            c.velocity.x = random.one_in(20) ? random.value(-4, 4) : c.velocity.x;
            c.velocity.z = random.one_in(20) ? random.value(-4, 4) : c.velocity.z;
            if (c.on_ground && random.one_in(60)) c.velocity.y = 5.0f;
        }
        for (const ContactEvent3D& e : w.physics->contacts()) {
            if (step < 2) break;  // of the other scene
            hash.add(e.a.index * 4 + (e.kind == kBegin ? 1u : 0u) + (e.sensor ? 2u : 0u));
            hash.add(e.b.index);
            hash.add(e.point);
            hash.add(e.normal);
            hash.add(e.speed);
            if (e.kind == kBegin && random.one_in(200) && w.registry.valid(e.b) && e.b != lift &&
                w.registry.has<RigidBody3D>(e.b))
                w.registry.queue_destroy(e.b);
        }
        w.registry.flush_destroyed();
        if (random.one_in(30)) spawn({0, 15, 0});
        const Entity one = things[random.next() % things.size()];
        if (w.registry.valid(one)) {
            if (random.one_in(10)) w.physics->apply_impulse(one, random.vector(-900, 900));
            if (random.one_in(50)) w.at(one).position = random.vector(-5, 5) + Vec3{0, 12, 0};
            if (random.one_in(50)) w.at(one).scale = random.vector(0.5f, 1.5f);
        }
        w.physics->step(kStep);
        const Vec3 from = random.vector(-9, 9) + Vec3{0, 20, 0}, to = random.vector(-9, 9);
        if (const auto hit = w.physics->raycast(from, to)) {
            hash.add(hit->entity.index);
            hash.add(hit->distance);
        }
    }
    for (const Entity e : w.registry.view<Transform>().entities()) {
        hash.add(e.index);
        hash.add(w.at(e).position);
        hash.add(w.at(e).rotation);
        if (const RigidBody3D* b = w.registry.try_get<RigidBody3D>(e)) {
            hash.add(b->velocity);
            hash.add(b->angular_velocity);
        }
    }
    return hash.value;
}

}  // namespace

TEST_CASE("the same result with any number of threads, in every run, and after another scene") {
    const std::uint64_t first = play(1, 2000);
    CHECK(play(2, 2000) == first);
    CHECK(play(4, 2000) == first);
    CHECK(play(3, 2000, true) == first);
}

// Recorded with GCC 13 on x86-64. If this fails on one system only, recorded games will not be the same there. If it
// fails everywhere after a change of the module or of Jolt, that change moves things differently: replays of 3D games
// can need new recordings. Then write the new number here.
TEST_CASE("the same result on every system") { CHECK(play(3, 600) == 11265705136189181573ull); }

TEST_CASE("extreme values do no harm") {
    constexpr float kInfinity = std::numeric_limits<float>::infinity(), kNan = std::numeric_limits<float>::quiet_NaN();
    const float values[] = {0.0f,  -0.0f, 1.0f,   -1.0f,     1e-30f,     1e-6f, 1e6f, -1e6f,
                            1e30f, 3e38f, -3e38f, kInfinity, -kInfinity, kNan,  0.5f, 1e-3f};
    log::set_level(log::Level::Error);
    for (std::uint32_t seed = 1; seed <= 40; ++seed) {
        CAPTURE(seed);
        Random random{seed};
        const auto any = [&] { return values[random.next() % std::size(values)]; };
        const auto some = [&](Vec3 v) {
            const auto one = [&](float x) { return random.one_in(6) ? any() : x; };
            return Vec3{one(v.x), one(v.y), one(v.z)};
        };
        World w;
        w.floor();
        std::vector<Entity> all;
        const auto change = [&](Entity e) {
            Transform& t = w.at(e);
            t.position = some(t.position);
            t.rotation = some(t.rotation);
            t.scale = some(t.scale);
            if (Collider3D* c = w.registry.try_get<Collider3D>(e)) {
                c->size = some(c->size);
                c->offset = some(c->offset);
                c->shape = static_cast<ColliderShape3D>(random.next() % 6);
                if (random.one_in(4)) c->density = any();
                if (random.one_in(4)) c->friction = any();
                if (random.one_in(4)) c->restitution = any();
                if (random.one_in(4)) c->sensor = !c->sensor;
            }
            if (RigidBody3D* b = w.registry.try_get<RigidBody3D>(e)) {
                b->velocity = some(b->velocity);
                b->angular_velocity = some(b->angular_velocity);
                if (random.one_in(4)) b->mass = any();
                if (random.one_in(4)) b->linear_damping = any();
                if (random.one_in(4)) b->angular_damping = any();
                if (random.one_in(4)) b->gravity_scale = any();
                if (random.one_in(4)) b->type = static_cast<BodyType3D>(random.next() % 3);
                b->continuous = random.one_in(2);
                b->lock_rotation_x = random.one_in(2);
                b->lock_rotation_y = random.one_in(2);
            }
            if (CharacterController3D* c = w.registry.try_get<CharacterController3D>(e)) {
                c->velocity = some(c->velocity);
                for (float* v : {&c->radius, &c->height, &c->max_slope, &c->step_height, &c->gravity_scale, &c->mass,
                                 &c->push_force}) {
                    if (random.one_in(8)) *v = any();
                }
            }
        };
        for (int i = 0; i < 40; ++i) {
            const Entity e = w.entity(random.vector(-3, 5));
            if (random.one_in(8))
                w.registry.add<CharacterController3D>(e);
            else
                w.registry.add<Collider3D>(e);
            if (random.one_in(2)) w.registry.add<RigidBody3D>(e);
            if (random.one_in(3) && !all.empty()) (void)w.registry.set_parent(e, all[random.next() % all.size()]);
            all.push_back(e);
            if (random.one_in(2)) change(e);
        }
        for (int step = 0; step < 60; ++step) {
            const Entity e = all[random.next() % all.size()];
            if (random.one_in(3)) change(e);
            w.physics->apply_impulse(e, some({1, 1, 1}));
            w.physics->apply_impulse_at(e, some({1, 1, 1}), some({}));
            w.physics->apply_force(e, some({1, 1, 1}));
            w.physics->apply_torque(e, some({1, 1, 1}));
            if (random.one_in(20)) w.physics->set_gravity(some(kGravity));
            w.physics->step(random.one_in(10) ? any() : kStep);
            (void)w.physics->raycast(some({}), some({1, 1, 1}));
            (void)w.physics->sphere_cast(some({}), some({1, 1, 1}), any());
            (void)w.physics->overlap_box(some({}), some({1, 1, 1}), some({}));
            (void)w.physics->overlap_sphere(some({}), any());
        }
        // Everything that can be a number is one again.
        for (const Entity e : w.registry.view<RigidBody3D, Collider3D, Transform>().entities()) {
            if (w.registry.parent(e) || w.registry.has<CharacterController3D>(e)) continue;
            const Vec3 p = w.at(e).position, v = w.rigid(e).velocity;
            CHECK((std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)));
            CHECK((std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z)));
        }
    }
    log::set_level(log::Level::Info);
}

TEST_CASE("extreme: velocities are limited before Jolt sees them") {
    World w{Vec3{}};
    const auto all_good = [&] {
        for (const Entity e : w.registry.view<RigidBody3D>().entities()) {
            CHECK(length(w.rigid(e).velocity) <= 5011.0f);
            CHECK(length(w.rigid(e).angular_velocity) <= 10021.0f);
        }
    };
    for (const float fast : {4999.0f, 5000.0f, 5001.0f, 5004.9f, 5006.0f, 5009.9f, 5011.0f, 9000.0f, 1e6f, 3e38f}) {
        CAPTURE(fast);
        for (const Vec3 way : {Vec3{1, 0, 0}, Vec3{0.57735f, 0.57735f, 0.57735f}, Vec3{1, 1, 1}}) {
            for (const BodyType3D type : {BodyType3D::Dynamic, BodyType3D::Kinematic}) {
                RigidBody3D b = World::body(type, way * fast);  // from the start
                b.angular_velocity = way * fast * 2.0f;
                const Entity e = w.add({}, World::box({1, 1, 1}), b);
                w.run(2);
                all_good();
                w.rigid(e).velocity = -way * fast;  // set at run time
                w.rigid(e).angular_velocity = -way * fast * 2.0f;
                w.run(1);
                w.collider(e).size.x += 0.1f;  // a new body with what the last step left
                w.run(2);
                w.physics->apply_impulse(e, way * fast * 1000.0f);
                w.physics->apply_impulse_at(e, way * fast * 1000.0f, w.at(e).position + Vec3{0.3f, 0.2f, 0});
                w.physics->apply_torque(e, way * fast * 1000.0f);
                w.collider(e).size.x += 0.1f;
                w.run(2);
                all_good();
                w.registry.destroy(e);
            }
            const Entity runner = w.character({});
            w.walker(runner).velocity = way * fast;
            w.run(3);
            w.physics->apply_impulse(runner, way * fast * 100.0f);
            w.run(1);
            CHECK(length(w.walker(runner).velocity) <= 5011.0f);
            w.registry.destroy(runner);
        }
    }
}

TEST_CASE("extreme: sizes and distances") {
    World w;
    const Entity tiny = w.add({0, 1, 0}, World::box({1e-9f, 1e-9f, 1e-9f}), World::body());
    const Entity none = w.add({3, 1, 0}, World::box({0, 1, 1}), World::body());
    const Entity vast = w.add({0, -1e5f, 0}, World::box({1e9f, 1e5f, 1e9f}));
    const Entity thin = w.add({6, 1, 0}, World::box({1000, 0.001f, 1000}), World::body());
    const Entity lost = w.add({1e9f, 0, 0}, World::box({1, 1, 1}), World::body());
    const Entity runner = w.character({5e4f, 0, 0});
    w.run(60);
    CHECK(w.at(none).position == Vec3{3, 1, 0});
    CHECK(w.at(tiny).position.y < 1.0f);
    CHECK(w.at(vast).position.y == -40'000.0f);
    CHECK(std::isfinite(w.at(thin).position.y));
    CHECK(w.at(lost).position.x == 40'000.0f);
    CHECK(w.at(runner).position.x == 40'000.0f);
    // A fall without end ends at the edge of the world.
    w.registry.destroy(vast);
    w.rigid(lost).velocity = {0, -4000, 0};
    w.run(1200);
    CHECK(w.at(lost).position.y == doctest::Approx(-40'000.0f));
}

TEST_CASE("extreme: many bodies and deep hierarchies") {
    World w{kGravity, 3};
    w.floor(400);
    // Far below each other, with a collider on every level: one body.
    const Entity top = w.add({0, 5, 100}, World::box({1, 1, 1}), World::body());
    Entity last = top;
    for (int i = 0; i < 2000; ++i) {
        const Entity e = w.add({0.01f, 0, 0}, World::box({0.1f, 0.1f, 0.1f}));
        REQUIRE(w.registry.set_parent(e, last).ok());
        last = e;
    }
    // Each one a body.
    last = {};
    Entity far;
    for (int i = 0; i < 1000; ++i) {
        const Entity e = w.add({0, 0, i == 0 ? -100.0f : 1.5f}, World::box({1, 1, 1}), World::body());
        w.at(e).position.y = i == 0 ? 0.6f : 0.0f;
        if (last) REQUIRE(w.registry.set_parent(e, last).ok());
        last = e;
        if (i == 150) far = e;  // the others are not above the floor
    }
    for (int i = 0; i < 4000; ++i)
        w.add({static_cast<float>(i % 20) * 1.1f - 60, static_cast<float>(i / 400) * 1.1f + 0.5f,
               static_cast<float>(i / 20 % 20) * 1.1f},
              World::box({1, 1, 1}), World::body());
    w.run(30);
    CHECK(w.position(top).y > 0.4f);
    CHECK(w.position(far).y == doctest::Approx(0.5f).epsilon(0.1));
    w.registry.clear();
    w.run(1);
}

// Not a test: maze_test_physics3d -tc="measure*" --no-skip
TEST_CASE("measure 1,000 stacked boxes and a character" * doctest::skip()) {
    const auto measure = [](const std::string& name, unsigned threads, bool boxes, bool characters) {
        World w{kGravity, threads};
        w.floor();
        if (boxes) {
            for (int i = 0; i < 1000; ++i)
                w.add({static_cast<float>(i % 10) * 1.5f, static_cast<float>(i / 100) + 0.5f,
                       static_cast<float>(i / 10 % 10) * 1.5f},
                      World::box({1, 1, 1}), World::body());
        }
        if (characters) w.character({-3, 0, 5});
        w.run(10);
        std::vector<double> times;
        for (int i = 0; i < 400; ++i) {
            if (boxes) {  // nothing may sleep
                w.registry.view<RigidBody3D>().each(
                    [&](Entity, RigidBody3D& b) { b.velocity.y += (i & 1) != 0 ? 1e-3f : -1e-3f; });
            }
            if (characters) {
                const Entity e = w.registry.view<CharacterController3D>().first();
                w.walker(e).velocity.z = (i / 60) % 2 != 0 ? 2.0f : -2.0f;
            }
            const auto start = std::chrono::steady_clock::now();
            w.physics->step(kStep);
            times.push_back(
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        }
        std::sort(times.begin(), times.end());
        MESSAGE(name, ", ", threads, " workers: ", times[times.size() / 2], " ms per step in the middle, ",
                times[times.size() / 10], " in the fastest tenth, ", times.back(), " at most");
    };
    for (const unsigned threads : {1u, 3u}) {
        measure("1000 boxes", threads, true, false);
        measure("1 character", threads, false, true);
        measure("both", threads, true, true);
    }
}

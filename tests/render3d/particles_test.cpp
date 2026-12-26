#include <cmath>
#include <cstdlib>

#include "scene_particles.hpp"
#include "scene_support.hpp"

using namespace maze;
using namespace maze::test3d;

namespace {

constexpr float kStep = 1.0f / 60.0f;

struct Fixture {
    Registry registry;
    JobSystem jobs{3};
    WorldPoses poses;
    scene::Particles particles;
    View3D view = View3D::perspective({{0, 0, 10}, {}, {1, 1, 1}}, 60, 0.1f, {160, 120});
    Entity e = registry.create();
    Fixture() { registry.add(e, Transform{}); }
    void step(int count) {
        for (int i = 0; i < count; ++i)
            particles.step(registry, kStep);
    }
    const scene::Particles::Drawing& collect(float alpha = 1, int limit = 100000) {
        poses.update(registry, alpha);
        return particles.collect(registry, poses, view, {0, 0, -1}, alpha, limit, jobs);
    }
    std::size_t alive() { return collect().data.size(); }
};

ParticleEmitter3D one_particle() {
    ParticleEmitter3D p;
    p.rate = 0;
    p.burst = 1;
    p.spread = 0;
    p.lifetime = 10;
    p.fade_in = 0;
    return p;
}

}  // namespace

TEST_CASE_FIXTURE(Fixture, "rate, lifetime and the largest number") {
    ParticleEmitter3D& p = registry.add(e, ParticleEmitter3D{});
    p.rate = 100;
    p.lifetime = 0.5f;
    step(60);
    CHECK(alive() >= 48);
    CHECK(alive() <= 51);
    p.max_particles = 20;
    step(120);
    CHECK(alive() <= 20);
    p.active = false;
    step(31);
    CHECK(alive() == 0);
    p.active = true;
    p.rate = 1e30f;  // set by code, not through the component's limits
    p.max_particles = 2000000000;
    step(10);
    CHECK(alive() <= 20000);
    p.max_particles = 100;
    p.rate = 7;  // fewer than one per step
    p.lifetime = 1000;
    step(1);
    registry.destroy(e);
    step(1);
    CHECK(alive() == 0);
}

TEST_CASE_FIXTURE(Fixture, "bursts") {
    ParticleEmitter3D p = one_particle();
    p.burst = 30;
    registry.add(e, p);
    step(1);
    CHECK(alive() == 30);
    step(10);
    CHECK(alive() == 30);
    registry.get<ParticleEmitter3D>(e).trigger = 5;
    step(1);
    CHECK(alive() == 60);
    registry.destroy(e);  // a new entity in the same place starts again
    e = registry.create();
    registry.add(e, Transform{});
    registry.add(e, p);
    step(1);
    CHECK(alive() == 30);
}

TEST_CASE_FIXTURE(Fixture, "a particle flies as physics says") {
    ParticleEmitter3D p = one_particle();
    p.speed = 5;
    p.gravity = 10;
    SUBCASE("free") {
        registry.add(e, p);
        step(60);
        const Vec3 at = collect().data.at(0).position;  // 5 * 1 - 10 / 2
        CHECK(length(at) < 0.01f);
        // Between two steps too.
        const float half = collect(0.5f).data.at(0).position.y;
        const float t = 59.5f * kStep;
        CHECK(half == doctest::Approx(5 * t - 5 * t * t));
    }
    SUBCASE("with drag it ends with the speed of the wind") {
        p.gravity = 0;
        p.drag = 4;
        p.wind = {3, 0, 0};
        registry.add(e, p);
        step(300);
        const Vec3 a = collect().data.at(0).position;
        step(60);
        const Vec3 b = collect().data.at(0).position;
        CHECK(length(b - a - Vec3{3, 0, 0}) < 0.01f);
        CHECK(b.y == doctest::Approx(5.0f / 4.0f).epsilon(0.01));
    }
    SUBCASE("direction, spread and box turn with the entity") {
        registry.get<Transform>(e).rotation = {0, 0, 90};  // up becomes -x
        p.gravity = 0;
        p.burst = 200;
        p.spread = 30;
        p.box = {0, 2, 0};
        registry.add(e, p);
        step(1);
        const auto first = collect(0).data;
        step(60);
        const auto last = collect(0).data;
        REQUIRE(first.size() == 200);
        float widest = 0;
        for (std::size_t i = 0; i < 200; ++i) {
            CHECK(std::abs(first[i].position.y) < 0.01f);
            CHECK(std::abs(first[i].position.x) <= 1.0f);
        }
        for (const scene::ParticleData& d : last) {
            const float side = std::sqrt(d.position.y * d.position.y + d.position.z * d.position.z);
            widest = std::max(widest, side);
            CHECK(side <= 5 * std::sin(to_radians(30)) + 0.01f);
            CHECK(d.position.x < -3);
        }
        CHECK(widest > 2);
    }
}

TEST_CASE_FIXTURE(Fixture, "world and local space") {
    ParticleEmitter3D p = one_particle();
    p.speed = 0;
    for (const bool local : {false, true}) {
        CAPTURE(local);
        p.local_space = local;
        registry.get<Transform>(e).position = {};
        registry.add(e, p);
        step(2);
        registry.get<Transform>(e).position = {3, 0, 0};
        CHECK(collect().data.at(0).position.x == doctest::Approx(local ? 3 : 0));
        registry.remove<ParticleEmitter3D>(e);
        step(1);
    }
}

TEST_CASE_FIXTURE(Fixture, "the same steps give the same particles, another seed gives others") {
    ParticleEmitter3D p;
    p.rate = 200;
    p.speed_random = p.size_random = p.lifetime_random = 0.5f;
    registry.add(e, p);
    step(50);
    const auto positions = [](const scene::Particles::Drawing& d) {
        std::vector<Vec3> v;
        for (const scene::ParticleData& x : d.data)
            v.push_back(x.position);
        return v;
    };
    const std::vector<Vec3> a = positions(collect());
    Fixture other;
    other.registry.add(other.e, p);
    other.step(50);
    CHECK(positions(other.collect()) == a);
    Fixture third;
    p.seed = 9;
    third.registry.add(third.e, p);
    third.step(50);
    CHECK(positions(third.collect()) != a);
}

TEST_CASE_FIXTURE(Fixture, "order and limit") {
    ParticleEmitter3D p = one_particle();
    p.burst = 100;
    p.box = {1, 1, 4};
    registry.add(e, p);
    const Entity far = registry.create();
    registry.add(far, Transform{{0, 0, -20}, {}, {1, 1, 1}});
    registry.add(far, p);
    step(1);
    const auto& all = collect();
    REQUIRE(all.batches.size() == 2);
    CHECK(all.batches[0].distance > all.batches[1].distance);
    for (const scene::ParticleBatch& b : all.batches) {
        for (std::uint32_t i = 1; i < b.count; ++i)
            CHECK(all.data[b.first + i - 1].position.z <= all.data[b.first + i].position.z);
    }
    const auto& some = collect(1, 130);
    CHECK(some.left_out == 70);
    REQUIRE(some.batches.size() == 2);
    CHECK(some.batches[0].count == 30);  // the one further away
    CHECK(some.batches[1].count == 100);
}

TEST_CASE("particles in the picture: colour, blending, softness and what hides them") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    Environment& environment = world.dark();
    environment.sky_color = {255, 255, 255, 255};
    environment.sky_intensity = 0.25f;
    world.image("half", [] {
        return Result<ImageData>(make_image(64, 64, ImageUsage::Color, [](int x, int) {
            return Color{255, 255, 255, static_cast<std::uint8_t>(x < 32 ? 0 : 255)};
        }));
    });
    world.open_assets();
    world.assets.load_now<ImageData>(AssetId("half"));
    const Entity e = world.add({});
    ParticleEmitter3D p = one_particle();
    p.speed = 0;
    p.size_start = p.size_end = 2;
    p.color_start = p.color_end = {255, 0, 0, 255};
    p.softness = 0;
    world.look({0, 0, 4}, {});
    const auto show = [&] {
        world.registry.add(e, p);
        world.renderer->step(world.registry, kStep);
        world.draw();
        world.registry.remove<ParticleEmitter3D>(e);
        world.renderer->step(world.registry, kStep);
        return world.lit();
    };
    CHECK(length(show().at(80, 60) - Vec3{1, 0, 0}) < 0.02f);
    CHECK(world.renderer->stats().particles == 1);
    CHECK(show().at(5, 5).y == doctest::Approx(0.25f));
    p.blend = ParticleBlend::Additive;
    p.intensity = 4;
    CHECK(length(show().at(80, 60) - Vec3{4.25f, 0.25f, 0.25f}) < 0.05f);
    p.blend = ParticleBlend::Alpha;
    p.intensity = 1;
    p.texture = AssetId("half");
    Picture picture = show();
    // Turned by a random angle: half of it is there.
    int red = 0, all = 0;
    for (int y = 30; y < 90; ++y) {
        for (int x = 50; x < 110; ++x) {
            const Vec3 c = picture.at(x, y);
            all += c.x > 0.9f;
            red += c.x > 0.9f && c.y < 0.1f;
        }
    }
    CHECK(red == all);
    CHECK(red > 1000);
    CHECK(red < 1700);
    p.texture = {};

    // A wall 0.1 m behind the middle of the particle.
    world.shape(MeshShape::Box, {0, 0, -0.6f}, {10, 10, 1});
    p.softness = 0.4f;
    CHECK(show().at(80, 60).x == doctest::Approx(0.25f).epsilon(0.05));
    p.softness = 0;
    CHECK(show().at(80, 60).x > 0.95f);
    world.shape(MeshShape::Box, {0, 0, 1}, {10, 10, 1});
    CHECK(show().at(80, 60).x < 0.01f);  // the walls are black
}

TEST_CASE("smoke takes the light of the scene and lies in shadows") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    ParticleEmitter3D p = one_particle();
    p.speed = 0;
    p.size_start = p.size_end = 1;
    p.color_end = p.color_start;
    p.lit = true;
    for (const float x : {-1.0f, 1.0f})
        world.registry.add(world.add({x, 0, 0}), p);
    world.registry.add(world.add({}, {-90, 0, 0}),
                       DirectionalLight{.color = {}, .intensity = 2 * kPi, .cast_shadows = true});
    world.shape(MeshShape::Box, {1, 2, 0}, {1.6f, 0.1f, 3});  // a roof above the right one
    world.look({0, 0, 4}, {});
    world.renderer->step(world.registry, kStep);
    world.draw();
    const Picture picture = world.lit();
    CHECK(picture.gray(54, 60) == doctest::Approx(1.0).epsilon(0.05));
    CHECK(picture.gray(106, 60) < 0.02f);
}

// To look at: MAZE_DEMO_SIZE=1280 with -ns.
TEST_CASE("fire, smoke, sparks and rain" * doctest::skip()) {
    gpu::Device* d = device();
    if (!d) return;
    const char* size = std::getenv("MAZE_DEMO_SIZE");
    const int width = size ? std::atoi(size) : 640;
    World world(*d, width, width * 9 / 16, RenderSettings3D{});
    world.shape(MeshShape::Plane, {}, {40, 1, 40});
    for (int i = 0; i < 5; ++i)
        world.shape(MeshShape::Cylinder, {std::cos(i * 1.257f) * 0.45f - 2, 0.1f, std::sin(i * 1.257f) * 0.45f},
                    {0.2f, 0.25f, 0.2f});
    world.shape(MeshShape::Box, {2.2f, 0.6f, -0.5f}, {1.2f, 1.2f, 1.2f});
    ParticleEmitter3D fire;
    fire.rate = 90;
    fire.box = {0.5f, 0.05f, 0.5f};
    fire.speed = 1.6f;
    fire.speed_random = 0.4f;
    fire.lifetime = 0.9f;
    fire.lifetime_random = 0.5f;
    fire.size_start = 0.55f;
    fire.size_end = 0.1f;
    fire.color_start = {255, 150, 40, 110};
    fire.color_end = {255, 40, 5, 0};
    fire.intensity = 5;
    fire.blend = ParticleBlend::Additive;
    world.registry.add(world.add({-2, 0.15f, 0}), fire);
    ParticleEmitter3D smoke;
    smoke.rate = 12;
    smoke.box = {0.3f, 0, 0.3f};
    smoke.speed = 1.2f;
    smoke.drag = 0.5f;
    smoke.wind = {0.9f, 0.7f, 0};
    smoke.lifetime = 5;
    smoke.size_start = 0.5f;
    smoke.size_end = 2.6f;
    smoke.size_random = 0.4f;
    smoke.color_start = {70, 70, 75, 130};
    smoke.color_end = {130, 130, 135, 0};
    smoke.lit = true;
    smoke.softness = 0.5f;
    world.registry.add(world.add({-2, 0.9f, 0}), smoke);
    ParticleEmitter3D sparks;
    sparks.rate = 120;
    sparks.spread = 70;
    sparks.speed = 5;
    sparks.speed_random = 0.7f;
    sparks.gravity = 9.8f;
    sparks.lifetime = 0.9f;
    sparks.lifetime_random = 0.5f;
    sparks.size_start = sparks.size_end = 0.03f;
    sparks.stretch = 0.04f;
    sparks.color_start = {255, 200, 120, 255};
    sparks.color_end = {255, 90, 20, 255};
    sparks.intensity = 12;
    sparks.softness = 0;
    sparks.blend = ParticleBlend::Additive;
    world.registry.add(world.add({2.2f, 1.2f, -0.5f}), sparks);
    ParticleEmitter3D rain;
    rain.rate = 1500;
    rain.max_particles = 3000;
    rain.box = {20, 0, 14};
    rain.direction = {0.08f, -1, 0};
    rain.spread = 1;
    rain.speed = 11;
    rain.lifetime = 0.8f;
    rain.size_start = rain.size_end = 0.012f;
    rain.stretch = 0.03f;
    rain.color_start = rain.color_end = {190, 205, 225, 120};
    rain.fade_in = 0;
    world.registry.add(world.add({0, 8, 0}), rain);
    world.registry.add(world.add({}, {-35, -50, 0}),
                       DirectionalLight{.color = {200, 215, 255, 255}, .intensity = 1.2f, .cast_shadows = true});
    world.registry.add(world.add({-2, 0.7f, 0.3f}),
                       PointLight{.color = {255, 140, 50, 255}, .intensity = 5, .range = 8});
    Environment environment;
    environment.sky_color = {50, 60, 80};
    environment.horizon_color = {110, 115, 125};
    environment.sky_intensity = 0.7f;
    world.registry.add(world.registry.create(), environment);
    world.look({0.3f, 1.7f, 6.5f}, {0, 1.3f, 0}, 50);
    world.before_frame = [&](int) { world.renderer->step(world.registry, kStep); };
    for (int i = 0; i < 180; ++i)
        world.renderer->step(world.registry, kStep);
    world.draw(16);
    world.finished().save("particles.png");
}

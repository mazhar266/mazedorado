// What is left out, what is drawn only once, and what is said about it.
#include <cmath>

#include "maze/core/log.hpp"
#include "scene_support.hpp"

using namespace maze;
using namespace maze::test3d;

namespace {

void place(World& world, Entity e, Vec3 position) {
    world.registry.get<Transform>(e).position = position;
    world.registry.get<PreviousTransform>(e).value.position = position;
}

}  // namespace

TEST_CASE("shadow maps are drawn again only when something in them changed") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    world.shape(MeshShape::Plane, {}, {30, 1, 30});
    const Entity box = world.shape(MeshShape::Box, {0, 0.5f, 0});
    const Entity far_box = world.shape(MeshShape::Box, {8, 0.5f, 0});
    world.registry.add(world.add({}, {-60, 30, 0}), DirectionalLight{});
    const Entity lamp = world.add({0, 3, 0}, {-90, 0, 0});
    world.registry.add(
        lamp,
        SpotLight{
            .color = {}, .intensity = 30, .range = 5, .inner_angle = 30, .outer_angle = 40, .cast_shadows = true});
    world.look({0, 6, 6}, {});
    const RenderStats3D& stats = world.renderer->stats();
    // The same picture as a renderer that remembers nothing.
    const auto right = [&] {
        const Picture now = world.lit();
        const int drawn = stats.shadow_maps_drawn;
        world.renderer->reset();
        RenderSettings3D other = world.renderer->settings();
        const RenderSettings3D before = other;
        other.shadow_size = other.local_shadow_size = 0;
        world.renderer->set_settings(other);
        world.draw();
        world.renderer->set_settings(before);
        world.draw();
        CHECK(stats.shadow_maps_drawn == stats.shadow_maps);
        CHECK(difference(now, world.lit()) == 0);
        return drawn;
    };
    world.draw();
    CHECK(stats.shadow_maps == 5);
    CHECK(stats.shadow_maps_drawn == 5);
    world.draw();
    CHECK(stats.shadow_maps_drawn == 0);
    CHECK(right() == 0);

    place(world, box, {0.5f, 0.5f, 0});
    world.draw();
    CHECK(right() == 5);
    place(world, far_box, {8.5f, 0.5f, 0});  // not in the light of the lamp
    world.draw();
    CHECK(right() < 5);
    place(world, lamp, {0.2f, 3, 0});
    world.draw();
    CHECK(right() == 1);
    world.registry.get<MeshRenderer>(box).cast_shadows = false;
    world.draw();
    CHECK(right() == 5);
    // A small step of the camera leaves most of the sun's maps as they are.
    world.look({0.01f, 6, 6}, {0.01f, 0, 0});
    world.draw();
    CHECK(right() <= 2);
    // Another place in the texture: a second lamp that comes first.
    const Entity second = world.add({0, 4, 3}, {-90, 0, 0});
    world.registry.add(
        second,
        SpotLight{
            .color = {}, .intensity = 30, .range = 9, .inner_angle = 30, .outer_angle = 40, .cast_shadows = true});
    world.draw();
    right();
    world.registry.remove<SpotLight>(second);
    world.draw();
    right();
}

TEST_CASE("the shadow of a skeleton moves with it") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    world.model("rod", [] { return Result<ModelData>(bending_rod(2, 0.4f)); });
    world.open_assets();
    world.assets.load_now<ModelData>(AssetId("rod"));
    world.shape(MeshShape::Plane, {}, {30, 1, 30});
    world.registry.add(world.add({}), model_renderer("rod"));
    world.registry.add(world.add({}, {-60, 30, 0}), DirectionalLight{});
    std::vector<Mat4> pose{Mat4{}, Mat4{}, Mat4::translation({0, 1, 0})};
    world.node_matrices = [&](Entity) { return std::span<const Mat4>(pose); };
    world.look({0, 6, 6}, {});
    world.draw(2);
    CHECK(world.renderer->stats().shadow_maps_drawn == 0);
    pose[2] = Mat4::trs({0, 1, 0}, Quat::from_euler({0, 0, 40}), {1, 1, 1});
    world.draw();
    CHECK(world.renderer->stats().shadow_maps_drawn > 0);
}

TEST_CASE("distance and size decide what is drawn, and levels of detail do not flicker") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    const Entity ball = world.shape(MeshShape::Sphere, {});
    const RenderStats3D& stats = world.renderer->stats();
    const auto objects = [&](float distance) {
        world.look({0, 0, distance}, {});
        world.draw();
        return stats.objects;
    };
    CHECK(objects(50) == 1);
    CHECK(objects(2000) == 0);  // smaller than a pixel
    CHECK(stats.culled == 1);
    world.registry.get<MeshRenderer>(ball).draw_distance = 20;
    CHECK(objects(19) == 1);
    CHECK(objects(21) == 0);
    world.registry.get<MeshRenderer>(ball).draw_distance = 0;

    // Find the distance at which the mesh changes, and move a little around it.
    objects(1);
    std::uint64_t triangles = stats.triangles;
    float border = 1;
    while (border < 50 && stats.triangles == triangles)
        objects(border += 0.1f);
    REQUIRE(border < 50);
    triangles = stats.triangles;
    int changes = 0;
    for (int i = 0; i < 20; ++i) {
        objects(border + (i % 2 ? 0.15f : -0.15f));
        changes += stats.triangles != triangles;
        triangles = stats.triangles;
    }
    CHECK(changes == 0);
    objects(border * 0.5f);
    CHECK(stats.triangles > triangles);
}

TEST_CASE("limits are told once") {
    gpu::Device* d = device();
    if (!d) return;
    const std::vector<log::Message> before = log::recent();
    const std::uint64_t start = before.empty() ? 0 : before.back().sequence;
    const auto said = [&](const std::string& text) {
        int count = 0;
        for (const log::Message& m : log::recent(start))
            count += m.text.find(text) != std::string::npos;
        return count;
    };
    RenderSettings3D settings = plain_settings();
    settings.local_shadow_size = 256;
    World world(*d, 160, 120, settings);
    world.dark();
    world.shape(MeshShape::Plane, {}, {30, 1, 30});
    for (int i = 0; i < 90; ++i) {
        const float a = static_cast<float>(i);
        world.registry.add(world.add({std::cos(a), 1, std::sin(a)}),
                           PointLight{.color = {}, .intensity = 0.1f, .range = 4, .cast_shadows = i < 60});
    }
    world.look({0, 4, 5}, {});
    world.draw(8);
    CHECK(said("90 lights reach the same place, but only the 64") == 1);
    CHECK(said("lights cast no shadow, because there is no room") == 1);
    CHECK(said("lights are left out") == 0);
    settings.max_lights = 30;
    settings.max_particles = 10;
    world.renderer->set_settings(settings);
    ParticleEmitter3D p;
    p.rate = 0;
    p.burst = 50;
    world.registry.add(world.add({}), p);
    world.renderer->step(world.registry, 0.01f);
    world.draw(3);
    CHECK(said("60 lights are left out, because one picture has at most 30 (max_lights)") == 1);
    CHECK(said("40 particles are left out, because one picture has at most 10 (max_particles)") == 1);
    CHECK(world.renderer->stats().particles == 10);
}

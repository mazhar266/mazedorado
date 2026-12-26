// Very many equal things: 100,000 objects in a wide field.
#include <chrono>
#include <cmath>

#include "scene_support.hpp"

using namespace maze;
using namespace maze::test3d;

namespace {

void build_field(World& world, int count) {
    for (int i = 0; i < 4; ++i)
        world.material(std::format("m{}", i), [i] {
            return Result<MaterialData>(make_material(
                {static_cast<std::uint8_t>(60 + i * 60), 140, static_cast<std::uint8_t>(230 - i * 60)}, 0, 0.8f));
        });
    world.open_assets();
    for (int i = 0; i < 4; ++i)
        world.assets.load_now<MaterialData>(AssetId(std::format("m{}", i)));
    const int side = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count))));
    constexpr std::array kShapes{MeshShape::Box, MeshShape::Sphere, MeshShape::Cylinder};
    for (int i = 0; i < count; ++i) {
        const float x = static_cast<float>(i % side - side / 2) * 1.5f,
                    z = static_cast<float>(i / side - side / 2) * 1.5f;
        const float h = 0.6f + 0.5f * std::sin(static_cast<float>(i) * 1.7f);
        const Entity e = world.shape(kShapes[static_cast<std::size_t>(i % 3)], {x, h * 0.5f, z}, {0.7f, h, 0.7f},
                                     std::format("m{}", i / 7 % 4));
        world.registry.get<Transform>(e).rotation =
            world.registry.get<PreviousTransform>(e).value.rotation = {0, static_cast<float>(i * 37 % 360), 0};
    }
    world.shape(MeshShape::Plane, {}, {600, 1, 600});
    world.registry.add(world.add({}, {-50, 30, 0}), DirectionalLight{});
}

}  // namespace

TEST_CASE("speed with 100,000 objects" * doctest::skip()) {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d, 320, 180);
    build_field(world, 100000);
    d->set_timing(true);
    world.look({0, 6, 40}, {0, 0, 0});
    world.draw(3);
    for (int i = 0; i < 4; ++i) {
        world.look({static_cast<float>(i) * 0.3f, 6, 40}, {static_cast<float>(i) * 0.3f, 0, 0});
        gpu::CommandList& commands = d->begin_frame();
        const auto start = std::chrono::steady_clock::now();
        world.renderer->draw(world.registry, world.view, 1.0f,
                             SceneTarget3D{.commands = commands, .texture = world.target, .area = {}});
        const auto end = std::chrono::steady_clock::now();
        must(d->end_frame());
        const RenderStats3D& s = world.renderer->stats();
        MESSAGE("processor ", std::chrono::duration<double, std::milli>(end - start).count(), " ms, objects ",
                s.objects, ", culled ", s.culled, ", draws ", s.draw_calls, ", triangles ", s.triangles, ", maps ",
                s.shadow_maps_drawn);
    }
    for (const gpu::Timing& t : d->timings().labels)
        MESSAGE(t.name, " ", t.gpu_ms, " ms");
    d->set_timing(false);
    world.finished().save("field.png");
}

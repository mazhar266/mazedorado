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

TEST_CASE("culling on the graphics card gives the same picture") {
    gpu::Device* d = device();
    if (!d) return;
    // Levels of detail depend on what was seen before, and those of shadows follow another rule. Without them, the
    // pictures must be equal; with them, only edges may differ.
    float lod_pixels = 0;
    SUBCASE("full meshes") {}
    SUBCASE("levels of detail") { lod_pixels = 1; }
    // Two worlds with the same history; only one keeps standing objects on the graphics card.
    std::array<std::unique_ptr<World>, 2> worlds;
    for (std::size_t w = 0; w < 2; ++w) {
        RenderSettings3D settings = plain_settings();
        settings.gpu_culling = w == 1;
        settings.lod_pixels = lod_pixels;
        worlds[w] = std::make_unique<World>(*d, 240, 135, settings);
        World& world = *worlds[w];
        build_field(world, 1200);
        const Entity lamp = world.add({2, 3, 6});
        world.registry.add(lamp,
                           PointLight{.color = {255, 120, 60, 255}, .intensity = 12, .range = 9, .cast_shadows = true});
        Environment environment;
        environment.tone_mapping = ToneMapping::None;
        world.registry.add(world.registry.create(), environment);
        world.look({0, 4, 22}, {0, 0, 0});
    }
    const auto both = [&](const std::function<void(World&)>& change) {
        for (const auto& world : worlds)
            change(*world);
    };
    const auto compare = [&](const char* what) {
        CAPTURE(std::string(what));
        both([](World& world) { world.draw(); });
        const Picture a = worlds[0]->lit(), b = worlds[1]->lit();
        int different = 0;
        for (int i = 0; i < a.width * a.height; ++i)
            different += length(a.at(i % a.width, i / a.width) - b.at(i % a.width, i / a.width)) > 0.02f;
        CHECK(different <= (lod_pixels > 0 ? 3000 : 0));
        CHECK(difference(a, b) < (lod_pixels > 0 ? 0.008f : 1e-5f));
        CHECK(worlds[0]->renderer->stats().gpu_objects == 0);
        return worlds[1]->renderer->stats().gpu_objects;
    };
    const auto nth = [](World& world, std::size_t n) { return world.registry.view<MeshRenderer>().entities()[n]; };

    CHECK(compare("the first picture") == 0);
    CHECK(compare("now from the graphics card") == 1200);  // all but the ground
    CHECK(worlds[1]->renderer->stats().objects == 1);
    for (int i = 0; i < 4; ++i) {
        both([&](World& w) {
            w.look({static_cast<float>(i) * 3, 4 + static_cast<float>(i) * 6, 22 - static_cast<float>(i) * 7},
                   {0, 0, 0});
        });
        compare("another view");
    }
    both([&](World& w) {
        for (std::size_t n = 500; n < 520; ++n) {
            Transform& t = w.registry.get<Transform>(nth(w, n));
            t.position.y += 1;
        }
    });
    CHECK(compare("20 things move") == 1200);  // their places stay empty
    both([&](World& w) {
        w.registry.view<Transform, PreviousTransform>().each([](Transform& t, PreviousTransform& p) { p.value = t; });
        for (int i = 0; i < 40; ++i)
            w.registry.destroy(nth(w, 300));
        w.registry.get<MeshRenderer>(nth(w, 100)).color = {255, 0, 0, 255};
        w.registry.get<MeshRenderer>(nth(w, 101)).visible = false;
        w.registry.get<MeshRenderer>(nth(w, 102)).cast_shadows = false;
    });
    compare("some are gone or changed");
    both([](World& w) {
        w.materials["m0"] = [] { return Result<MaterialData>(make_material({255, 255, 0}, 0, 0.5f)); };
        w.assets.reload(AssetId("m0"));
        w.assets.wait_all();
    });
    compare("a new material");
    CHECK(compare("and back on the graphics card") >= 1100);
    both([&](World& w) {
        w.registry.view<MeshRenderer>().each([](MeshRenderer& m) { m.draw_distance = 14; });
        w.look({5, 6, 12}, {0, 0, 0});
    });
    compare("a shorter distance");
    both([](World& w) { w.draw(35); });
    CHECK(compare("later") > 1000);
    both([&](World& w) { w.look({5, 6, 4}, {0, 0, -4}); });
    compare("moving with a distance");
    both([](World& w) {
        const Entity group = w.add({0, 0.5f, 0});
        const std::vector<Entity> all = w.registry.view<MeshRenderer>().entities();
        for (std::size_t n = 0; n < 200; ++n)
            must(w.registry.set_parent(all[n], group));
        w.registry.view<Transform>().each([](Transform& t) {
            if (t.scale.x < 1) t.scale.x = -t.scale.x;
        });
        w.registry.view<Transform, PreviousTransform>().each([](Transform& t, PreviousTransform& p) { p.value = t; });
    });
    compare("mirrored, and with a parent");
    both([](World& w) { w.draw(125); });
    CHECK(compare("later again") > 1000);
    both([](World& w) { w.registry.clear(); });
    CHECK(compare("nothing is left") == 0);
}

TEST_CASE("speed with 100,000 objects" * doctest::skip()) {
    gpu::Device* d = device();
    if (!d) return;
    for (const bool on_card : {false, true}) {
        RenderSettings3D settings = plain_settings();
        settings.gpu_culling = on_card;
        World world(*d, 320, 180, settings);
        build_field(world, 100000);
        MESSAGE("on the graphics card: ", on_card);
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
        world.finished().save(on_card ? "field_card.png" : "field.png");
    }
}

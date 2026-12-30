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

// A meadow as one entity: a model whose mesh stands at many places, with another one for the distance.
ModelData meadow(int count, bool simple) {
    ModelData model;
    model.meshes = {shape_mesh(simple ? MeshShape::Box : MeshShape::Cylinder)};
    model.meshes[0].parts[0].material = 0;
    model.nodes = {{.name = "plants", .parent = -1, .local = {}, .mesh = 0, .skin = -1}};
    const int side = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count))));
    for (int i = 0; i < count; ++i) {
        const Vec3 place{static_cast<float>(i % side - side / 2) + 0.3f * std::sin(static_cast<float>(i) * 7.1f), 0.2f,
                         static_cast<float>(i / side - side / 2) + 0.3f * std::cos(static_cast<float>(i) * 3.3f)};
        const float size = 0.25f + 0.1f * std::sin(static_cast<float>(i) * 1.9f);
        const Mat4 m =
            Mat4::trs(place, Quat::from_euler({0, static_cast<float>(i * 71 % 360), 0}), {size, size * 2, size});
        model.nodes[0].instances.push_back(m);
        model.bounds.include(transform(m, model.meshes[0].bounds));
    }
    MaterialData material = make_material(simple ? Color{60, 90, 200} : Color{70, 160, 60}, 0, 0.9f);
    if (!simple) {
        material.wind = WindKind::Grass;
        material.wind_height = 0.5f;
    }
    model.materials = {material};
    return model;
}

TEST_CASE("many places of one model: the same picture from the processor and from the graphics card") {
    gpu::Device* d = device();
    if (!d) return;
    std::array<std::unique_ptr<World>, 2> worlds;
    for (std::size_t w = 0; w < 2; ++w) {
        RenderSettings3D settings = plain_settings();
        settings.gpu_culling = w == 1;
        settings.lod_pixels = 0;
        worlds[w] = std::make_unique<World>(*d, 240, 135, settings);
        World& world = *worlds[w];
        world.model("near", [] { return Result<ModelData>(meadow(2500, false)); });
        world.model("far", [] { return Result<ModelData>(meadow(2500, true)); });
        world.open_assets();
        for (const char* id : {"near", "far"})
            world.assets.load_now<ModelData>(AssetId(id));
        MeshRenderer mesh = model_renderer("near");
        mesh.lod_models = {AssetId("far")};
        mesh.lod_distances = {12, 0, 0};
        mesh.draw_distance = 30;
        mesh.fade_distance = 6;
        world.registry.add(world.add({}), mesh);
        world.shape(MeshShape::Plane, {}, {600, 1, 600});
        world.registry.add(world.add({}, {-50, 30, 0}), DirectionalLight{});
        world.registry.add(world.registry.create(), Weather{.wind_speed = 5});
        for (int i = 0; i < 30; ++i)
            world.renderer->step(world.registry, 1.0f / 60);
    }
    for (int i = 0; i < 5; ++i) {
        CAPTURE(i);
        for (const auto& world : worlds) {
            const float t = static_cast<float>(i);
            world->look({t * 2, 2.5f + t, 22 - t * 4}, {0, 0, -2 * t});
            world->draw();
        }
        const Picture a = worlds[0]->lit(), b = worlds[1]->lit();
        CHECK(difference(a, b) < 1e-4f);
        int blue = 0, green = 0;
        for (int n = 0; n < a.width * a.height; ++n) {
            const Vec3 c = a.at(n % a.width, n / a.width);
            blue += c.z > 1.5f * c.y && c.z > 0.01f;
            green += c.y > 1.5f * c.z && c.y > 0.01f;
        }
        CHECK(blue > 100);  // far away
        CHECK(green > 100);
        // One draw call for each model and pass, not one for each plant.
        CHECK(worlds[0]->renderer->stats().draw_calls < 60);
        CHECK(worlds[0]->renderer->stats().gpu_objects == 0);
        CHECK(worlds[1]->renderer->stats().gpu_objects == (i == 0 ? 0 : 5000));
    }
}

TEST_CASE("still_shadows: kept shadows of still things give the same picture with less work") {
    gpu::Device* d = device();
    if (!d) return;
    bool on_card = false;
    SUBCASE("chosen by the processor") {}
    SUBCASE("chosen by the graphics card") { on_card = true; }
    // Two worlds with the same history; only one keeps shadows.
    std::array<std::unique_ptr<World>, 2> worlds;
    std::array<Entity, 2> balls, boxes, wheels;  // the wheels never stand still
    for (std::size_t w = 0; w < 2; ++w) {
        RenderSettings3D settings = plain_settings();
        settings.gpu_culling = on_card;
        settings.lod_pixels = 0;
        settings.still_shadows = w == 1 ? 1.0f : 0.0f;
        worlds[w] = std::make_unique<World>(*d, 160, 90, settings);
        World& world = *worlds[w];
        world.material("cloth", [] {
            MaterialData m = make_material({150, 40, 30, 255}, 0, 0.8f);
            m.wind = WindKind::Cloth;
            return Result<MaterialData>(m);
        });
        build_field(world, 300);  // enough equal ones for the lists of the graphics card
        balls[w] = world.shape(MeshShape::Sphere, {0, 1.5f, 8});
        boxes[w] = world.shape(MeshShape::Box, {2, 1.5f, 8});
        wheels[w] = world.shape(MeshShape::Cylinder, {4, 1.5f, 8});
        // Cloth swings far in the wind: its shadow must not stand still.
        settings.wind_shadows = false;
        world.renderer->set_settings(settings);
        world.registry.add(world.registry.create(), Weather{.wind_speed = 9});
        world.assets.load_now<MaterialData>(AssetId("cloth"));
        world.shape(MeshShape::Box, {-2, 2, 9}, {1.5f, 1.5f, 0.1f}, "cloth");
        world.look({0, 4, 22}, {0, 0, 0});
    }
    const auto both = [&](const auto& change) {
        for (std::size_t w = 0; w < 2; ++w)
            change(*worlds[w], w);
    };
    // Triangles, or draw calls where the graphics card alone knows the triangles.
    std::array<std::uint64_t, 2> work{};
    float largest = 0;
    const auto put = [](World& world, Entity e, Vec3 position) {
        world.registry.get<Transform>(e).position = position;
        world.registry.get<PreviousTransform>(e).value.position = position;
    };
    int picture = 0;
    const auto run = [&](int pictures, const auto& change) {
        for (int i = 0; i < pictures; ++i, ++picture) {
            both([&](World& world, std::size_t w) {
                change(world, w, static_cast<float>(i) * 0.05f);
                put(world, wheels[w], {4 + static_cast<float>(picture) * 0.01f, 1.5f, 8});
                world.renderer->step(world.registry, 1.0f / 60);
                world.draw();
                const RenderStats3D& stats = world.renderer->stats();
                work[w] += on_card ? static_cast<std::uint64_t>(stats.draw_calls) : stats.triangles;
            });
            largest = std::max(largest, difference(worlds[0]->lit(), worlds[1]->lit()));
        }
    };
    const auto rolls = [&](World& world, std::size_t w, float t) { put(world, balls[w], {t, 1.5f, 8}); };
    run(20, rolls);
    CHECK(largest == 0);
    work = {};
    run(20, rolls);  // now everything else is known to stand still
    MESSAGE("work in 20 pictures: ", work[0], ", with kept shadows ", work[1]);
    CHECK(work[1] < work[0] * 3 / 4);
    CHECK(largest == 0);
    run(15, [](World&, std::size_t, float) {});  // the ball becomes a still thing
    CHECK(largest == 0);
    run(3, [&](World& world, std::size_t w, float t) { put(world, boxes[w], {2, 1.5f + t, 8}); });  // and one starts
    CHECK(largest == 0);
    run(15, [&](World& world, std::size_t w, float t) {  // the camera travels, first within the metre
        world.look({t * 3, 4, 22}, {t * 3, 0, 0});
        put(world, balls[w], {t, 1.5f, 8});
    });
    CHECK(largest == 0);
    both([&](World& world, std::size_t w) { world.registry.destroy(boxes[w]); });
    run(3, rolls);
    CHECK(largest == 0);
    both([&](World& world, std::size_t) {  // new maps
        RenderSettings3D settings = world.renderer->settings();
        settings.shadow_size /= 2;
        world.renderer->set_settings(settings);
    });
    run(4, rolls);
    CHECK(largest == 0);
    RenderSettings3D settings = worlds[1]->renderer->settings();
    settings.still_shadows = 0;
    worlds[1]->renderer->set_settings(settings);
    run(3, rolls);
    settings.still_shadows = 1;
    worlds[1]->renderer->set_settings(settings);
    run(4, rolls);
    CHECK(largest == 0);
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

// Very many equal things: 100,000 objects in a wide field.
#include <chrono>
#include <cmath>
#include <format>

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
        if (difference(a, b) >= 1e-4f) {
            a.save(std::format("many_places_{}_processor.png", i));
            b.save(std::format("many_places_{}_card.png", i));
        }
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

namespace {

// Two worlds with the same history, in which something always moves; only the second one keeps shadows.
struct Twins {
    // `kept`: whether the second one keeps shadows.
    Twins(gpu::Device& device, bool with_card, bool kept = true) : on_card(with_card) {
        for (std::size_t w = 0; w < 2; ++w) {
            RenderSettings3D settings = plain_settings();
            settings.gpu_culling = on_card;
            settings.lod_pixels = 0;
            settings.wind_shadows = false;
            settings.still_shadows = w == 1 && kept ? 1.0f : 0.0f;
            worlds[w] = std::make_unique<World>(device, 160, 90, settings);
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
            world.registry.add(world.registry.create(), Weather{.wind_speed = 9});
            world.assets.load_now<MaterialData>(AssetId("cloth"));
            world.shape(MeshShape::Box, {-2, 2, 9}, {1.5f, 1.5f, 0.1f}, "cloth");
            world.look({0, 4, 22}, {0, 0, 0});
        }
    }

    template <class F> void both(const F& change) {
        for (std::size_t w = 0; w < 2; ++w)
            change(*worlds[w], w);
    }
    static void put(World& world, Entity e, Transform t) {
        world.registry.get<Transform>(e) = t;
        world.registry.get<PreviousTransform>(e).value = t;
    }
    // How much one colour of one pixel may differ. Nothing, if the processor makes the lists. The graphics card writes
    // its lists with many threads at once, so equal things come in another order each time. Some cards then round a
    // pixel in another way, also without kept shadows: seen on Apple's, one pixel of 14,400 by 0.0005. Allowed is half
    // of the smallest step that a screen shows. Real faults: 0.16 for cloth whose shadow stands still, 0.7 for shadows
    // that are never drawn again.
    float allowed() const { return on_card ? 0.5f / 255 : 0.0f; }
    // `change` gets 0, 0.05, 0.1 and so on. Gives the largest difference of any pixel between the two.
    template <class F> float run(int pictures, const F& change) {
        float largest = 0;
        for (int i = 0; i < pictures; ++i, ++picture) {
            both([&](World& world, std::size_t w) {
                change(world, w, static_cast<float>(i) * 0.05f);
                put(world, wheels[w], {{4 + static_cast<float>(picture) * 0.01f, 1.5f, 8}, {}, {1, 1, 1}});
                world.renderer->step(world.registry, 1.0f / 60);
                world.draw();
                const RenderStats3D& stats = world.renderer->stats();
                // Only the graphics card knows its triangles.
                work[w] += on_card ? static_cast<std::uint64_t>(stats.draw_calls) : stats.triangles;
            });
            const Picture a = worlds[0]->lit(), b = worlds[1]->lit();
            float off = 0;
            for (std::size_t n = 0; n < a.pixels.size(); ++n) {
                for (std::size_t c = 0; c < 3; ++c)
                    off = std::max(off, std::abs(a.pixels[n][c] - b.pixels[n][c]));
            }
            different += off > 0;
            if (off > 0 && largest == 0) where(a, b);
            largest = std::max(largest, off);
        }
        return largest;
    }
    float run(int pictures) {
        return run(pictures, [](World&, std::size_t, float) {});
    }
    // Says what is different, for the machines that nobody can look at.
    void where(const Picture& a, const Picture& b) const {
        int count = 0;
        for (int y = 0; y < a.height; ++y) {
            for (int x = 0; x < a.width; ++x) {
                const Vec3 p = a.at(x, y), q = b.at(x, y);
                if (length(p - q) == 0 || ++count > 3) continue;
                MESSAGE("picture ", picture, ", pixel ", x, " ", y, ": ", p.x, " ", p.y, " ", p.z, " and ", q.x, " ",
                        q.y, " ", q.z);
            }
        }
        MESSAGE("picture ", picture, ": ", count, " pixels differ");
    }
    // Draws until everything else is known to stand still, and says whether that saves work now.
    bool saves() {
        CHECK(run(14) <= allowed());
        work = {};
        CHECK(run(4) <= allowed());
        MESSAGE("work ", work[0], ", with kept shadows ", work[1]);
        return work[1] < work[0] * 4 / 5;
    }

    bool on_card;
    std::array<std::unique_ptr<World>, 2> worlds;
    std::array<Entity, 2> balls, boxes, wheels;
    std::array<std::uint64_t, 2> work{};
    int picture = 0;
    int different = 0;  // so many pictures were not exactly equal
};

}  // namespace

TEST_CASE("the same scene twice gives the same picture twice") {
    gpu::Device* d = device();
    if (!d) return;
    bool on_card = false;
    SUBCASE("chosen by the processor") {}
    SUBCASE("chosen by the graphics card") { on_card = true; }
    Twins twins(*d, on_card, false);
    CHECK(twins.run(60) <= twins.allowed());
    MESSAGE(twins.different, " of 60 pictures differ");
}

TEST_CASE("still_shadows: kept shadows of still things give the same picture with less work") {
    gpu::Device* d = device();
    if (!d) return;
    bool on_card = false;
    SUBCASE("chosen by the processor") {}
    SUBCASE("chosen by the graphics card") { on_card = true; }
    Twins twins(*d, on_card);
    const auto rolls = [&](World& world, std::size_t w, float t) {
        Twins::put(world, twins.balls[w], {{t, 1.5f, 8}, {}, {1, 1, 1}});
    };
    CHECK(twins.run(6) <= twins.allowed());
    CHECK(twins.saves());
    CHECK(twins.run(12, rolls) <= twins.allowed());  // starts to move
    CHECK(twins.saves());  // and is a still thing again
    CHECK(twins.run(12, [&](World& world, std::size_t w, float t) {  // the camera travels, first within the metre
        world.look({t * 4, 4, 22}, {t * 4, 0, 0});
        rolls(world, w, t);
    }) <= twins.allowed());
    twins.both([&](World& world, std::size_t w) { world.registry.destroy(twins.boxes[w]); });
    CHECK(twins.run(3) <= twins.allowed());
    twins.both(
        [&](World& world, std::size_t w) { twins.boxes[w] = world.shape(MeshShape::Box, {1, 2.5f, 9}, {2, 1, 1}); });
    CHECK(twins.run(3) <= twins.allowed());
    CHECK(twins.saves());
    // A door that opens, stays open for a moment and closes.
    const auto door = [&](float degrees) {
        return [&twins, degrees](World& world, std::size_t w, float t) {
            Twins::put(world, twins.boxes[w], {{1, 2.5f, 9}, {0, std::abs(degrees - t * 200), 0}, {2, 1, 1}});
        };
    };
    CHECK(twins.run(9, door(0)) <= twins.allowed());
    CHECK(twins.run(5) <= twins.allowed());
    CHECK(twins.run(9, door(80)) <= twins.allowed());
}

TEST_CASE("still_shadows: with other lights, another scene and other settings") {
    gpu::Device* d = device();
    if (!d) return;
    bool on_card = false;
    SUBCASE("chosen by the processor") {}
    SUBCASE("chosen by the graphics card") { on_card = true; }
    Twins twins(*d, on_card);
    // Lamps with shadows: one walks, one stands.
    std::array<Entity, 2> lamps;
    twins.both([&](World& world, std::size_t w) {
        const SpotLight spot{
            .color = {}, .intensity = 60, .range = 9, .inner_angle = 30, .outer_angle = 40, .cast_shadows = true};
        lamps[w] = world.add({0, 5, 8}, {-90, 0, 0});
        world.registry.add(lamps[w], spot);
        world.registry.add(world.add({3, 5, 9}, {-90, 0, 0}), spot);
    });
    const auto walks = [&](World& world, std::size_t w, float t) {
        Twins::put(world, lamps[w], {{t, 5, 8}, {-90, 0, 0}, {1, 1, 1}});
    };
    CHECK(twins.run(6, walks) <= twins.allowed());
    CHECK(twins.saves());
    CHECK(twins.run(6, walks) <= twins.allowed());

    // The sun goes on, and stops.
    CHECK(twins.run(6, [](World& world, std::size_t, float t) {
        world.registry.view<DirectionalLight, Transform>().each(
            [t](DirectionalLight&, Transform& at) { at.rotation = {-50 - t * 20, 30, 0}; });
        world.registry.view<DirectionalLight, PreviousTransform>().each(
            [t](DirectionalLight&, PreviousTransform& at) { at.value.rotation = {-50 - t * 20, 30, 0}; });
    }) <= twins.allowed());
    CHECK(twins.saves());

    // Other settings while something stands in the kept maps.
    const auto set = [&](const auto& change) {
        twins.both([&](World& world, std::size_t w) {
            RenderSettings3D settings = world.renderer->settings();
            change(settings, w);
            world.renderer->set_settings(settings);
        });
    };
    set([](RenderSettings3D& s, std::size_t) {
        s.shadow_size = 512;
        s.shadow_cascades = 2;
        s.shadow_distance = 30;
    });
    CHECK(twins.run(3) <= twins.allowed());
    CHECK(twins.saves());
    set([](RenderSettings3D& s, std::size_t) { s.shadow_size = 0; });
    CHECK(twins.run(2) <= twins.allowed());
    set([](RenderSettings3D& s, std::size_t) {
        s.shadow_size = 1024;
        s.shadow_cascades = 4;
    });
    CHECK(twins.run(3) <= twins.allowed());
    set([](RenderSettings3D& s, std::size_t w) { s.still_shadows = w == 1 ? 0.0f : 1.0f; });  // the other one now
    CHECK(twins.run(5) <= twins.allowed());
    set([](RenderSettings3D& s, std::size_t w) { s.still_shadows = w == 1 ? 1.0f : 0.0f; });
    CHECK(twins.run(3) <= twins.allowed());

    // Another scene at the same place: most things are gone, and others stand elsewhere.
    twins.both([&](World& world, std::size_t w) {
        std::vector<Entity> gone;
        world.registry.view<MeshRenderer>().each([&](Entity e, MeshRenderer&) { gone.push_back(e); });
        for (const Entity e : gone)
            world.registry.destroy(e);
        world.renderer->reset();
        world.shape(MeshShape::Plane, {}, {600, 1, 600});
        for (int i = 0; i < 40; ++i)
            world.shape(MeshShape::Box, {static_cast<float>(i % 8) * 2 - 7, 1, static_cast<float>(i / 8) * 2 + 2},
                        {0.8f, 2, 0.8f}, "m1");
        twins.wheels[w] = world.shape(MeshShape::Cylinder, {4, 1.5f, 8});
    });
    CHECK(twins.run(3) <= twins.allowed());
    CHECK(twins.saves());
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

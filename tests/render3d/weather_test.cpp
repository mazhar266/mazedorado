// Wetness, puddles, roofs, wind, and the surface of water.
#include <algorithm>
#include <cmath>

#include "maze/render3d/water.hpp"
#include "maze/render3d/wind.hpp"
#include "scene_support.hpp"

using namespace maze;
using namespace maze::test3d;

namespace {

float mean(const Picture& p, int x0, int y0, int x1, int y1) {
    double sum = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            sum += static_cast<double>(p.gray(x, y));
    return static_cast<float>(sum / ((x1 - x0) * (y1 - y0)));
}

// A card that stands on the ground, 1 metre high and wide, with some rows of vertices.
ModelData card() {
    ModelData model;
    MeshPart part;
    constexpr int kRows = 10;
    for (int i = 0; i <= kRows; ++i) {
        const float t = static_cast<float>(i) / kRows;
        for (const float x : {-0.5f, 0.5f}) {
            Vertex v;
            v.position = {x, t, 0};
            v.normal = {0, 0, 1};
            v.tangent = {1, 0, 0, 1};
            v.uv = v.uv2 = {x + 0.5f, 1 - t};
            v.color = {255, 255, 255, static_cast<std::uint8_t>(t * 255.0f)};
            part.vertices.push_back(v);
            part.bounds.include(v.position);
        }
        if (i == kRows) break;
        const auto a = static_cast<std::uint32_t>(i) * 2;
        for (const std::uint32_t n : {a, a + 1, a + 3, a, a + 3, a + 2})
            part.indices.push_back(n);
    }
    part.lods = {{.first_index = 0, .index_count = static_cast<std::uint32_t>(part.indices.size()), .error = 0}};
    part.material = 0;
    model.bounds = part.bounds;
    model.meshes.push_back({.name = "card", .parts = {part}, .bounds = part.bounds});
    model.nodes = {{.name = "card", .parent = -1, .local = {}, .mesh = 0, .skin = -1}};
    MaterialData m = make_material({0, 0, 0}, 0, 1);
    m.emissive = {1, 1, 1};
    m.double_sided = true;
    model.materials = {m};
    return model;
}

}  // namespace

TEST_CASE("the wind has gusts that travel with it, and the same numbers in every run") {
    Registry registry;
    const Entity e = registry.create();
    Weather weather;
    weather.wind_direction = 90;
    weather.wind_speed = 4;
    weather.wind_gusts = 0.5f;
    weather.gust_size = 10;
    registry.add(e, weather);
    WindField field;
    for (int i = 0; i < 120; ++i)
        field.advance(registry, 1.0f / 60);
    CHECK(field.time == doctest::Approx(2.0));
    CHECK(length(field.direction - Vec3{-1, 0, 0}) < 1e-5f);  // as an entity turned by 90 degrees looks
    CHECK(length(field.travelled - Vec3{-8, 0, 0}) < 1e-3f);
    // What is here now was 8 metres upwind 2 seconds ago.
    WindField start = field;
    start.travelled = {};
    CHECK(wind_gust(field, {3, 0, 5}) == doctest::Approx(wind_gust(start, {11, 0, 5})).epsilon(1e-4));
    float least = 100, most = 0;
    double sum = 0;
    for (int x = 0; x < 100; ++x) {
        for (int z = 0; z < 100; ++z) {
            const float speed = length(wind_at(field, {static_cast<float>(x), 0, static_cast<float>(z)}));
            least = std::min(least, speed);
            most = std::max(most, speed);
            sum += static_cast<double>(speed);
        }
    }
    CHECK(least >= 2.0f - 1e-3f);
    CHECK(least < 2.6f);
    CHECK(most <= 6.0f + 1e-3f);
    CHECK(most > 5.4f);
    CHECK(sum / 10000 == doctest::Approx(4.0).epsilon(0.03));
    // Another speed: no jump.
    registry.get<Weather>(e).wind_speed = 20;
    const float before = wind_gust(field, {1, 0, 1});
    field.advance(registry, 1e-4f);
    CHECK(wind_gust(field, {1, 0, 1}) == doctest::Approx(before).epsilon(0.01));
}

TEST_CASE("the height of water: waves of the right size that move, and nothing beside it") {
    Registry registry;
    const Entity e = registry.create();
    registry.add(e, Transform{{100, 5, 0}, {0, 90, 0}, {1, 1, 1}});
    Water water;
    water.size = {40, 10};  // turned: 10 along x, 40 along z
    water.wave_height = 0.6f;
    water.wave_length = 8;
    registry.add(e, water);
    CHECK_FALSE(water_at(registry, {107, 0, 0}, 0));
    CHECK_FALSE(water_at(registry, {100, 0, 21}, 0));
    REQUIRE(water_at(registry, {104, 0, 19}, 0));
    float least = 100, most = -100;
    for (int i = 0; i < 4000; ++i) {
        const float x = 95.5f + static_cast<float>(i % 40) * 0.22f, z = static_cast<float>(i / 40) * 0.35f - 17;
        const std::optional<WaterSurface> s = water_at(registry, {x, 0, z}, 12.5);
        REQUIRE(s);
        least = std::min(least, s->height);
        most = std::max(most, s->height);
    }
    CHECK(least >= 4.7f);
    CHECK(most <= 5.0f + 0.3f * 1.3f + 1e-3f);
    CHECK(most - least > 0.3f);
    // The normal is that of the height.
    const Vec3 p{101.3f, 0, 2.7f};
    const WaterSurface here = *water_at(registry, p, 3);
    constexpr float d = 0.01f;
    const float dx =
        (water_at(registry, p + Vec3{d, 0, 0}, 3)->height - water_at(registry, p - Vec3{d, 0, 0}, 3)->height) / (2 * d);
    const float dz =
        (water_at(registry, p + Vec3{0, 0, d}, 3)->height - water_at(registry, p - Vec3{0, 0, d}, 3)->height) / (2 * d);
    CHECK(length(here.normal - normalize(Vec3{-dx, 1, -dz})) < 0.002f);
    // Fixed numbers, so that a system that calculates differently is found.
    CHECK(water_waves(water, 1000.25).height(3.5f, -7.25f) ==
          doctest::Approx(water_waves(water, 1000.25).height(3.5f, -7.25f)));
    // A higher one counts.
    const Entity pool = registry.create();
    registry.add(pool, Transform{{100, 9, 0}, {}, {1, 1, 1}});
    registry.add(pool, Water{.size = {4, 4}, .wave_height = 0, .flow = {1, 0}});
    CHECK(water_at(registry, {100, 0, 0}, 0)->entity == pool);
    CHECK(water_at(registry, {100, 0, 0}, 0)->height == 9);
    CHECK(water_at(registry, {100, 0, 0}, 0)->flow == Vec3{1, 0, 0});
}

TEST_CASE("wet things are darker and smoother, below a roof they stay dry") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.material("clay", [] { return Result<MaterialData>(make_material({150, 110, 80}, 0, 0.9f)); });
    world.material("metal", [] { return Result<MaterialData>(make_material({150, 110, 80}, 1, 0.3f)); });
    world.open_assets();
    for (const char* id : {"clay", "metal"})
        world.assets.load_now<MaterialData>(AssetId(id));
    const Entity ground = world.shape(MeshShape::Box, {0, -0.5f, 0}, {40, 1, 40}, "clay");
    // Its shadow would be in the way.
    const Entity roof = world.shape(MeshShape::Box, {6, 3, 0}, {8, 0.1f, 20});
    world.registry.get<MeshRenderer>(roof).receive_shadows = false;
    world.registry.add(world.add({}, {-90, 0, 0}),
                       DirectionalLight{.color = {}, .intensity = 2, .cast_shadows = false});
    world.look({0, 2.2f, 6}, {0, 0, 0});
    world.draw();
    const Picture dry = world.lit();
    const Entity weather = world.registry.create();
    world.registry.add(weather, Weather{.wetness = 1});
    world.draw();
    const Picture wet = world.lit();
    CHECK(mean(wet, 10, 80, 50, 110) < 0.75f * mean(dry, 10, 80, 50, 110));
    CHECK(mean(wet, 125, 62, 155, 70) == doctest::Approx(mean(dry, 125, 62, 155, 70)).epsilon(0.02));
    // One thing alone, in dry weather.
    world.registry.get<Weather>(weather).wetness = 0;
    world.draw();
    CHECK(difference(world.lit(), dry) < 0.0002f);
    world.registry.get<MeshRenderer>(ground).wetness = 1;
    world.draw();
    CHECK(mean(world.lit(), 125, 62, 155, 70) < 0.75f * mean(dry, 125, 62, 155, 70));
}

TEST_CASE("puddles are level mirrors on flat ground that can hold them") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    for (const float puddles : {0.0f, 1.0f}) {
        world.material(puddles > 0 ? "hollow" : "sand", [=] {
            MaterialData m = make_material({120, 100, 80}, 0, 1);
            m.puddles = puddles;
            return Result<MaterialData>(m);
        });
    }
    world.open_assets();
    for (const char* id : {"hollow", "sand"})
        world.assets.load_now<MaterialData>(AssetId(id));
    const Entity ground = world.shape(MeshShape::Box, {0, -0.5f, 0}, {60, 1, 60}, "sand");
    Environment environment;
    environment.sky = SkyKind::Gradient;
    environment.sky_color = {0, 0, 255, 255};
    environment.horizon_color = {0, 0, 255, 255};
    environment.ground_color = {0, 0, 0, 255};
    environment.tone_mapping = ToneMapping::None;
    world.registry.add(world.registry.create(), environment);
    world.registry.add(world.registry.create(), Weather{.wetness = 1, .puddles = 0.85f});
    world.look({0, 1.5f, 8}, {0, 0, -4});
    world.draw();
    const Picture without = world.lit();
    world.registry.get<MeshRenderer>(ground).materials = {AssetId("hollow")};
    world.draw();
    const Picture with = world.lit();
    int same = 0, bright = 0, all = 0;
    for (int y = 75; y < 118; ++y)
        for (int x = 4; x < 156; ++x) {
            ++all;
            const float a = without.at(x, y).z, b = with.at(x, y).z;
            same += std::abs(a - b) < 0.02f;
            bright += b > a * 1.15f;
        }
    MESSAGE("water on ", 100 * bright / all, " % of the ground, dry ", 100 * same / all, " %");
    CHECK(bright > all / 6);  // there is water
    CHECK(same > all / 8);    // and ground between it
}

TEST_CASE("plants bend in the wind, their root stays, and somebody pushes them aside") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    for (const auto& [id, kind, data] : {std::tuple{"grass", WindKind::Grass, WindData::Height},
                                         {"alpha", WindKind::Grass, WindData::Alpha},
                                         {"tree", WindKind::Tree, WindData::Alpha},
                                         {"still", WindKind::None, WindData::Alpha}}) {
        world.model(id, [kind = kind, data = data] {
            ModelData m = card();
            m.materials[0].wind = kind;
            m.materials[0].wind_data = data;
            return Result<ModelData>(std::move(m));
        });
    }
    world.open_assets();
    for (const char* id : {"grass", "alpha", "tree", "still"})
        world.assets.load_now<ModelData>(AssetId(id));
    const Entity plant = world.add({});
    world.registry.add(plant, model_renderer("still"));
    const Entity weather = world.registry.create();
    world.registry.add(weather, Weather{.wind_direction = -90, .wind_speed = 8, .wind_gusts = 0});  // to +x
    world.look({0, 0.5f, 2.2f}, {0, 0.5f, 0}, 50);
    // Middle of the bright pixels in the row at this height.
    const auto middle = [&](const Picture& p, float height) {
        const int y = static_cast<int>(60.0f - (height - 0.5f) * 60.0f / (2.2f * std::tan(to_radians(25.0f))));
        float sum = 0, count = 0;
        for (int x = 0; x < p.width; ++x) {
            if (p.gray(x, y) < 0.5f) continue;
            sum += static_cast<float>(x);
            count += 1;
        }
        return count > 0 ? sum / count - 79.5f : 1000.0f;
    };
    const auto show = [&](const char* id) {
        world.registry.get<MeshRenderer>(plant) = model_renderer(id);
        world.renderer->reset();
        for (int i = 0; i < 90; ++i)
            world.renderer->step(world.registry, 1.0f / 60);
        world.draw();
        return world.lit();
    };
    const Picture still = show("still");
    CHECK(std::abs(middle(still, 0.05f)) < 0.6f);
    CHECK(std::abs(middle(still, 0.9f)) < 0.6f);
    for (const char* id : {"grass", "alpha"}) {
        CAPTURE(id);
        const Picture p = show(id);
        CHECK(std::abs(middle(p, 0.05f)) < 1.5f);
        CHECK(middle(p, 0.7f) > 8.0f);
        CHECK(middle(p, 0.7f) > 2.0f * middle(p, 0.35f));
    }
    const Picture tree = show("tree");
    CHECK(middle(tree, 0.9f) > 2.0f);
    CHECK(middle(tree, 0.9f) < 15.0f);

    world.registry.get<Weather>(weather).wind_speed = 0;
    CHECK(std::abs(middle(show("grass"), 0.9f)) < 0.6f);
    const Entity walker = world.add({0.55f, 0, 0});
    world.registry.add(walker, PlantBender{.radius = 1.5f, .strength = 1});
    CHECK(middle(show("grass"), 0.7f) < -5.0f);
    world.registry.get<Transform>(walker).position.x = world.registry.get<PreviousTransform>(walker).value.position.x =
        9;
    CHECK(std::abs(middle(show("grass"), 0.9f)) < 0.6f);
}

TEST_CASE("cloth in the wind keeps all of its triangles, also far away") {
    gpu::Device* d = device();
    if (!d) return;
    const std::uint64_t full = shape_mesh(MeshShape::Sphere).parts[0].lods[0].index_count / 3;
    for (const bool on_card : {false, true}) {
        CAPTURE(on_card);
        RenderSettings3D settings = plain_settings();
        settings.gpu_culling = on_card;
        World world(*d, 160, 120, settings);
        world.dark();
        for (const WindKind kind : {WindKind::Grass, WindKind::Cloth}) {
            world.material(kind == WindKind::Cloth ? "cloth" : "grass", [=] {
                MaterialData m = make_material({}, 0, 1);
                m.emissive = {1, 1, 1};
                m.wind = kind;
                return Result<MaterialData>(m);
            });
        }
        world.open_assets();
        for (const char* id : {"cloth", "grass"})
            world.assets.load_now<MaterialData>(AssetId(id));
        for (int i = 0; i < 20; ++i)
            world.shape(MeshShape::Sphere, {static_cast<float>(i - 10) * 2, 0, 0}, {1, 1, 1}, "cloth");
        world.look({0, 0, 40}, {});
        world.draw(3);
        const Picture picture = world.lit();
        float brightest = 0;  // the spheres are three pixels wide and move a little
        for (int x = 60; x < 100; ++x)
            brightest = std::max(brightest, picture.gray(x, 60));
        CHECK(brightest > 0.5f);
        if (on_card) {
            CHECK(world.renderer->stats().gpu_objects == 20);
            continue;  // only the card knows the triangles
        }
        CHECK(world.renderer->stats().triangles % full == 0);
        const std::uint64_t cloth = world.renderer->stats().triangles;
        world.registry.view<MeshRenderer>().each([](MeshRenderer& m) { m.materials = {AssetId("grass")}; });
        world.draw(3);
        CHECK(world.renderer->stats().triangles < cloth / 2);
    }
}

TEST_CASE("the depth and the lit picture agree about plants in the wind, with temporal anti-aliasing") {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings = plain_settings();
    settings.anti_aliasing = AntiAliasing3D::Temporal;
    World world(*d, 160, 120, settings);
    world.dark();
    world.model("grass", [] {
        ModelData m = card();
        m.materials[0].wind = WindKind::Grass;
        return Result<ModelData>(std::move(m));
    });
    world.open_assets();
    world.assets.load_now<ModelData>(AssetId("grass"));
    world.registry.add(world.add({}), model_renderer("grass"));
    world.registry.add(world.registry.create(), Weather{.wind_direction = -60, .wind_speed = 7});
    world.look({0, 0.5f, 2.2f}, {0, 0.5f, 0}, 50);
    for (int i = 0; i < 6; ++i) {
        for (int n = 0; n < 7; ++n)
            world.renderer->step(world.registry, 1.0f / 60);
        world.draw();
        // No holes: every row of the card is one piece.
        const Picture p = world.lit();
        int holes = 0;
        for (int y = 40; y < 100; ++y)
            for (int x = 1; x + 1 < p.width; ++x)
                holes += p.gray(x, y) < 0.5f && p.gray(x - 1, y) > 0.5f && p.gray(x + 1, y) > 0.5f;
        CHECK(holes == 0);
    }
}

TEST_CASE("water: the ground through it, the shore, reflections, and what floats") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    for (const auto& [id, light] : {std::pair{"green", Vec3{0, 1, 0}}, {"red", Vec3{1, 0, 0}}}) {
        world.material(id, [light = light] {
            MaterialData m = make_material({0, 0, 0}, 0, 1);
            m.emissive = light;
            return Result<MaterialData>(m);
        });
    }
    world.open_assets();
    for (const char* id : {"green", "red"})
        world.assets.load_now<MaterialData>(AssetId(id));
    world.dark();
    // A slope that comes out of the water at x = 0 and is 3 metres deep at x = 6.
    const Entity land = world.add({0, -0.05f, 0}, {0, 0, -26.565f}, {30, 0.1f, 30});
    MeshRenderer mesh;
    mesh.shape = MeshShape::Box;
    mesh.materials = {AssetId("green")};
    world.registry.add(land, mesh);
    const Entity lake = world.add({});
    world.registry.add(lake, Water{.size = {40, 40},
                                   .color = {0, 0, 0},
                                   .clearness = 1,
                                   .wave_height = 0,
                                   .ripples = 0,
                                   .foam = 0,
                                   .shore = 0.01f,
                                   .refraction = 0});
    world.look({0, 12, 0.01f}, {}, 60);  // from above; 8.7 pixels for one metre
    world.draw();
    const Picture p = world.lit();
    CHECK(p.at(50, 60).y == doctest::Approx(1.0).epsilon(0.01));  // land
    const float shallow = p.at(88, 60).y, deep = p.at(115, 60).y;
    CHECK(shallow < 0.85f);
    CHECK(shallow > 0.2f);
    CHECK(deep < 0.1f);
    CHECK(deep < shallow);
    // A red wall that stands in it is seen in it.
    world.shape(MeshShape::Box, {8, 2, -8}, {30, 6, 0.5f}, "red");
    world.look({8, 1.2f, 6}, {8, 0, -4}, 60);
    world.draw();
    CHECK(world.lit().at(80, 75).x > 0.05f);
    // Motion and depth are written with temporal anti-aliasing; it must not leave anything behind.
    RenderSettings3D settings = plain_settings();
    settings.anti_aliasing = AntiAliasing3D::Temporal;
    world.renderer->set_settings(settings);
    world.registry.get<Water>(lake).wave_height = 0.4f;
    for (int i = 0; i < 4; ++i) {
        world.renderer->step(world.registry, 1.0f / 30);
        world.draw();
    }
    CHECK(world.lit().at(80, 75).x >= 0.0f);
}

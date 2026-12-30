// Small scenes that show what the effects are for, with the same camera without and with each of them, and numbers that
// the documentation uses. Only to look at: maze_test_render3d -tc="pictures:*,numbers:*" --no-skip. The size of the
// pictures comes from MAZE_DEMO_SIZE; the files are written to the working directory.
#include <cmath>
#include <cstdlib>
#include <format>

#include "scene_support.hpp"

using namespace maze;
using namespace maze::test3d;

namespace {

float random(int n, int k) {
    std::uint32_t h = static_cast<std::uint32_t>(n) * 374761393u + static_cast<std::uint32_t>(k) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 4095u) / 4095.0f;
}

ImageRef embed(ImageData image) {
    ImageRef ref;
    ref.embedded = std::make_shared<const ImageData>(std::move(image));
    return ref;
}

struct Show {
    World world;
    Environment environment, plain;
    Entity entity;
    View3D view;
    std::string name;
    int steps = 40;  // of the game, before the pictures

    Show(gpu::Device& d, std::string n, const RenderSettings3D& settings)
        : world(d, width(), width() * 9 / 16, settings), name(std::move(n)) {
        world.material("bark", [] { return Result<MaterialData>(make_material({96, 78, 60}, 0, 0.9f)); });
        world.material("earth", [] { return Result<MaterialData>(make_material({110, 100, 70}, 0, 0.95f)); });
        world.material("cloth", [] { return Result<MaterialData>(make_material({190, 60, 45}, 0, 0.8f)); });
        world.material("skin", [] { return Result<MaterialData>(make_material({150, 100, 75}, 0, 0.6f)); });
        world.material("wood", [] { return Result<MaterialData>(make_material({120, 90, 60}, 0, 0.8f)); });
        world.material("wall", [] {
            MaterialData m = make_material({255, 255, 255}, 0, 0.9f);
            m.base_color_image = embed(make_image(128, 128, ImageUsage::Color, [](int x, int y) {
                const bool gap = y % 32 < 2 || (x + (y / 32 % 2) * 32) % 64 < 2;
                const auto v = static_cast<std::uint8_t>(gap ? 70 : 150 + 40 * random(x / 64 + y / 32 * 7, 1));
                return Color{v, static_cast<std::uint8_t>(v * 0.7f), static_cast<std::uint8_t>(v * 0.55f)};
            }));
            m.uv_scale = {4, 2};
            return Result<MaterialData>(m);
        });
        world.material("wet", [] {
            MaterialData m = make_material({90, 85, 80}, 0, 1);
            m.metallic = 1;
            m.metallic_roughness_image = embed(make_image(256, 256, ImageUsage::Data, [](int x, int y) {
                // Puddles in a rougher floor.
                float n = 0;
                for (int i = 0; i < 9; ++i) {
                    float dx = std::abs(static_cast<float>(x) - random(i, 5) * 256);
                    float dy = std::abs(static_cast<float>(y) - random(i, 6) * 256);
                    dx = std::min(dx, 256 - dx);
                    dy = std::min(dy, 256 - dy);
                    n = std::max(n, 1.3f - std::sqrt(dx * dx + dy * dy) / (34 + 40 * random(i, 7)));
                }
                const float wet = std::clamp(n * 3, 0.0f, 1.0f);
                return Color{255, static_cast<std::uint8_t>(255 * (0.45f - 0.42f * wet)), 0};
            }));
            m.uv_scale = {5, 5};
            return Result<MaterialData>(m);
        });
        world.material("leaves", [] {
            MaterialData m = make_material({90, 130, 45}, 0, 0.7f);
            m.base_color_image = embed(make_image(128, 128, ImageUsage::Color, [](int x, int y) {
                float n = 0;
                for (int i = 0; i < 26; ++i) {
                    const float a = random(i, 2) * 6.3f;
                    const float dx = static_cast<float>(x) - 10 - random(i, 3) * 108;
                    const float dy = static_cast<float>(y) - 10 - random(i, 4) * 108;
                    const float u = dx * std::cos(a) + dy * std::sin(a), v = dy * std::cos(a) - dx * std::sin(a);
                    n = std::max(n, 1 - (u * u / 150 + v * v / 26));
                }
                return Color{255, 255, 255, static_cast<std::uint8_t>(std::clamp(n * 400, 0.0f, 255.0f))};
            }));
            m.alpha_mode = AlphaMode::Mask;
            m.double_sided = true;
            return Result<MaterialData>(m);
        });
        world.material("leaves_plain", [] { return Result<MaterialData>(make_material({90, 130, 45}, 0, 0.7f)); });
        world.material("lamp", [] {
            MaterialData m = make_material({0, 0, 0}, 0, 1);
            m.emissive = {14, 8, 3};
            return Result<MaterialData>(m);
        });
        world.open_assets();
        entity = world.registry.create();
    }
    static int width() {
        const char* wish = std::getenv("MAZE_DEMO_SIZE");
        return wish ? std::atoi(wish) : 960;
    }
    void person(Vec3 at, float turn) {
        world.shape(MeshShape::Capsule, at + Vec3{0, 1.05f, 0}, {0.5f, 0.36f, 0.34f}, "cloth");
        world.shape(MeshShape::Sphere, at + Vec3{0, 1.62f, 0}, {0.24f, 0.28f, 0.25f}, "skin");
        for (const float s : {-1.0f, 1.0f}) {
            const Vec3 side{std::cos(turn) * s, 0, std::sin(turn) * s};
            world.shape(MeshShape::Capsule, at + side * 0.1f + Vec3{0, 0.4f, 0}, {0.16f, 0.4f, 0.16f}, "skin");
            world.shape(MeshShape::Capsule, at + side * 0.3f + Vec3{0, 1.05f, 0}, {0.11f, 0.33f, 0.11f}, "skin");
        }
    }
    // The changes of `more` stay for the next picture, those of `only` do not.
    void save(const std::string& what, const std::function<void(Environment&, View3D&)>& change, int frames = 20) {
        change(environment, view);
        world.registry.add(entity, environment);
        world.view = view;
        world.renderer->reset_history();
        for (int i = 0; i < frames; ++i) {
            world.renderer->step(world.registry, 1.0f / 60);
            world.draw();
        }
        world.finished().save(name + "_" + what + ".png");
    }
};

void nothing(Environment&, View3D&) {}

}  // namespace

TEST_CASE("pictures: morning between trees" * doctest::skip()) {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings;
    settings.volumetric_fog_distance = 60;
    settings.shadow_distance = 60;
    Show show(*d, "morning", settings);
    World& world = show.world;
    world.shape(MeshShape::Plane, {}, {200, 1, 200}, "earth");
    for (int i = 0; i < 60; ++i) {
        const Vec3 at{random(i, 1) * 44 - 22, 0, -4 - random(i, 2) * 45};
        if (std::abs(at.x - 1) < 1.2f && at.z > -14) continue;
        const float height = 6 + random(i, 3) * 4, thick = 0.25f + random(i, 4) * 0.25f;
        world.shape(MeshShape::Cylinder, at + Vec3{0, height / 2, 0}, {thick, height, thick}, "bark");
        for (int k = 0; k < 9; ++k) {
            const Entity leaf =
                world.shape(MeshShape::Plane,
                            at + Vec3{(random(i, 10 + k) - 0.5f) * 3, height - 1 + random(i, 20 + k) * 2.4f,
                                      (random(i, 30 + k) - 0.5f) * 3},
                            {2.6f, 1, 2.6f}, "leaves");
            world.registry.get<Transform>(leaf).rotation = {random(i, 40 + k) * 180, random(i, 50 + k) * 360, 0};
        }
    }
    for (int i = 0; i < 14; ++i)
        world.shape(MeshShape::Box, {-7 + static_cast<float>(i) * 0.55f, 0.6f, -5}, {0.07f, 1.2f, 0.07f}, "wood");
    world.shape(MeshShape::Box, {-3.4f, 0.95f, -5}, {7.4f, 0.08f, 0.04f}, "wood");
    world.shape(MeshShape::Box, {-3.4f, 0.45f, -5}, {7.4f, 0.08f, 0.04f}, "wood");
    show.person({1.2f, 0, -7}, 0.4f);
    const Entity sun = world.add({}, {-17, 188, 0});
    world.registry.add(sun, DirectionalLight{.color = {255, 205, 150}, .intensity = 5, .cast_shadows = true});
    Environment& e = show.environment;
    e.sky_color = {90, 130, 190};
    e.horizon_color = {240, 200, 165};
    e.ground_color = {110, 100, 85};
    e.sky_intensity = 0.7f;
    e.fog_color = {190, 175, 165};
    e.fog_density = 0.02f;
    e.exposure = 0.2f;
    world.look({0, 1.7f, 2}, {0.3f, 2.2f, -8}, 58);
    show.view = world.view;
    world.assets.wait_all();
    show.save("0_plain", nothing);
    show.save("1_light", [](Environment& env, View3D&) { env.fog_light = 1.5f, env.fog_forward = 0.7f; });
    show.save("2_height", [](Environment& env, View3D&) {
        env.fog_density = 0.05f;
        env.fog_height = 0.3f;
        env.fog_fade_height = 4;
        env.fog_noise = 0.5f;
        env.fog_noise_size = 6;
    });
    show.save("3_near", [](Environment& env, View3D&) { env.bounce_light = 1, env.contact_shadows = 0.25f; });
    show.save("4_lens", [](Environment&, View3D& v) { v.focus_distance = 9, v.f_stop = 0.35f; });
    show.save("5_colours", [](Environment& env, View3D&) {
        env.temperature = 0.15f;
        env.contrast = 1.1f;
        env.vignette = 0.4f;
        env.grain = 0.2f;
    });
}

TEST_CASE("pictures: a lamp in the rain" * doctest::skip()) {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings;
    settings.volumetric_fog_distance = 40;
    Show show(*d, "dusk", settings);
    World& world = show.world;
    const Entity floor = world.shape(MeshShape::Plane, {}, {60, 1, 60}, "wet");
    CHECK(static_cast<bool>(floor));
    world.shape(MeshShape::Box, {-1, 1.6f, -9}, {9, 3.2f, 0.3f}, "wall");
    world.shape(MeshShape::Box, {-1, 3.3f, -8.2f}, {9.6f, 0.15f, 2.2f}, "wood");  // a roof before the wall
    world.shape(MeshShape::Cylinder, {2.4f, 1.5f, -4.5f}, {0.12f, 3, 0.12f}, "wood");
    world.shape(MeshShape::Sphere, {2.4f, 2.9f, -4.2f}, {0.16f, 0.2f, 0.16f}, "lamp");
    show.person({0.6f, 0, -5.2f}, 0.2f);
    show.person({-2.6f, 0, -7.6f}, 1.2f);
    const Entity lamp = world.add({2.4f, 2.75f, -4.2f});
    world.registry.add(lamp, PointLight{.color = {255, 176, 96}, .intensity = 26, .range = 14, .cast_shadows = true});
    const Entity rain = world.add({0, 7, -5});
    ParticleEmitter3D drops;
    drops.rate = 2500;
    drops.max_particles = 4000;
    drops.seed = 3;
    drops.box = {16, 0, 14};
    drops.direction = {0.08f, -1, 0};
    drops.spread = 1;
    drops.speed = 9;
    drops.lifetime = 0.8f;
    drops.size_start = drops.size_end = 0.012f;
    drops.stretch = 0.03f;
    drops.color_start = {190, 200, 215, 90};
    drops.color_end = {190, 200, 215, 90};
    drops.lit = true;
    world.registry.add(rain, drops);
    for (int i = 0; i < 60; ++i)
        world.renderer->step(world.registry, 1.0f / 60);
    Environment& e = show.environment;
    e.sky_color = {28, 40, 66};
    e.horizon_color = {62, 72, 92};
    e.ground_color = {30, 34, 40};
    e.sky_intensity = 0.8f;
    e.fog_color = {62, 72, 92};
    e.fog_density = 0.03f;
    e.exposure = 0.6f;
    world.look({0, 1.9f, 2.4f}, {0.3f, 0.75f, -6}, 60);
    show.view = world.view;
    world.assets.wait_all();
    show.save("0_plain", nothing);
    show.save("1_fog", [](Environment& env, View3D&) { env.fog_light = 1.5f, env.fog_density = 0.06f; });
    show.save("2_reflections", [](Environment& env, View3D&) { env.reflections = 1; });
    show.save("3_near", [](Environment& env, View3D&) { env.bounce_light = 1; });
    show.save("4_lens", [](Environment&, View3D& v) { v.focus_distance = 6.3f, v.f_stop = 0.25f; });
    show.save("5_colours", [](Environment& env, View3D&) {
        env.temperature = -0.1f;
        env.contrast = 1.15f;
        env.saturation = 1.1f;
        env.vignette = 0.5f;
        env.grain = 0.3f;
    });
}

TEST_CASE("pictures: a wet path" * doctest::skip()) {
    gpu::Device* d = device();
    if (!d) return;
    Show show(*d, "path", RenderSettings3D{});
    World& world = show.world;
    world.shape(MeshShape::Plane, {}, {60, 1, 60}, "wet");
    world.shape(MeshShape::Box, {0, 1.6f, -8}, {12, 3.2f, 0.3f}, "wall");
    world.shape(MeshShape::Box, {-4.5f, 1.5f, -7.75f}, {1.1f, 3, 0.1f}, "wood");
    world.shape(MeshShape::Cylinder, {-1.9f, 1.4f, -6}, {0.1f, 2.8f, 0.1f}, "wood");
    world.shape(MeshShape::Sphere, {-1.9f, 2.75f, -5.8f}, {0.16f, 0.2f, 0.16f}, "lamp");
    show.person({0.5f, 0, -5.2f}, 0.1f);
    show.person({2.6f, 0, -6.6f}, 0.9f);
    const Entity lamp = world.add({-1.9f, 2.6f, -5.75f});
    world.registry.add(lamp, PointLight{.color = {255, 190, 120}, .intensity = 34, .range = 16, .cast_shadows = true});
    Environment& e = show.environment;
    e.sky_color = {40, 56, 92};
    e.horizon_color = {92, 98, 118};
    e.ground_color = {40, 44, 50};
    e.sky_intensity = 0.8f;
    e.exposure = 0.4f;
    world.look({0, 1.35f, 0.6f}, {0.2f, 0.85f, -6}, 55);
    show.view = world.view;
    world.assets.wait_all();
    show.save("0_off", nothing);
    for (const int quality : {1, 2, 3}) {
        RenderSettings3D settings;
        settings.reflections = quality;
        world.renderer->set_settings(settings);
        show.save(std::format("{}_on", quality), [](Environment& env, View3D&) { env.reflections = 1; });
    }
    show.save("4_near", [](Environment& env, View3D&) { env.bounce_light = 1; });
}

TEST_CASE("pictures: clouds" * doctest::skip()) {
    gpu::Device* d = device();
    if (!d) return;
    Show show(*d, "sky", RenderSettings3D{});
    World& world = show.world;
    world.shape(MeshShape::Plane, {}, {400, 1, 400}, "earth");
    show.person({0.8f, 0, -5}, 0.4f);
    for (int i = 0; i < 8; ++i)
        world.shape(MeshShape::Cylinder, {-30 + static_cast<float>(i) * 9, 4, -40 - random(i, 1) * 20}, {0.6f, 8, 0.6f},
                    "bark");
    const Entity sun = world.add({}, {-24, 200, 0});
    world.registry.add(sun, DirectionalLight{.color = {255, 230, 195}, .intensity = 4, .cast_shadows = true});
    world.look({0, 1.6f, 1}, {0.4f, 4.2f, -8}, 68);
    show.view = world.view;
    world.assets.wait_all();
    show.save("0_none", nothing, 6);
    show.save("1_fair", [](Environment& env, View3D&) { env.clouds = 0.35f; }, 6);
    show.save("2_broken", [](Environment& env, View3D&) { env.clouds = 0.65f; }, 6);
    show.save(
        "3_rain",
        [](Environment& env, View3D&) {
            env.clouds = 1;
            env.cloud_darkness = 0.85f;
            env.cloud_color = {190, 200, 212};
        },
        6);
}

// What is left of thin things while the camera walks past them, next to the best picture from the same place.
TEST_CASE("pictures: walking past" * doctest::skip()) {
    gpu::Device* d = device();
    if (!d) return;
    const auto show = [&](const std::string& name, const RenderSettings3D& settings, float shutter, bool walk) {
        Show s(*d, "walk", settings);
        World& world = s.world;
        world.shape(MeshShape::Plane, {}, {200, 1, 200}, "earth");
        for (int i = 0; i < 26; ++i) {
            const Vec3 at{random(i, 1) * 24 - 10, 0, -4 - random(i, 2) * 25};
            world.shape(MeshShape::Cylinder, at + Vec3{0, 3, 0}, {0.3f, 6, 0.3f}, "bark");
            for (int k = 0; k < 7; ++k) {
                const Entity leaf =
                    world.shape(MeshShape::Plane,
                                at + Vec3{(random(i, 10 + k) - 0.5f) * 2.4f, 1.5f + random(i, 20 + k) * 3,
                                          (random(i, 30 + k) - 0.5f) * 2.4f},
                                {1.6f, 1, 1.6f}, "leaves");
                world.registry.get<Transform>(leaf).rotation = {random(i, 40 + k) * 180, random(i, 50 + k) * 360, 0};
            }
        }
        for (int i = 0; i < 160; ++i) {
            const Vec3 at{random(i, 61) * 12 - 5, 0.3f, -2.5f - random(i, 62) * 7};
            const Entity blade = world.shape(MeshShape::Box, at, {0.012f, 0.6f, 0.012f}, "leaves_plain");
            world.registry.get<Transform>(blade).rotation = {random(i, 63) * 30 - 15, 0, random(i, 64) * 30 - 15};
        }
        for (int i = 0; i < 14; ++i)
            world.shape(MeshShape::Box, {-6 + static_cast<float>(i) * 0.9f, 0.6f, -5}, {0.05f, 1.2f, 0.05f}, "wood");
        world.shape(MeshShape::Box, {-0.5f, 0.95f, -5}, {12, 0.05f, 0.04f}, "wood");
        s.person({1.2f, 0, -4.4f}, 0.4f);
        const Entity sun = world.add({}, {-35, 150, 0});
        world.registry.add(sun, DirectionalLight{.color = {255, 240, 220}, .intensity = 4, .cast_shadows = true});
        s.environment.sky_color = {90, 130, 190};
        s.environment.horizon_color = {200, 205, 210};
        world.registry.add(s.entity, s.environment);
        world.assets.wait_all();
        for (int i = walk ? 0 : 40; i <= (walk ? 40 : 80); ++i) {
            const float x = -1.2f + 0.03f * static_cast<float>(std::min(i, 40));
            world.look({x, 1.5f, 1}, {x + 0.4f, 1.3f, -8}, 55);
            world.view.motion_blur = shutter;
            world.renderer->step(world.registry, 1.0f / 60);
            world.draw();
        }
        Picture p = world.finished();
        p.save("walk_" + name + ".png");
        return p;
    };
    RenderSettings3D settings;
    settings.shadow_filter = 0;
    settings.render_scale = 2;
    const Picture best = show("best", settings, 0, false);
    settings.render_scale = 1;
    const auto one = [&](const std::string& name, float scale, AntiAliasing3D smooth, Upscaling3D upscaling) {
        settings.render_scale = scale;
        settings.anti_aliasing = smooth;
        settings.upscaling = upscaling;
        MESSAGE(name, ": walking ", difference(show(name, settings, 0, true), best), ", standing ",
                difference(show(name + "_still", settings, 0, false), best));
    };
    one("fast", 1, AntiAliasing3D::Fast, Upscaling3D::Simple);
    one("simple", 1, AntiAliasing3D::Temporal, Upscaling3D::Simple);
    one("temporal", 1, AntiAliasing3D::Temporal, Upscaling3D::Temporal);
    one("simple_67", 0.67f, AntiAliasing3D::Temporal, Upscaling3D::Simple);
    one("temporal_67", 0.67f, AntiAliasing3D::Temporal, Upscaling3D::Temporal);
    show("blur", settings, 0.5f, true);
}

// Memory of the graphics card for the pictures between the passes, at 1920 x 1080. Shadow maps, models and images are
// not in it. The numbers of docs/architecture.md come from here.
TEST_CASE("numbers: memory of the effects" * doctest::skip()) {
    gpu::Device* d = device();
    if (!d) return;
    const std::pair<const char*, std::function<void(Environment&, View3D&)>> effects[] = {
        {"fog", [](Environment& e, View3D&) { e.fog_density = 0.02f, e.fog_light = 1; }},
        {"reflections", [](Environment& e, View3D&) { e.reflections = 1; }},
        {"contact shadows", [](Environment& e, View3D&) { e.contact_shadows = 0.2f; }},
        {"bounce light", [](Environment& e, View3D&) { e.bounce_light = 1; }},
        {"focus", [](Environment&, View3D& v) { v.focus_distance = 3, v.f_stop = 1.4f; }},
        {"motion blur", [](Environment&, View3D& v) { v.motion_blur = 0.5f; }},
        {"exposure", [](Environment& e, View3D&) { e.auto_exposure = true; }},
    };
    for (const Quality3D quality : {Quality3D::Low, Quality3D::Medium, Quality3D::High, Quality3D::Ultra}) {
        const auto megabytes = [&](std::size_t from, std::size_t to) {
            World world(*d, 1920, 1080, RenderSettings3D::preset(quality));
            world.open_assets();
            world.shape(MeshShape::Plane, {}, {20, 1, 20}, "");
            const Entity sun = world.add({}, {-35, 150, 0});
            world.registry.add(sun, DirectionalLight{.color = {255, 255, 255}, .intensity = 4, .cast_shadows = true});
            world.look({0, 1.5f, 1}, {0, 1.3f, -8}, 55);
            Environment e;
            for (std::size_t i = from; i < to; ++i)
                effects[i].second(e, world.view);
            world.registry.add(world.registry.create(), e);
            world.draw(3);
            return static_cast<float>(world.renderer->stats().picture_memory) / (1024 * 1024);
        };
        const float none = megabytes(0, 0);
        std::string line = std::format("quality {}: nothing {:.0f} MB", static_cast<int>(quality), none);
        for (std::size_t i = 0; i < std::size(effects); ++i)
            line += std::format(", {} +{:.0f}", effects[i].first, megabytes(i, i + 1) - none);
        MESSAGE(line, ", all together ", megabytes(0, std::size(effects)));
    }
}

// Which passes a scene that asks for everything adds in each quality.
TEST_CASE("numbers: passes of the effects" * doctest::skip()) {
    gpu::Device* d = device();
    if (!d) return;
    for (const Quality3D quality : {Quality3D::Low, Quality3D::Medium, Quality3D::High, Quality3D::Ultra}) {
        World world(*d, 320, 180, RenderSettings3D::preset(quality));
        world.open_assets();
        world.shape(MeshShape::Plane, {}, {20, 1, 20}, "");
        const Entity sun = world.add({}, {-35, 150, 0});
        world.registry.add(sun, DirectionalLight{.color = {255, 255, 255}, .intensity = 4, .cast_shadows = true});
        world.look({0, 1.5f, 1}, {0, 1.3f, -8}, 55);
        const Entity air = world.registry.create();
        world.registry.add(air, Environment{});
        world.draw(12);
        const auto passes = [&] {
            std::string line;
            for (const std::string& name : world.renderer->passes())
                line += (line.empty() ? "" : ", ") + name;
            return std::format("{} passes: {}", world.renderer->passes().size(), line);
        };
        MESSAGE("quality ", static_cast<int>(quality), " without effects, ", passes());
        Environment& e = world.registry.get<Environment>(air);
        e.fog_density = 0.02f;
        e.fog_light = e.reflections = e.bounce_light = 1;
        e.contact_shadows = 0.2f;
        e.clouds = 0.5f;
        e.auto_exposure = true;
        e.vignette = e.grain = 0.2f;
        world.view.focus_distance = 3;
        world.view.motion_blur = 0.5f;
        world.draw(12);
        MESSAGE("quality ", static_cast<int>(quality), " with everything, ", passes());
    }
}

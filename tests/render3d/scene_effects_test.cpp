// Fog with light in it, reflections in the picture, light between surfaces, the lens, exposure and colours: numbers that
// follow from the physics, and that none of them costs or changes anything while it is off.
#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "demo_scene.hpp"

using namespace maze;
using namespace maze::test3d;

namespace {

constexpr int kX = 80, kY = 60;  // the middle

bool has(const World& world, std::string_view pass) {
    return std::ranges::find(world.renderer->passes(), pass) != world.renderer->passes().end();
}
float at(const Picture& p, const World& world, Vec3 place) {
    const std::optional<Vec2> s = world.view.world_to_screen(place);
    REQUIRE(s);
    return p.gray(static_cast<int>(s->x), static_cast<int>(s->y));
}
Entity sun(World& world, Vec3 rotation, float intensity) {
    const Entity e = world.add({}, rotation);
    world.registry.add(e, DirectionalLight{.color = {}, .intensity = intensity, .cast_shadows = true});
    return e;
}
float mean(const Picture& p) {
    double sum = 0;
    for (const auto& c : p.pixels)
        sum += (c[0] + c[1] + c[2]) / 3.0;
    return static_cast<float>(sum / static_cast<double>(p.pixels.size()));
}

// Draws until the shadow maps are finished: how soon models are there depends on the worker threads. Then all worlds have
// drawn the same number of pictures.
void settle(std::initializer_list<World*> worlds) {
    const auto draws_shadows = [](const World* w) {
        return std::ranges::any_of(w->renderer->passes(),
                                   [](const std::string& name) { return name.starts_with("shadows"); });
    };
    for (int calm = 0, i = 0; calm < 3 && i < 200; ++i) {
        for (World* w : worlds)
            w->draw();
        calm = std::ranges::any_of(worlds, draws_shadows) ? 0 : calm + 1;
    }
    for (World* w : worlds)
        w->renderer->reset_history();
}

}  // namespace

TEST_CASE("effects that no scene asks for cost nothing and change nothing") {
    gpu::Device* d = device();
    if (!d) return;
    for (const Quality3D quality : {Quality3D::Low, Quality3D::Medium, Quality3D::High, Quality3D::Ultra}) {
        CAPTURE(static_cast<int>(quality));
        RenderSettings3D allowed = RenderSettings3D::preset(quality), forbidden = allowed;
        forbidden.volumetric_fog = forbidden.reflections = forbidden.depth_of_field = 0;
        forbidden.contact_shadows = forbidden.bounce_light = forbidden.motion_blur = false;
        World a(*d, 160, 90, allowed), b(*d, 160, 90, forbidden);
        const std::vector<Mat4> pose = rod_pose(0.4f);
        for (World* w : {&a, &b}) {
            w->renderer->keep_lit_picture(false);
            build_demo(*w);
            w->node_matrices = [&](Entity) { return std::span<const Mat4>(pose); };
            w->assets.wait_all();
        }
        settle({&a, &b});
        a.draw(3);
        b.draw(3);
        CHECK(difference(a.finished(), b.finished()) == 0.0f);
        CHECK(a.renderer->passes() == b.renderer->passes());
        CHECK(a.renderer->stats().picture_memory == b.renderer->stats().picture_memory);
        // The passes of version 3.0, in the same order.
        std::vector<std::string> expected{"depth", "light grid"};
        if (allowed.ambient_occlusion) expected.insert(expected.end(), {"occlusion", "smooth occlusion"});
        expected.emplace_back("scene");
        if (allowed.anti_aliasing == AntiAliasing3D::Temporal) {
            expected.emplace_back(allowed.upscaling == Upscaling3D::Temporal ? "temporal upscaling"
                                                                             : "temporal anti-aliasing");
        }
        if (allowed.bloom > 0) {
            expected.insert(expected.end(), 5, "bloom down");
            expected.insert(expected.end(), 4, "bloom up");
        }
        expected.emplace_back("tone mapping");
        if (allowed.anti_aliasing == AntiAliasing3D::Fast) expected.emplace_back("smooth edges");
        std::vector<std::string> sorted = a.renderer->passes(), wanted = expected;
        std::erase_if(sorted, [](const std::string& s) { return s.starts_with("shadows"); });
        std::ranges::sort(sorted);
        std::ranges::sort(wanted);
        CHECK(sorted == wanted);
    }
}

TEST_CASE("an effect gives its memory back when it is switched off") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d, 160, 90, RenderSettings3D{});
    Environment& e = world.dark();
    world.shape(MeshShape::Plane, {}, {20, 1, 20}, "");
    world.look({0, 1.5f, 3}, {}, 60);
    world.draw(12);
    const std::uint64_t before = world.renderer->stats().picture_memory;
    e.fog_density = 0.05f;
    e.fog_light = e.reflections = e.bounce_light = 1;
    world.view.motion_blur = 0.5f;
    world.view.focus_distance = 2;
    world.draw(3);
    CHECK(world.renderer->stats().picture_memory > before);
    e.fog_light = e.reflections = e.bounce_light = 0;
    world.view.motion_blur = world.view.focus_distance = 0;
    world.draw(40);
    CHECK(world.renderer->stats().picture_memory == before);
}

TEST_CASE("the lowest quality stays cheap when a scene asks for everything") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d, 160, 90, RenderSettings3D::preset(Quality3D::Low));
    build_demo(world);
    const std::vector<Mat4> pose = rod_pose(0.4f);
    world.node_matrices = [&](Entity) { return std::span<const Mat4>(pose); };
    world.assets.wait_all();
    settle({&world});
    world.draw(2);
    const std::vector<std::string> before = world.renderer->passes();
    CHECK(before == std::vector<std::string>{"depth", "light grid", "scene", "tone mapping", "smooth edges"});
    Environment& e = world.registry.get<Environment>(world.registry.view<Environment>().first());
    e.fog_light = e.reflections = e.bounce_light = 1;
    e.contact_shadows = 0.3f;
    e.fog_noise = 0.5f;
    e.fog_fade_height = 5;
    e.temperature = e.vignette = e.grain = 0.3f;
    world.registry.add(world.add({}), FogVolume{});
    world.view.motion_blur = 0.5f;
    world.draw(2);
    CHECK(world.renderer->passes() == before);
}

TEST_CASE("volumetric fog") {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings = plain_settings();
    settings.volumetric_fog = 2;
    settings.volumetric_fog_distance = 40;
    World world(*d, 160, 120, settings);
    Environment& e = world.dark();
    e.fog_density = 0.05f;
    e.fog_color = {255, 255, 255, 255};
    e.sky_intensity = 1;
    e.sky_color = {0, 0, 0, 255};

    SUBCASE("without light it is the fog of the formula") {
        world.shape(MeshShape::Box, {0, 0, -10.5f}, {30, 30, 1});
        world.look({0, 0, 0}, {0, 0, -1});
        world.draw();
        CHECK_FALSE(has(world, "fog"));
        const float formula = world.lit().gray(kX, kY);
        CHECK(formula == doctest::Approx(1 - std::exp(-0.5f)).epsilon(0.01));
        e.fog_noise = 1e-6f;  // asks for the volume, but has no other effect
        world.draw(4);
        CHECK(has(world, "fog"));
        const Picture p = world.lit();
        for (const auto& [x, y] : {std::pair{kX, kY}, {3, 3}, {156, 60}, {40, 110}})
            CHECK(p.gray(x, y) ==
                  doctest::Approx(
                      1 -
                      std::exp(-0.05f *
                               length(Vec3{(static_cast<float>(x) + 0.5f - 80) / 60 * std::tan(to_radians(30.0f)) * 10,
                                           (static_cast<float>(y) + 0.5f - 60) / 60 * std::tan(to_radians(30.0f)) * 10,
                                           10})))
                      .epsilon(0.02));
    }
    SUBCASE("light of the sun, but not through a wall") {
        // Light from the right. A wall there keeps the left half dark.
        e.fog_color = {0, 0, 0, 255};
        e.fog_light = 1;
        e.fog_forward = 0;  // the same to all sides: 1 / 4 pi
        settings.shadow_distance = 40;
        world.renderer->set_settings(settings);
        sun(world, {0, 90, 0}, 4 * kPi);  // shines to -x
        world.look({0, 0, 0}, {0, 0, -1});
        world.draw(12);
        const float open = world.lit().gray(kX, kY);
        // All of the way up to 1e5 metres: everything is scattered at the end.
        CHECK(open == doctest::Approx(1 - std::exp(-0.05f * 30)).epsilon(0.25));
        const Picture free = world.lit();
        world.shape(MeshShape::Box, {4, 0, -20}, {0.3f, 60, 60});
        world.renderer->reset_history();
        world.draw(12);
        const Picture p = world.lit();
        const auto near_part = [&](const Picture& q, int x) { return q.gray(x, kY); };
        // Only what is behind the shadowed part is lit.
        CHECK(near_part(p, 20) < 0.35f * near_part(free, 20));
        CHECK(near_part(p, 80) < 0.45f * near_part(free, 80));
    }
    SUBCASE("a lamp has a glow, and the glow ends at its range") {
        e.fog_color = {0, 0, 0, 255};
        e.fog_light = 1;
        const Entity lamp = world.add({0, 0, -6});
        world.registry.add(lamp, PointLight{.color = {}, .intensity = 10, .range = 3, .cast_shadows = false});
        world.look({0, 0, 0}, {0, 0, -1});
        world.draw(12);
        const Picture p = world.lit();
        CHECK(p.gray(kX, kY) > 0.05f);
        CHECK(p.gray(kX, kY) > 3 * p.gray(kX + 25, kY));
        CHECK(p.gray(4, 4) < 1e-4f);
    }
    SUBCASE("height") {
        e.fog_fade_height = 2;
        world.look({0, 0, 0}, {0, 0, -1});
        for (const bool volume : {false, true}) {
            CAPTURE(volume);
            e.fog_noise = volume ? 1e-6f : 0.0f;
            world.draw(2);
            const Picture p = world.lit();
            CHECK(p.gray(kX, 110) > 0.9f);
            // Up at an angle of a: 0.05 * 2 / sin(a) of optical depth in all.
            const float a = std::atan(std::tan(to_radians(30.0f)) * (60 - 10.5f) / 60);
            CHECK(p.gray(kX, 10) == doctest::Approx(1 - std::exp(-0.1f / std::sin(a))).epsilon(0.04));
        }
    }
    SUBCASE("a box of fog is only where it lies") {
        e.fog_density = 0;
        const Entity mist = world.add({-3, 0, -10});
        world.registry.add(
            mist,
            FogVolume{
                .active = true, .size = {4, 4, 4}, .density = 0.5f, .color = {255, 255, 255, 255}, .softness = 0.01f});
        world.look({0, 0, 0}, {0, 0, -1});
        world.draw(8);
        const Picture p = world.lit();
        const Vec2 inside = *world.view.world_to_screen({-3, 0, -10});
        CHECK(p.gray(static_cast<int>(inside.x), static_cast<int>(inside.y)) ==
              doctest::Approx(1 - std::exp(-0.5f * 4)).epsilon(0.1));
        CHECK(p.gray(120, kY) < 1e-4f);
        world.registry.get<FogVolume>(mist).active = false;
        world.draw();
        CHECK_FALSE(has(world, "fog"));
    }
}

TEST_CASE("reflections of what is in the picture") {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings = plain_settings();
    SUBCASE("coarse") { settings.reflections = 1; }
    SUBCASE("fine") { settings.reflections = 3; }
    World world(*d, 160, 120, settings);
    world.material("mirror", [] { return Result<MaterialData>(make_material({255, 255, 255}, 1, 0.0f)); });
    world.material("rough", [] { return Result<MaterialData>(make_material({255, 255, 255}, 1, 0.9f)); });
    world.material("red", [] {
        MaterialData m = make_material({0, 0, 0}, 0, 1);
        m.emissive = {2, 0, 0};
        return Result<MaterialData>(m);
    });
    world.open_assets();
    Environment& e = world.dark();
    e.sky_intensity = 1;
    e.sky_color = {0, 0, 255, 255};
    e.ambient_intensity = 1;
    const Entity floor = world.shape(MeshShape::Plane, {}, {20, 1, 20}, "mirror");
    world.shape(MeshShape::Box, {0, 1, -2}, {1, 1, 1}, "red");  // from 0.5 to 1.5 above the floor
    world.look({0, 2, 5}, {0, 0.5f, -1});
    world.assets.wait_all();
    world.draw(2);
    const Picture without = world.lit();
    e.reflections = 1;
    world.draw(8);
    const Picture with = world.lit();
    CHECK(has(world, "reflections"));
    // Where the mirrored front side of the box is seen on the floor: the line from the eye to its mirror image.
    const Vec3 eye{0, 2, 5}, image{0, -1, -1.5f};
    const Vec3 on_floor = eye + (image - eye) * (2.0f / 3.0f);
    const Vec2 s = *world.view.world_to_screen(on_floor);
    const int x = static_cast<int>(s.x), y = static_cast<int>(s.y);
    CHECK(without.at(x, y).z > 0.8f);
    CHECK(without.at(x, y).x < 0.05f);
    CHECK(with.at(x, y).x == doctest::Approx(2.0f).epsilon(0.15));
    CHECK(with.at(x, y).z < 0.15f);
    // Beside it nothing changes, nor on the things themselves and the sky.
    CHECK(with.at(20, 100).z == doctest::Approx(without.at(20, 100).z).epsilon(0.02));
    CHECK(with.at(20, 100).x < 0.02f);
    CHECK(length(with.at(5, 5) - without.at(5, 5)) == 0.0f);
    // A rough floor mirrors too little to be worth it.
    world.registry.get<MeshRenderer>(floor).materials = {AssetId("rough")};
    world.assets.wait_all();
    world.draw(4);
    const Picture rough = world.lit();
    CHECK(rough.at(x, y).x < 0.02f);
}

TEST_CASE("fine shadows of the sun where the shadow maps are too coarse") {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings = plain_settings();
    settings.contact_shadows = true;
    settings.shadow_size = 256;  // 40 metres: a pixel is larger than the thing
    settings.shadow_cascades = 1;
    settings.shadow_distance = 40;
    World world(*d, 160, 120, settings);
    Environment& e = world.dark();
    world.shape(MeshShape::Plane, {}, {20, 1, 20});
    world.shape(MeshShape::Box, {0, 0.05f, 0}, {0.02f, 0.1f, 0.6f});  // a thin wall
    sun(world, {-45, 90, 0}, kPi);  // from the right, above
    world.look({0, 1.2f, 0.9f}, {0, 0, 0});
    world.draw();
    const Picture without = world.lit();
    e.contact_shadows = 0.3f;
    world.draw();
    const Picture with = world.lit();
    CHECK(has(world, "near shade"));
    const float lit = at(without, world, {0.4f, 0, 0});
    CHECK(at(with, world, {-0.05f, 0, 0}) < 0.4f * lit);
    CHECK(at(with, world, {0.1f, 0, 0}) == doctest::Approx(lit).epsilon(0.03));  // the side of the light
    CHECK(at(with, world, {-0.35f, 0, 0}) == doctest::Approx(lit).epsilon(0.03));  // too far away
    CHECK(at(with, world, {0.5f, 0, 0.3f}) == doctest::Approx(lit).epsilon(0.03));  // no surface shades itself
}

TEST_CASE("light goes from surface to surface") {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings = plain_settings();
    settings.anti_aliasing = AntiAliasing3D::Temporal;  // gives the last picture
    settings.bounce_light = true;
    settings.ambient_occlusion = true;
    World world(*d, 160, 120, settings);
    world.material("red", [] { return Result<MaterialData>(make_material({255, 10, 10}, 0, 1)); });
    world.material("white", [] { return Result<MaterialData>(make_material({230, 230, 230}, 0, 1)); });
    world.open_assets();
    Environment& e = world.dark();
    world.shape(MeshShape::Plane, {}, {20, 1, 20}, "white");
    world.shape(MeshShape::Box, {-1, 1, 0}, {0.2f, 2, 4}, "red");
    sun(world, {-30, 90, 0}, 3 * kPi);  // shines to the left, onto the wall
    world.look({1.5f, 2.5f, 4}, {0, 0.3f, 0});
    world.assets.wait_all();
    world.draw(24);
    const Picture without = world.lit();
    e.bounce_light = 1;
    world.draw(24);
    const Picture with = world.lit();
    CHECK(has(world, "bounced light"));
    const auto color = [&](const Picture& p, Vec3 place) {
        const Vec2 s = *world.view.world_to_screen(place);
        return p.at(static_cast<int>(s.x), static_cast<int>(s.y));
    };
    // The floor before the red wall gets red light, more than the floor far away.
    const Vec3 near = color(with, {-0.6f, 0, 0.5f}) - color(without, {-0.6f, 0, 0.5f});
    const Vec3 far = color(with, {3.2f, 0, 0}) - color(without, {3.2f, 0, 0});
    CHECK(near.x > 0.05f);
    CHECK(near.x > 3 * near.y);
    CHECK(near.x > 4 * std::abs(far.x));
    // Never more than there is: a white floor under a white sky and nothing else stays as it is.
    World open(*d, 160, 120, settings);
    Environment& o = open.dark();
    o.sky_color = {255, 255, 255, 255};
    o.sky_intensity = o.ambient_intensity = 1;
    o.bounce_light = 1;
    open.shape(MeshShape::Plane, {}, {40, 1, 40});
    open.look({0, 2, 5}, {});
    open.draw(20);
    CHECK(open.lit().gray(kX, kY) == doctest::Approx(1.0f).epsilon(0.03));
}

TEST_CASE("the lens blurs what is not at its distance") {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings = plain_settings();
    settings.depth_of_field = 2;
    World world(*d, 160, 120, settings);
    for (const auto& [name, light] : {std::pair{"white", 1.0f}, {"lamp", 40.0f}}) {
        world.material(name, [light = light] {
            MaterialData m = make_material({0, 0, 0}, 0, 1);
            m.emissive = {light, light, light};
            return Result<MaterialData>(m);
        });
    }
    world.open_assets();
    world.dark();
    world.shape(MeshShape::Box, {-1, 0, -5}, {1, 1, 0.1f}, "white");
    world.look({}, {0, 0, -1});
    world.assets.wait_all();
    world.draw(3);
    const Picture sharp = world.finished();
    // The edges of a thing at the distance of the lens stay as they are.
    world.view.focus_distance = 4.95f;
    world.view.f_stop = 0.1f;
    world.draw();
    world.finished().save("lens.png");
    CHECK(has(world, "focus blur"));
    CHECK(difference(world.finished(), sharp) < 0.002f);
    // Nearer and further it becomes soft, and the light stays the same.
    for (const float distance : {1.5f, 40.0f}) {
        CAPTURE(distance);
        world.view.focus_distance = distance;
        world.draw();
        const Picture p = world.finished();
        const int edge = static_cast<int>(world.view.world_to_screen({-0.5f, 0, -4.95f})->x);
        CHECK(sharp.gray(edge + 2, kY) == 0.0f);
        CHECK(p.gray(edge + 2, kY) > 0.05f);
        CHECK(p.gray(edge - 1, kY) < 0.98f);
    }
}

TEST_CASE("blur of motion") {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings = plain_settings();
    World world(*d, 160, 120, settings);
    world.material("white", [] {
        MaterialData m = make_material({0, 0, 0}, 0, 1);
        m.emissive = {1, 1, 1};
        return Result<MaterialData>(m);
    });
    world.open_assets();
    world.dark();
    const Entity box = world.shape(MeshShape::Box, {0, 0, -5}, {1, 1, 0.1f}, "white");
    const Entity still = world.shape(MeshShape::Box, {0, 1.6f, -5}, {1, 1, 0.1f}, "white");
    world.look({}, {0, 0, -1});
    world.view.motion_blur = 1;
    world.assets.wait_all();
    world.draw(2);
    const Picture before = world.finished();
    CHECK(has(world, "motion blur"));
    world.registry.get<Transform>(box).position.x = 0.5f;
    world.registry.get<PreviousTransform>(box).value.position.x = 0.5f;
    world.draw();
    const Picture p = world.finished();
    const auto x_of = [&](float x) { return static_cast<int>(world.view.world_to_screen({x, 0, -4.95f})->x); };
    // Half a metre to the right: the right edge is spread over half of that to both sides.
    CHECK(p.gray(x_of(1.0f) + 2, kY) > 0.05f);
    CHECK(p.gray(x_of(1.0f) + 2, kY) < 0.6f);
    CHECK(p.gray(x_of(0.5f), kY) > 0.95f);
    CHECK(p.gray(x_of(1.0f) + 12, kY) == 0.0f);
    // What stands still is sharp.
    const int row = static_cast<int>(world.view.world_to_screen({0, 1.6f, -4.95f})->y);
    for (int x = 0; x < 160; ++x)
        CHECK(p.gray(x, row) == doctest::Approx(before.gray(x, row)).epsilon(0.02));
    CHECK(static_cast<bool>(still));
}

TEST_CASE("things that move leave no trail") {
    gpu::Device* d = device();
    if (!d) return;
    for (const auto& [upscaling, scale] :
         {std::pair{Upscaling3D::Simple, 1.0f}, {Upscaling3D::Temporal, 1.0f}, {Upscaling3D::Temporal, 0.67f}}) {
        CAPTURE(static_cast<int>(upscaling));
        CAPTURE(scale);
        RenderSettings3D settings;
        settings.upscaling = upscaling;
        settings.render_scale = scale;
        settings.bloom = 0;
        settings.sharpness = 0;
        World world(*d, 160, 120, settings);
        const auto shines = [&](const char* id, Vec3 light) {
            world.material(id, [light] {
                MaterialData m = make_material({0, 0, 0}, 0, 1);
                m.emissive = light;
                return Result<MaterialData>(m);
            });
        };
        shines("wall", {0.5f, 0.5f, 0.5f});
        shines("dark", {0.02f, 0.02f, 0.02f});
        world.open_assets();
        world.dark();
        world.shape(MeshShape::Box, {0, 0, -8}, {30, 30, 0.1f}, "wall");
        world.look({}, {0, 0, -1});
        world.assets.wait_all();
        world.draw(12);
        const float wall = world.finished().gray(20, kY);
        const Entity bar = world.shape(MeshShape::Box, {-1.5f, 0, -5}, {0.4f, 3, 0.1f}, "dark");
        float x = -1.5f;
        for (int i = 0; i < 30; ++i) {
            x += 0.08f;
            world.registry.get<Transform>(bar).position.x = x;
            world.registry.get<PreviousTransform>(bar).value.position.x = x;
            world.draw();
        }
        const Picture p = world.finished();
        const auto x_of = [&](float at) { return static_cast<int>(world.view.world_to_screen({at, 0, -4.95f})->x); };
        CHECK(p.gray(x_of(x), kY) < 0.5f * wall);
        // Two pictures behind the bar and further there is only the wall.
        for (int column = x_of(-1.5f); column < x_of(x - 0.2f - 2 * 0.08f) - 1; ++column) {
            CAPTURE(column);
            CHECK(p.gray(column, kY) == doctest::Approx(wall).epsilon(0.03));
        }
    }
}

TEST_CASE("automatic exposure") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d, 160, 120);
    Environment& e = world.dark();
    e.sky_color = {255, 255, 255, 255};
    e.sky_intensity = 0.05f;
    e.auto_exposure = true;
    e.auto_exposure_max = 6;
    e.auto_exposure_min = -6;
    e.auto_exposure_speed = 2;
    world.look({}, {0, 0, -1});
    const auto shown = [&] {  // linear
        const float s = world.finished().gray(kX, kY);
        return std::pow((s + 0.055f) / 1.055f, 2.4f);
    };
    world.draw();
    CHECK(shown() == doctest::Approx(0.18f).epsilon(0.12));  // at once in the first picture
    // Later it takes time: after half a second not yet, after five seconds yes.
    e.sky_intensity = 0.2f;
    const auto run = [&](float seconds) {
        for (int i = 0; i < static_cast<int>(seconds * 30); ++i) {
            world.renderer->step(world.registry, 1.0f / 30);
            world.draw();
        }
    };
    run(0.1f);
    CHECK(shown() > 0.6f);
    run(5);
    CHECK(shown() == doctest::Approx(0.18f).epsilon(0.12));
    // A flash of 0.15 seconds is over before anything follows.
    e.sky_intensity = 2;
    run(0.15f);
    e.sky_intensity = 0.2f;
    run(0.05f);
    CHECK(shown() == doctest::Approx(0.18f).epsilon(0.12));
    // Limits
    e.auto_exposure_max = 0.5f;
    e.sky_intensity = 0.01f;
    run(8);
    CHECK(shown() == doctest::Approx(0.01f * std::exp2(0.5f)).epsilon(0.1));
}

TEST_CASE("colours of the finished picture") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d, 160, 120);
    Environment& e = world.dark();
    e.sky = SkyKind::Gradient;
    e.sky_color = {200, 90, 60, 255};
    e.horizon_color = {120, 130, 140, 255};
    e.ground_color = {30, 40, 60, 255};
    e.sky_intensity = 1;
    world.look({}, {0, 0.1f, -1});
    world.draw();
    const Picture plain = world.finished();
    const auto now = [&] {
        world.draw();
        return world.finished();
    };
    e.saturation = 0;
    Picture p = now();
    for (const int y : {5, 60, 115})
        CHECK(p.at(kX, y).x == doctest::Approx(p.at(kX, y).z).epsilon(0.02));
    e.saturation = 1;
    e.temperature = 0.5f;
    p = now();
    CHECK(p.at(kX, kY).x > plain.at(kX, kY).x + 0.02f);
    CHECK(p.at(kX, kY).z < plain.at(kX, kY).z - 0.02f);
    CHECK(p.gray(kX, kY) == doctest::Approx(plain.gray(kX, kY)).epsilon(0.05));
    e.temperature = 0;
    e.contrast = 1.5f;
    p = now();
    CHECK(p.gray(kX, 115) < plain.gray(kX, 115));  // dark parts darker
    e.contrast = 1;
    e.lift = {0.1f, 0, 0};
    p = now();
    CHECK(p.at(kX, 115).x > plain.at(kX, 115).x + 0.05f);
    CHECK(p.at(kX, 115).y == doctest::Approx(plain.at(kX, 115).y).epsilon(0.02));
    e.lift = {};
    e.gain = {1, 0.5f, 1};
    p = now();
    CHECK(p.at(kX, kY).y == doctest::Approx(0.5f * plain.at(kX, kY).y).epsilon(0.03));
    e.gain = {1, 1, 1};
    e.vignette = 1;
    p = now();
    CHECK(p.gray(kX, kY) == doctest::Approx(plain.gray(kX, kY)).epsilon(0.02));
    CHECK(p.gray(1, 1) < 0.85f * plain.gray(1, 1));
    e.vignette = 0;
    e.grain = 1;
    p = now();
    CHECK(difference(p, plain) > 0.005f);
    CHECK(mean(p) == doctest::Approx(mean(plain)).epsilon(0.01));
    CHECK(difference(p, now()) > 0.005f);  // moves
    e.grain = 0;
    CHECK(difference(now(), plain) == 0.0f);
}

TEST_CASE("a small picture gets its details back from several frames") {
    gpu::Device* d = device();
    if (!d) return;
    const auto picture = [&](float scale, Upscaling3D upscaling) {
        RenderSettings3D settings;
        settings.render_scale = scale;
        settings.upscaling = upscaling;
        World world(*d, 256, 144, settings);
        build_demo(world);
        const std::vector<Mat4> pose = rod_pose(0.4f);
        world.node_matrices = [&](Entity) { return std::span<const Mat4>(pose); };
        world.assets.wait_all();
        world.draw(40);
        return world.finished();
    };
    const Picture best = picture(2, Upscaling3D::Simple);
    const float simple = difference(picture(0.5f, Upscaling3D::Simple), best);
    const float temporal = difference(picture(0.5f, Upscaling3D::Temporal), best);
    MESSAGE("half size, difference to the best picture: simple ", simple, ", temporal ", temporal);
    CHECK(temporal < 0.75f * simple);
    CHECK(difference(picture(1, Upscaling3D::Temporal), best) <=
          difference(picture(1, Upscaling3D::Simple), best) * 1.1f);
}

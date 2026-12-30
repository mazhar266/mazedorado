// Fog with light in it, reflections in the picture, light between surfaces, the lens, exposure and colours: numbers that
// follow from the physics, and that none of them costs or changes anything while it is off.
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <tuple>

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
            w->load_all();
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
    world.load_all();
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
    world.load_all();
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
    world.load_all();
    world.draw(4);
    const Picture rough = world.lit();
    CHECK(rough.at(x, y).x < 0.02f);
}

TEST_CASE("reflections have nothing to do while nothing is smooth, and do not remember it") {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings;  // with temporal anti-aliasing, so that they use the last pictures
    settings.reflections = 1;
    World a(*d, 160, 120, settings), b(*d, 160, 120, settings);
    Entity floor[2], box[2];
    const std::array worlds{&a, &b};
    for (std::size_t i = 0; i < 2; ++i) {
        World& w = *worlds[i];
        w.material("mirror", [] { return Result<MaterialData>(make_material({255, 255, 255}, 1, 0.0f)); });
        w.material("rough", [] { return Result<MaterialData>(make_material({255, 255, 255}, 1, 0.9f)); });
        w.material("red", [] {
            MaterialData m = make_material({0, 0, 0}, 0, 1);
            m.emissive = {2, 0, 0};
            return Result<MaterialData>(m);
        });
        w.open_assets();
        Environment& e = w.dark();
        e.sky_intensity = e.ambient_intensity = 1;
        e.sky_color = {0, 0, 255, 255};
        e.reflections = i == 0 ? 1.0f : 0.0f;
        floor[i] = w.shape(MeshShape::Plane, {}, {20, 1, 20}, "rough");
        box[i] = w.shape(MeshShape::Box, {0, 1, -2}, {1, 1, 1}, "red");
        w.look({0, 2, 5}, {0, 0.5f, -1});
        w.load_all();
    }
    for (int i = 0; i < 6; ++i)
        for (World* w : worlds)
            w->draw();
    CHECK(has(a, "find reflections"));
    CHECK(difference(a.finished(), b.finished()) == 0.0f);
    const Vec3 eye{0, 2, 5}, image{0, -1, -1.5f};
    const Vec2 s = *a.view.world_to_screen(eye + (image - eye) * (2.0f / 3.0f));
    const auto red = [&] { return a.lit().at(static_cast<int>(s.x), static_cast<int>(s.y)).x; };
    const auto make_floor = [&](const char* material) {
        a.registry.get<MeshRenderer>(floor[0]).materials = {AssetId(material)};
        a.load_all();
    };
    make_floor("mirror");
    a.draw(8);
    CHECK(red() > 1.0f);
    make_floor("rough");
    a.draw(3);
    CHECK(red() < 0.02f);
    // Smooth again, but the box is gone: its reflection of before must not come back for a moment.
    a.registry.destroy(box[0]);
    make_floor("mirror");
    a.draw(1);
    CHECK(red() < 0.02f);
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
    world.load_all();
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
    world.load_all();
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
    world.load_all();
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
        world.load_all();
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

// 120 degrees per second at 60 pictures per second: 10 pixels per picture here. Posts before a wall, and a thing that
// moves with the camera, as a rifle in the hands does.
TEST_CASE("a body with joints that walks past leaves nothing behind and is not transparent") {
    gpu::Device* d = device();
    if (!d) return;
    constexpr int kWide = 480, kHigh = 270;
    // The body shines blue, the wall behind it has small spots of red and green: neither has anything of the other.
    const auto shines = [](Vec3 light, int spots) {
        return [=] {
            MaterialData m = make_material({0, 0, 0}, 0, 1);
            m.emissive = light;
            if (spots > 0) {
                m.uv_scale = {30, 30};
                m.emissive_image.embedded =
                    std::make_shared<const ImageData>(make_image(64, 64, ImageUsage::Color, [spots](int x, int y) {
                        const bool one = (x / spots + y / spots) % 2 == 0;
                        return one ? Color{255, 60, 0, 255} : Color{20, 255, 0, 255};
                    }));
            }
            return Result<MaterialData>(m);
        };
    };
    for (const auto& [upscaling, scale, levels] : {std::tuple{Upscaling3D::Simple, 1.0f, false},
                                                   {Upscaling3D::Temporal, 1.0f, false},
                                                   {Upscaling3D::Temporal, 0.67f, false},
                                                   {Upscaling3D::Simple, 1.0f, true},
                                                   {Upscaling3D::Temporal, 1.0f, true},
                                                   {Upscaling3D::Temporal, 0.67f, true}}) {
        CAPTURE(static_cast<int>(upscaling));
        CAPTURE(scale);
        CAPTURE(levels);
        RenderSettings3D settings;
        settings.upscaling = upscaling;
        settings.render_scale = scale;
        settings.bloom = 0;
        settings.sharpness = 0;
        settings.ambient_occlusion = false;
        World world(*d, kWide, kHigh, settings);
        world.material("wall", shines({0.6f, 0.6f, 0}, 16));
        for (const char* id : {"body", "body_far"})
            world.model(id, [&shines] {
                ModelData m = bending_rod(1.8f, 0.5f);
                m.materials = {shines({0, 0, 0.6f}, 0)().value()};
                m.meshes[0].parts[0].material = 0;
                return Result<ModelData>(m);
            });
        world.open_assets();
        world.dark();
        world.shape(MeshShape::Box, {0, 0, -9}, {30, 30, 0.1f}, "wall");
        for (const char* id : {"body", "body_far"})
            world.assets.load_now<ModelData>(AssetId(id));
        world.look({}, {0, 0, -1}, 50);
        const Entity body = world.add({0, 40, -5});
        MeshRenderer mesh = model_renderer("body");
        // Between two levels of detail both are drawn, each with a part of the pixels.
        if (levels) {
            mesh.lod_models = {AssetId("body_far")};
            mesh.lod_distances = {5.35f, 0, 0};
        }
        world.registry.add(body, mesh);
        std::vector<Mat4> pose(3);
        world.node_matrices = [&](Entity) { return std::span<const Mat4>(pose); };
        world.load_all();
        world.draw(30);
        const Picture empty = world.finished();
        const auto step = [&](int i) {
            const float t = static_cast<float>(i);
            const Vec3 at{-1.2f + 0.035f * t, -0.9f, -5};
            world.registry.get<Transform>(body).position = at;
            world.registry.get<PreviousTransform>(body).value.position = at;
            // It leans to and fro, and its upper half swings.
            pose[1] = Mat4::rotation(Quat::from_euler({0, 0, 12 * std::sin(t * 0.13f)}));
            pose[2] = pose[1] * Mat4::translation({0, 0.9f, 0}) *
                      Mat4::rotation(Quat::from_euler({0, 0, 35 * std::sin(t * 0.21f)}));
        };
        for (int i = 0; i <= 40; ++i) {
            step(i);
            world.draw();
        }
        const Picture with = world.finished();
        settings.anti_aliasing = AntiAliasing3D::None;
        settings.render_scale = 1;
        world.renderer->set_settings(settings);
        // Where the body is now, and where it has been.
        std::vector<bool> now, ever(static_cast<std::size_t>(kWide * kHigh));
        for (int i = 0; i <= 40; ++i) {
            step(i);
            world.draw();
            const Picture p = world.finished();
            now.assign(ever.size(), false);
            for (std::size_t k = 0; k < ever.size(); ++k) {
                now[k] = p.pixels[k][2] > 0.3f;
                ever[k] = ever[k] || now[k];
            }
        }
        const Picture sharp = world.finished();
        float shines_through = 0, inside_off = 0, behind = 0, wall_off = 0;
        int inside = 0, outside = 0;
        for (int y = 6; y < kHigh - 6; ++y) {
            for (int x = 6; x < kWide - 6; ++x) {
                int covered = 0, around = 0;
                for (int j = -5; j <= 5; ++j)
                    for (int i = -5; i <= 5; ++i) {
                        const bool here = now[static_cast<std::size_t>((y + j) * kWide + x + i)];
                        around += here;
                        if (std::abs(i) <= 2 && std::abs(j) <= 2) covered += here;
                    }
                const std::size_t k = static_cast<std::size_t>(y * kWide + x);
                const auto &p = with.pixels[k], &e = empty.pixels[k];
                if (covered == 25) {
                    ++inside;
                    shines_through = std::max({shines_through, p[0], p[1]});
                    inside_off = std::max(inside_off, std::abs(p[2] - sharp.pixels[k][2]));
                } else if (around == 0 && ever[k]) {
                    ++outside;
                    behind = std::max(behind, p[2]);
                    wall_off += (std::abs(p[0] - e[0]) + std::abs(p[1] - e[1])) * 0.5f;
                }
            }
        }
        wall_off /= static_cast<float>(std::max(outside, 1));
        MESSAGE("upscaling ", static_cast<int>(upscaling), " scale ", scale, " levels ", levels,
                ": wall seen through it ", shines_through, ", inside off by ", inside_off, " (", inside,
                "), body left behind ", behind, ", wall off by ", wall_off, " (", outside, ")");
        CHECK(inside > 1000);
        CHECK(outside > 1000);
        CHECK(shines_through < 0.03f);
        CHECK(inside_off < 0.03f);
        // "simple" limits old colours, but does not know what was uncovered: a faint trail is left on such a wall.
        CHECK(behind < (upscaling == Upscaling3D::Temporal ? 0.03f : 0.5f));
        CHECK(wall_off < 0.03f);
    }
}

TEST_CASE("what moves by parts of a pixel keeps its fine pattern") {
    gpu::Device* d = device();
    if (!d) return;
    constexpr int kWide = 480, kHigh = 270;
    for (const float scale : {1.0f, 0.67f}) {
        for (const float pixels : {0.25f, 0.5f, 1.7f}) {  // per picture
            CAPTURE(scale);
            CAPTURE(pixels);
            RenderSettings3D settings;
            settings.upscaling = Upscaling3D::Temporal;
            settings.render_scale = scale;
            settings.bloom = 0;
            settings.sharpness = 0;
            settings.ambient_occlusion = false;
            World world(*d, kWide, kHigh, settings);
            world.model("body", [] {
                ModelData m = bending_rod(1.8f, 0.5f);
                MaterialData k = make_material({0, 0, 0}, 0, 1);
                k.emissive = {0.6f, 0.6f, 0.6f};
                k.uv_scale = {1.75f, 7};  // squares of 2 pixels
                // One texel for each square: always enlarged, so no smaller picture of the texture is used. Which one
                // that is depends on the graphics card, and is not what this test is about.
                k.emissive_image.embedded =
                    std::make_shared<const ImageData>(make_image(8, 8, ImageUsage::Color, [](int x, int y) {
                        return (x + y) % 2 ? Color{255, 255, 255, 255} : Color{40, 40, 40, 255};
                    }));
                m.materials = {k};
                m.meshes[0].parts[0].material = 0;
                return Result<ModelData>(m);
            });
            world.open_assets();
            world.dark();
            world.assets.load_now<ModelData>(AssetId("body"));
            world.look({}, {0, 0, -1}, 50);
            const Entity body = world.add({0, 40, -5});
            world.registry.add(body, model_renderer("body"));
            const float metres = pixels / (static_cast<float>(kHigh) / (2 * 4.75f * std::tan(to_radians(25.0f))));
            for (int i = 0; i <= 40; ++i) {
                const Vec3 at{metres * static_cast<float>(i - 40), -0.9f, -5};
                world.registry.get<Transform>(body).position = at;
                world.registry.get<PreviousTransform>(body).value.position = at;
                world.draw();
            }
            const Picture with = world.finished();
            settings.anti_aliasing = AntiAliasing3D::None;
            settings.render_scale = 1;
            world.renderer->set_settings(settings);
            world.draw();
            const Picture sharp = world.finished();
            // How much of the pattern is left, compared with the picture without smoothing.
            double a = 0, b = 0, bb = 0, ab = 0, n = 0;
            for (int y = 90; y < 180; ++y) {
                for (int x = 232; x < 248; ++x) {
                    const double p = with.gray(x, y), q = sharp.gray(x, y);
                    a += p;
                    b += q;
                    bb += q * q;
                    ab += p * q;
                    ++n;
                }
            }
            const double left = (ab / n - a / n * b / n) / (bb / n - b / n * b / n);
            MESSAGE("scale ", scale, ", ", pixels, " pixels per picture: ", left, " of the pattern is left");
            // Taken from the last picture without care for parts of a pixel, 0.26 to 0.45 and 0.19 to 0.32 are left.
            CHECK(left > (scale == 1 ? 0.5 : 0.35));
        }
    }
}

TEST_CASE("the first picture after a cut has nothing of the shot before") {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings;
    settings.upscaling = Upscaling3D::Temporal;
    settings.bloom = 0;
    settings.sharpness = 0;
    settings.motion_blur = true;
    settings.ambient_occlusion = false;
    World world(*d, 160, 120, settings);
    const auto shines = [&](const char* id, Vec3 light, int spots) {
        world.material(id, [=] {
            MaterialData m = make_material({0, 0, 0}, 0, 1);
            m.emissive = light;
            m.uv_scale = {8, 8};
            m.emissive_image.embedded =
                std::make_shared<const ImageData>(make_image(64, 64, ImageUsage::Color, [spots](int x, int y) {
                    return (x / spots + y / spots) % 2 == 0 ? Color{255, 255, 255, 255} : Color{20, 20, 20, 255};
                }));
            return Result<MaterialData>(m);
        });
    };
    shines("red", {0.6f, 0, 0}, 16);
    shines("green", {0, 0.6f, 0}, 16);
    world.open_assets();
    world.dark();
    world.shape(MeshShape::Box, {0, 0, -6}, {12, 12, 0.1f}, "red");
    world.shape(MeshShape::Box, {0, 0, 6}, {12, 12, 0.1f}, "green");
    world.look({}, {0, 0, -1});
    world.view.motion_blur = 0.5f;
    world.load_all();
    world.draw(20);
    const auto most = [](const Picture& p, int channel) {
        float m = 0;
        for (const auto& c : p.pixels)
            m = std::max(m, c[static_cast<std::size_t>(channel)]);
        return m;
    };
    REQUIRE(most(world.finished(), 0) > 0.3f);
    world.look({}, {0, 0, 1});
    world.view.motion_blur = 0.5f;
    world.draw();
    const Picture first = world.finished();
    CHECK(most(first, 0) < 0.02f);
    CHECK(most(first, 1) > 0.3f);
    CHECK_FALSE(has(world, "motion blur"));
    world.draw(20);
    CHECK(difference(first, world.finished()) < 0.06f);
}

TEST_CASE("a fast turn leaves no trail, and what moves with the camera stays sharp") {
    gpu::Device* d = device();
    if (!d) return;
    constexpr int kWide = 480, kHigh = 270;
    for (const auto& [upscaling, scale, shutter] : {std::tuple{Upscaling3D::Simple, 1.0f, 0.0f},
                                                    {Upscaling3D::Temporal, 1.0f, 0.0f},
                                                    {Upscaling3D::Temporal, 0.67f, 0.0f},
                                                    {Upscaling3D::Temporal, 0.67f, 0.5f}}) {
        CAPTURE(static_cast<int>(upscaling));
        CAPTURE(scale);
        CAPTURE(shutter);
        RenderSettings3D settings;
        settings.upscaling = upscaling;
        settings.render_scale = scale;
        settings.motion_blur = true;
        settings.bloom = 0;
        settings.sharpness = 0;
        settings.ambient_occlusion = false;
        World world(*d, kWide, kHigh, settings);
        const auto shines = [&](const char* id, float light) {
            world.material(id, [light] {
                MaterialData m = make_material({0, 0, 0}, 0, 1);
                m.emissive = {light, light, light};
                return Result<MaterialData>(m);
            });
        };
        shines("wall", 0.5f);
        shines("dark", 0.02f);
        shines("rifle", 0.15f);
        world.open_assets();
        world.dark();
        const auto around = [](float degrees, Vec3 v) {  // as a camera with this angle sees it
            const float a = to_radians(degrees), c = std::cos(a), n = std::sin(a);
            return Vec3{c * v.x + n * v.z, v.y, c * v.z - n * v.x};
        };
        for (int i = 0; i < 24; ++i) {
            const float angle = 15.0f * static_cast<float>(i);
            const Entity wall = world.shape(MeshShape::Box, around(angle, {0, 0, -12}), {4, 30, 0.1f}, "wall");
            world.registry.get<Transform>(wall).rotation = {0, angle, 0};
            world.shape(MeshShape::Box, around(angle + 5, {0, 0, -5}), {0.12f, 6, 0.12f}, "dark");
        }
        const Vec3 held{0.12f, -0.02f, -0.6f};
        const Entity rifle = world.shape(MeshShape::Box, held, {0.05f, 0.05f, 0.3f}, "rifle");
        const auto turn_to = [&](float angle) {
            const Vec3 forward = around(angle, {0, 0, -1});
            world.look({}, forward, 50);
            world.view.motion_blur = shutter;
            Transform& t = world.registry.get<Transform>(rifle);
            t.position = around(angle, held);
            t.rotation = {0, angle, 0};
            world.registry.get<PreviousTransform>(rifle).value = t;
            world.draw();
        };
        constexpr float kEnd = 90;
        turn_to(kEnd);
        world.load_all();
        for (int i = 0; i < 24; ++i)
            turn_to(kEnd);
        const Picture still = world.finished();
        const float wall = still.gray(kWide / 2, 20);
        std::vector<Picture> pictures;  // in the turn, and the first, second and fourth one after a sudden stop
        for (float angle = kEnd - 60; angle < kEnd + 0.5f; angle += 2)
            turn_to(angle);
        pictures.push_back(world.finished());
        for (int i = 1; i <= 4; ++i) {
            turn_to(kEnd);
            if (i != 3) pictures.push_back(world.finished());
        }
        const Vec2 on_screen = *world.view.world_to_screen(around(kEnd, held));
        const int rifle_x = static_cast<int>(on_screen.x), rifle_y = static_cast<int>(on_screen.y);
        for (std::size_t i = 0; i < pictures.size(); ++i) {
            CAPTURE(i);
            const Picture& p = pictures[i];
            // The wall is as bright as ever, as soon as no post is near, and also beside the rifle, where the last picture
            // had the rifle. A turn blurs the posts by half of 10 pixels.
            const int room = i == 0 && shutter > 0 ? 7 : 3;
            const auto row = [&](int y) {  // how far off the wall is, and the darkest place
                std::pair<float, float> off{0, 1};
                for (int x = room; x < kWide - room; ++x) {
                    bool free = true;
                    for (int k = -room; k <= room; ++k)
                        free = free && still.gray(x + k, y) > 0.98f * wall;
                    const float is = p.gray(x, y);
                    if (free)
                        off.first = std::max(off.first, std::abs(is - wall) / wall);
                    else
                        off.second = std::min(off.second, is / wall);
                }
                return off;
            };
            const auto [worst, darkest] = row(40);
            const float beside = row(rifle_y).first;
            // The rifle and its edges are as in the picture that stands still.
            float edge = 0, inside = 0;
            for (int y = -16; y <= 16; ++y)
                for (int x = -16; x <= 16; ++x)
                    edge += std::abs(p.gray(rifle_x + x, rifle_y + y) - still.gray(rifle_x + x, rifle_y + y));
            for (int y = -4; y <= 4; ++y)
                for (int x = -4; x <= 4; ++x)
                    inside =
                        std::max(inside, std::abs(p.gray(rifle_x + x, rifle_y + y) - still.gray(rifle_x, rifle_y)));
            MESSAGE("picture ", i, " upscaling ", static_cast<int>(upscaling), " scale ", scale, " shutter ", shutter,
                    ": wall off by ", worst, ", beside the rifle ", beside, ", post ", darkest, ", rifle ",
                    edge / (33 * 33 * wall), " inside ", inside);
            CHECK(worst < 0.04f);
            CHECK(beside < 0.1f);
            CHECK(darkest < 0.7f);
            CHECK(edge / (33 * 33 * wall) < 0.03f);
            CHECK(inside < 0.02f);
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
        settings.anisotropy = 1;  // more is done in another way by every graphics card
        World world(*d, 256, 144, settings);
        build_demo(world);
        const std::vector<Mat4> pose = rod_pose(0.4f);
        world.node_matrices = [&](Entity) { return std::span<const Mat4>(pose); };
        world.load_all();
        world.draw(40);
        return world.finished();
    };
    const Picture best = picture(2, Upscaling3D::Simple);
    const float simple = difference(picture(0.5f, Upscaling3D::Simple), best);
    const float temporal = difference(picture(0.5f, Upscaling3D::Temporal), best);
    MESSAGE("half size, difference to the best picture: simple ", simple, ", temporal ", temporal);
    CHECK(temporal < 0.75f * simple);
    const float full_simple = difference(picture(1, Upscaling3D::Simple), best);
    const float full_temporal = difference(picture(1, Upscaling3D::Temporal), best);
    MESSAGE("full size: simple ", full_simple, ", temporal ", full_temporal);
    CHECK(full_temporal <= full_simple * 1.25f);  // 1.11; samples taken from too far around: 1.9
}

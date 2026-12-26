// Checks of numbers that do not need a reference picture: units, energy, and shadows at known places.
#include "scene_support.hpp"

#include <cmath>

using namespace maze;
using namespace maze::test3d;

namespace {
constexpr int kX = 80, kY = 60;  // middle of the picture

Entity sun(World& world, Vec3 rotation, float lux = kPi, bool shadows = true) {
    const Entity e = world.add({}, rotation);
    world.registry.add(e, DirectionalLight{.color = {}, .intensity = lux, .cast_shadows = shadows});
    return e;
}
}  // namespace

TEST_CASE("a white surface that faces pi lux is 1.0") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    world.shape(MeshShape::Plane, {}, {20, 1, 20});
    sun(world, {-90, 0, 0});  // from above
    world.look({0, 5, 0.001f}, {});
    world.draw();
    CHECK(world.lit().gray(kX, kY) == doctest::Approx(1.0).epsilon(0.02));
    CHECK(world.finished().gray(kX, kY) > 0.99f);

    // From the side it is nearly the same: the surface is matt.
    world.look({0, 3, 3}, {});
    world.draw();
    CHECK(world.lit().gray(kX, kY) == doctest::Approx(1.0).epsilon(0.03));

    // 60 degrees away from the light: half as bright. One stop of exposure brings it back.
    world.registry.view<DirectionalLight, Transform>().each(
        [](DirectionalLight&, Transform& t) { t.rotation = {-30, 0, 0}; });
    world.registry.view<PreviousTransform>().each(
        [](PreviousTransform& p) { p.value.rotation = p.value.rotation.x != 0 ? Vec3{-30, 0, 0} : Vec3{}; });
    world.look({0, 5, 0.001f}, {});
    world.draw();
    const float half = world.lit().gray(kX, kY);
    CHECK(half == doctest::Approx(0.5).epsilon(0.03));
    world.dark().exposure = 1;
    world.draw();
    CHECK(world.lit().gray(kX, kY) == doctest::Approx(half * 2).epsilon(0.005));
}

TEST_CASE("point and spot lights are in candela, fall with the square of the distance and end at their range") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    world.shape(MeshShape::Plane, {}, {20, 1, 20});
    const Entity e = world.add({0, 1, 0}, {-90, 0, 0});
    world.look({0, 6, 0.001f}, {});
    SUBCASE("point") {
        world.registry.add(e, PointLight{.color = {}, .intensity = kPi, .range = 100});
        world.draw();
        CHECK(world.lit().gray(kX, kY) == doctest::Approx(1.0).epsilon(0.02));
        world.registry.get<Transform>(e).position.y = 2;
        world.registry.get<PreviousTransform>(e).value.position.y = 2;
        world.draw();
        CHECK(world.lit().gray(kX, kY) == doctest::Approx(0.25).epsilon(0.02));
        world.registry.get<PointLight>(e).range = 2.0f;
        world.draw();
        CHECK(world.lit().gray(kX, kY) == 0.0f);
    }
    SUBCASE("spot") {
        world.registry.add(
            e, SpotLight{.color = {}, .intensity = kPi, .range = 100, .inner_angle = 30, .outer_angle = 45});
        world.draw();
        const Picture p = world.lit();
        CHECK(p.gray(kX, kY) == doctest::Approx(1.0).epsilon(0.02));
        const auto at = [&](float metres) {
            const std::optional<Vec2> s = world.view.world_to_screen({metres, 0, 0});
            return p.gray(static_cast<int>(s->x), static_cast<int>(s->y));
        };
        CHECK(at(0.5f) > 0.5f);   // 27 degrees
        CHECK(at(0.9f) < 0.1f);   // 42 degrees: fading
        CHECK(at(0.9f) > 0.0f);
        CHECK(at(1.05f) == 0.0f);  // 46 degrees
    }
}

TEST_CASE("the material gives back what it gets and not more") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    Environment& environment = world.dark();
    environment.sky_color = {255, 255, 255, 255};
    environment.sky_intensity = 1;
    environment.ambient_intensity = 1;
    float x = -4;
    for (const float metallic : {0.0f, 1.0f}) {
        for (const float roughness : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
            const std::string id = std::format("m{}_{}", metallic, roughness);
            world.material(id, [=] { return Result<MaterialData>(make_material({}, metallic, roughness)); });
            world.shape(MeshShape::Sphere, {x + 2 * roughness * 4, metallic * 2 - 1, 0}, {1.5f, 1.5f, 1.5f}, id);
        }
    }
    world.open_assets();
    world.assets.wait_all();
    world.look({0, 0, 8}, {});
    world.draw(3);
    world.assets.wait_all();
    world.draw();
    // Under an evenly white sky every white thing disappears.
    const Picture p = world.lit();
    float low = 10, high = 0;
    for (int i = 0; i < p.width * p.height; ++i) {
        const float v = p.gray(i % p.width, i / p.width);
        low = std::min(low, v);
        high = std::max(high, v);
    }
    CHECK(low > 0.97f);
    CHECK(high < 1.01f);
    CHECK(world.renderer->stats().objects == 10);
}

TEST_CASE("one light looks the same through all clusters") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d, 320, 180);
    world.dark();
    world.shape(MeshShape::Plane, {}, {60, 1, 60});
    const Vec3 place{3, 1.5f, -4};
    const Entity e = world.add(place);
    world.registry.add(e, PointLight{.color = {}, .intensity = 30, .range = 9});
    world.look({0, 4, 8}, {0, 0, -3});
    world.draw();
    const Picture p = world.lit();
    int inside = 0;
    for (int y = 0; y < p.height; ++y) {
        for (int x = 0; x < p.width; ++x) {
            const Ray ray = world.view.screen_to_ray({static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f});
            if (ray.direction.y > -0.05f) continue;
            const Vec3 at = ray.at(-ray.origin.y / ray.direction.y);
            if (std::abs(at.x) > 29 || std::abs(at.z) > 29) continue;
            const float distance = length(place - at);
            const float window = std::max(1.0f - std::pow(distance / 9.0f, 4.0f), 0.0f);
            const float lux = 30.0f / (distance * distance) * window * place.y / distance;
            const float expected = lux / kPi;
            const float got = p.gray(x, y);
            if (expected == 0) {
                if (got != 0) FAIL_CHECK("light beyond the range at ", x, ", ", y);
                continue;
            }
            ++inside;
            // The surface is not a perfect diffuser when seen from flat angles.
            if (std::abs(got - expected) > 0.15f * expected + 0.002f)
                FAIL_CHECK("pixel ", x, ", ", y, ": ", got, " instead of ", expected);
        }
    }
    CHECK(inside > 5000);
}

TEST_CASE("many lights are the sum of few") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d, 160, 90);
    world.dark();
    world.shape(MeshShape::Plane, {}, {60, 1, 60});
    world.look({0, 5, 12}, {0, 0, 0});
    std::vector<Entity> lights;
    for (int i = 0; i < 300; ++i) {
        const float a = static_cast<float>(i) * 2.399963f, r = std::sqrt(static_cast<float>(i)) * 0.9f;
        const Entity e = world.add({std::cos(a) * r, 0.7f, std::sin(a) * r}, {-60, static_cast<float>(i) * 50, 0});
        if (i % 3 == 0) {
            world.registry.add(
                e, SpotLight{.color = {}, .intensity = 2, .range = 4, .inner_angle = 20, .outer_angle = 50});
        } else {
            world.registry.add(e, PointLight{.color = {}, .intensity = 0.5f, .range = 3});
        }
        lights.push_back(e);
    }
    world.draw();
    const Picture all = world.lit();
    CHECK(world.renderer->stats().lights > 150);
    Picture sum = all;
    for (auto& p : sum.pixels)
        p = {};
    for (int part = 0; part < 6; ++part) {
        for (std::size_t i = 0; i < lights.size(); ++i) {
            const float scale = i % 6 == static_cast<std::size_t>(part) ? 1.0f : 0.0f;
            if (PointLight* l = world.registry.try_get<PointLight>(lights[i])) l->intensity = 0.5f * scale;
            if (SpotLight* l = world.registry.try_get<SpotLight>(lights[i])) l->intensity = 2.0f * scale;
        }
        world.draw();
        const Picture one = world.lit();
        for (std::size_t i = 0; i < sum.pixels.size(); ++i) {
            for (std::size_t c = 0; c < 3; ++c)
                sum.pixels[i][c] += one.pixels[i][c];
        }
    }
    float worst = 0;
    for (std::size_t i = 0; i < sum.pixels.size(); ++i)
        worst = std::max(worst, std::abs(sum.pixels[i][0] - all.pixels[i][0]));
    CHECK(worst < 0.01f);
}

TEST_CASE("shadows are where they belong, without holes and without stripes") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d, 320, 240);
    world.dark();
    world.shape(MeshShape::Plane, {}, {30, 1, 30});
    const Entity box = world.shape(MeshShape::Box, {0, 0.5f, 0});
    world.look({-2, 7, 4}, {0, 0, 0});
    const auto pixel = [&](const Picture& p, Vec3 at) {
        const std::optional<Vec2> s = world.view.world_to_screen(at);
        REQUIRE(s);
        return p.gray(static_cast<int>(s->x), static_cast<int>(s->y));
    };
    Vec3 to_light;  // from the ground beside the box
    SUBCASE("sun, high") {
        sun(world, {-60, 90, 0});  // shines towards -x and down
        to_light = {1, std::tan(to_radians(60.0f)), 0};
    }
    SUBCASE("sun, low") {
        sun(world, {-20, 90, 0});
        to_light = {1, std::tan(to_radians(20.0f)), 0};
    }
    SUBCASE("spot") {
        const Entity e = world.add({4, 4, 0}, {-45, 90, 0});
        world.registry.add(e, SpotLight{.color = {},
                                        .intensity = 100,
                                        .range = 30,
                                        .inner_angle = 40,
                                        .outer_angle = 50,
                                        .cast_shadows = true});
        to_light = {4.6f, 4, 0};
    }
    SUBCASE("point") {
        const Entity e = world.add({3, 3, 0});
        world.registry.add(e, PointLight{.color = {}, .intensity = 60, .range = 30, .cast_shadows = true});
        to_light = {3.6f, 3, 0};
    }
    world.draw();
    const Picture with = world.lit();
    world.registry.get<MeshRenderer>(box).cast_shadows = false;
    world.draw();
    const Picture without = world.lit();
    CHECK(world.renderer->stats().shadow_maps > 0);

    // The shadow of the upper edge of the box ends here; it begins at the box without a gap.
    const float reach = 0.5f + to_light.x / to_light.y;
    const float shadow_end = reach > 2.5f ? -2.5f : -reach;
    for (float x = -0.53f; x > shadow_end + 0.15f; x -= 0.05f) {
        CAPTURE(x);
        CHECK(pixel(with, {x, 0, 0}) < 0.02f * pixel(without, {x, 0, 0}));
    }
    // In the light nothing is darker than without shadows.
    int checked = 0;
    for (float z = -3; z < 1.5f; z += 0.04f) {
        for (float x = -2.5f; x < 4; x += 0.04f) {
            if (std::abs(x) < 1.0f && std::abs(z) < 1.2f) continue;
            if (x < 0 && std::abs(z) < 2.0f) continue;
            const float a = pixel(with, {x, 0, z}), b = pixel(without, {x, 0, z});
            if (a < 0.97f * b) FAIL_CHECK("stripe at ", x, ", ", z, ": ", a, " and ", b);
            ++checked;
        }
    }
    CHECK(checked > 3000);
    // The lit top and side of the box itself.
    CHECK(pixel(with, {0.2f, 1, 0}) > 0.97f * pixel(without, {0.2f, 1, 0}));

    world.registry.get<MeshRenderer>(box).cast_shadows = true;
    world.registry.view<MeshRenderer>().each([](MeshRenderer& m) { m.receive_shadows = false; });
    world.draw();
    CHECK(difference(world.lit(), without) < 1e-4f);
}

TEST_CASE("fog, ambient occlusion and the sky") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d, 160, 120);
    Environment& environment = world.dark();
    SUBCASE("fog") {
        environment.sky_color = {255, 255, 255, 255};
        environment.sky_intensity = 1;
        environment.fog_color = {255, 0, 0, 255};
        environment.fog_density = 0.1f;
        environment.fog_start = 2;
        world.shape(MeshShape::Box, {0, 0, -0.5f}, {3, 3, 1});  // black without light
        world.look({0, 0, 7}, {});
        world.draw();
        const Vec3 c = world.lit().at(kX, kY);
        CHECK(c.x == doctest::Approx(1.0f - std::exp(-0.5f)).epsilon(0.01));
        CHECK(c.y < 0.001f);
        // Straight up there is little fog, at the horizon much.
        world.look({0, 0, 7}, {0, 100, 6.9f});
        world.draw();
        const Vec3 up = world.lit().at(kX, kY);
        CHECK(up.y == doctest::Approx(std::exp(-0.1f * 28)).epsilon(0.01));
    }
    SUBCASE("occlusion darkens a corner and not an open floor") {
        environment.sky_color = {255, 255, 255, 255};
        environment.sky_intensity = 1;
        environment.ambient_intensity = 1;
        RenderSettings3D settings = plain_settings();
        settings.ambient_occlusion = true;
        world.renderer->set_settings(settings);
        world.shape(MeshShape::Plane, {}, {20, 1, 20});
        world.shape(MeshShape::Box, {0, 1, -1}, {6, 2, 1});
        world.look({0, 3, 4}, {0, 0, 0});
        world.draw();
        const Picture p = world.lit();
        const auto at = [&](Vec3 v) {
            const Vec2 s = *world.view.world_to_screen(v);
            return p.gray(static_cast<int>(s.x), static_cast<int>(s.y));
        };
        CHECK(at({0, 0, 1.2f}) > 0.96f);
        for (const int x : {0, 1, 158, 159})  // also at the edges of the picture
            CHECK(p.gray(x, 110) > 0.94f);
        CHECK(p.gray(kX, 119) > 0.94f);
        CHECK(at({0, 0, -0.45f}) < 0.75f);
        CHECK(at({0, 0, -0.45f}) > 0.3f);
        CHECK(at({0, 0, -0.2f}) > at({0, 0, -0.45f}));
    }
    SUBCASE("a picture of the sky is where it should be") {
        world.image("sky", [] {
            // Forward is the middle: green. Right of it: blue. Left: red. Behind: black.
            return Result<ImageData>(make_image(64, 32, ImageUsage::Color, [](int x, int) {
                const int quarter = ((x + 8) % 64) / 16;
                return quarter == 2   ? Color{0, 255, 0}
                       : quarter == 3 ? Color{0, 0, 255}
                       : quarter == 1 ? Color{255, 0, 0}
                                      : Color{0, 0, 0};
            }));
        });
        world.open_assets();
        environment.sky = SkyKind::Texture;
        environment.sky_texture = AssetId("sky");
        environment.sky_intensity = 2;
        environment.ambient_intensity = 1;
        world.assets.load_now<ImageData>(AssetId("sky"));
        world.look({}, {0, 0, -1});
        world.draw();
        CHECK(length(world.lit().at(kX, kY) - Vec3{0, 2, 0}) < 0.01f);
        world.look({}, {1, 0, 0});
        world.draw();
        CHECK(length(world.lit().at(kX, kY) - Vec3{0, 0, 2}) < 0.01f);
        // Turned by 90 degrees about y, what was in front is now on the left.
        world.registry.view<Environment>().each([](Environment& e) { e.sky_rotation = 90; });
        world.look({}, {-1, 0, 0});
        world.draw();
        CHECK(length(world.lit().at(kX, kY) - Vec3{0, 2, 0}) < 0.01f);
    }
}

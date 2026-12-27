// Geometry, materials and assets.
#include <algorithm>
#include <cmath>

#include "maze/render3d/gpu_renderer_2d.hpp"
#include "scene_extract.hpp"
#include "scene_support.hpp"

using namespace maze;
using namespace maze::test3d;

namespace {

constexpr int kX = 80, kY = 60;  // middle of the picture

// Colours that do not depend on light.
std::function<Result<MaterialData>()> glowing(Vec3 color, float alpha = 1, AlphaMode mode = AlphaMode::Opaque) {
    return [=] {
        MaterialData m = make_material({0, 0, 0, 255}, 0, 1);
        m.base_color.w = alpha;
        m.emissive = color;
        m.alpha_mode = mode;
        return Result<MaterialData>(m);
    };
}
bool near(Vec3 a, Vec3 b, float tolerance = 0.01f) { return length(a - b) < tolerance; }

ImageRef embedded(ImageData image) {
    ImageRef ref;
    ref.embedded = std::make_shared<const ImageData>(std::move(image));
    return ref;
}

// One triangle in the plane z = 0 that covers the origin, front side to +z.
ModelData triangle() {
    ModelData model;
    MeshPart part;
    for (const Vec3 p : {Vec3{-1, -1, 0}, Vec3{1, -1, 0}, Vec3{0, 1.5f, 0}}) {
        Vertex v;
        v.position = p;
        v.normal = {0, 0, 1};
        v.tangent = {1, 0, 0, 1};
        part.vertices.push_back(v);
        part.bounds.include(p);
    }
    part.indices = {0, 1, 2};
    part.lods = {{.first_index = 0, .index_count = 3, .error = 0}};
    part.material = 0;
    model.bounds = part.bounds;
    model.meshes.push_back({.name = "t", .parts = {part}, .bounds = part.bounds});
    model.nodes = {{.name = "t", .parent = -1, .local = {}, .mesh = 0, .skin = -1}};
    model.materials = {glowing({0, 1, 0})().value()};
    return model;
}

}  // namespace

TEST_CASE("front sides, mirrored objects and double sided materials") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    bool double_sided = false;
    world.model("t", [&] {
        ModelData m = triangle();
        m.materials[0].double_sided = double_sided;
        return Result<ModelData>(m);
    });
    world.open_assets();
    const Entity e = world.add({});
    world.registry.add(e, model_renderer("t"));
    const auto shows = [&](Vec3 from) {
        world.look(from, {});
        world.draw();
        return world.lit().at(kX, kY).y > 0.5f;
    };
    world.assets.load_now<ModelData>(AssetId("t"));
    CHECK(shows({0, 0, 3}));
    CHECK_FALSE(shows({0, 0, -3}));
    world.registry.get<Transform>(e).scale = {-1, 1, 1};
    world.registry.get<PreviousTransform>(e).value.scale = {-1, 1, 1};
    CHECK(shows({0, 0, 3}));
    CHECK_FALSE(shows({0, 0, -3}));

    double_sided = true;  // also a test of hot reload
    world.assets.reload(AssetId("t"));
    world.assets.wait_all();
    CHECK(shows({0, 0, 3}));
    CHECK(shows({0, 0, -3}));
    world.registry.get<MeshRenderer>(e).visible = false;
    CHECK_FALSE(shows({0, 0, 3}));
}

TEST_CASE("light on mirrored and unevenly scaled objects comes from the right side") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    const Entity sun = world.add({}, {0, -90, 0});  // shines towards +x
    world.registry.add(sun, DirectionalLight{.color = {}, .intensity = 3, .cast_shadows = false});
    const Entity ball = world.shape(MeshShape::Sphere, {}, {2, 2, 2});
    world.look({0, 0, 4}, {});
    for (const Vec3 scale : {Vec3{2, 2, 2}, Vec3{-2, 2, 2}, Vec3{2, 1, 2}, Vec3{-2, -1, -2}}) {
        world.registry.get<Transform>(ball).scale = scale;
        world.registry.get<PreviousTransform>(ball).value.scale = scale;
        world.draw();
        const Picture p = world.lit();
        CHECK(p.gray(kX - 15, kY) > 0.2f);
        CHECK(p.gray(kX + 15, kY) == 0.0f);
    }
}

TEST_CASE("holes, glass and tint") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    world.material("back", glowing({1, 1, 1}));
    world.material("red_glass", glowing({1, 0, 0}, 0.5f, AlphaMode::Blend));
    world.material("green_glass", glowing({0, 1, 0}, 0.5f, AlphaMode::Blend));
    world.material("holes", [] {
        MaterialData m = glowing({0, 0, 1}, 1, AlphaMode::Mask)().value();
        ImageData image = make_image(2, 1, ImageUsage::Color, [](int x, int) {
            return Color{255, 255, 255, static_cast<std::uint8_t>(x * 255)};
        });
        image.filter = ImageFilter::Nearest;
        m.base_color_image = embedded(std::move(image));
        return Result<MaterialData>(m);
    });
    world.open_assets();
    for (const char* id : {"back", "red_glass", "green_glass", "holes"})
        world.assets.load_now<MaterialData>(AssetId(id));
    world.shape(MeshShape::Box, {0, 0, -3}, {10, 10, 1}, "back");
    world.look({0, 0, 5}, {});
    SUBCASE("glass is drawn from back to front, whatever the order in the scene") {
        world.shape(MeshShape::Box, {0, 0, 1}, {2, 2, 0.1f}, "green_glass");
        world.shape(MeshShape::Box, {0, 0, 0}, {4, 4, 0.1f}, "red_glass");
        world.draw();
        const Picture p = world.lit();
        CHECK(near(p.at(kX, kY), {0.5f, 0.75f, 0.25f}));
        CHECK(near(p.at(kX + 33, kY), {1, 0.5f, 0.5f}));
    }
    SUBCASE("holes") {
        world.shape(MeshShape::Box, {0, 0, 0}, {4, 4, 1}, "holes");
        world.draw();
        const Picture p = world.lit();
        CHECK(near(p.at(kX - 10, kY), {1, 1, 1}));
        CHECK(near(p.at(kX + 10, kY), {0, 0, 1}));
    }
    SUBCASE("a colour with alpha makes a solid thing transparent") {
        const Entity e = world.shape(MeshShape::Box, {0, 0, 0}, {2, 2, 1});
        world.registry.get<MeshRenderer>(e).color = {255, 255, 255, 51};
        world.draw();
        CHECK(near(world.lit().at(kX, kY), {0.8f, 0.8f, 0.8f}));
    }
}

TEST_CASE("pictures: colour space, direction, wrap, UV transform and mip levels") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    world.material("picture", [] {
        MaterialData m = glowing({1, 1, 1})().value();
        ImageData image = make_image(64, 64, ImageUsage::Color, [](int x, int y) {
            return y < 32 ? (x < 32 ? Color{255, 0, 0} : Color{0, 255, 0})
                          : (x < 32 ? Color{0, 0, 255} : Color{188, 188, 188});
        });
        m.emissive_image = embedded(std::move(image));
        return Result<MaterialData>(m);
    });
    world.material("fine", [] {
        MaterialData m = glowing({1, 1, 1})().value();
        m.emissive_image = embedded(make_image(64, 64, ImageUsage::Color, [](int x, int y) {
            return (x + y) % 2 ? Color{255, 255, 255} : Color{0, 0, 0};
        }));
        m.uv_scale = {8, 8};
        return Result<MaterialData>(m);
    });
    world.material("turned", [] {
        MaterialData m = glowing({1, 1, 1})().value();
        m.emissive_image = embedded(
            make_image(2, 1, ImageUsage::Color, [](int x, int) { return x ? Color{255, 255, 255} : Color{0, 0, 0}; }));
        m.emissive_image.embedded = [&] {
            ImageData image = *m.emissive_image.embedded;
            image.filter = ImageFilter::Nearest;
            return std::make_shared<const ImageData>(image);
        }();
        m.uv_rotation = 90;
        return Result<MaterialData>(m);
    });
    world.open_assets();
    for (const char* id : {"picture", "fine", "turned"})
        world.assets.load_now<MaterialData>(AssetId(id));
    const Entity e = world.shape(MeshShape::Box, {}, {2, 2, 2}, "picture");
    world.look({0, 0, 4}, {});
    world.draw();
    Picture p = world.lit();
    CHECK(near(p.at(kX - 10, kY - 10), {1, 0, 0}));
    CHECK(near(p.at(kX + 10, kY - 10), {0, 1, 0}));
    CHECK(near(p.at(kX - 10, kY + 10), {0, 0, 1}));
    CHECK(p.at(kX + 10, kY + 10).x == doctest::Approx(0.503).epsilon(0.02));  // 188 in sRGB is half as bright

    // Far away, a fine pattern becomes the mean of the light, not of the stored numbers.
    world.registry.get<MeshRenderer>(e).materials = {AssetId("fine")};
    world.look({0, 0, 12}, {});
    world.draw();
    CHECK(world.lit().at(kX, kY).x == doctest::Approx(0.5).epsilon(0.05));

    // The same as transform_uv.
    world.registry.get<MeshRenderer>(e).materials = {AssetId("turned")};
    world.look({0, 0, 4}, {});
    world.draw();
    p = world.lit();
    const AssetHandle<MaterialData> turned = world.assets.load<MaterialData>(AssetId("turned"));
    for (const Vec2 uv : {Vec2{0.25f, 0.25f}, Vec2{0.75f, 0.25f}, Vec2{0.25f, 0.75f}, Vec2{0.75f, 0.75f}}) {
        const float u = transform_uv(*turned, uv).x;
        const float expected = u - std::floor(u) >= 0.5f ? 1.0f : 0.0f;
        const auto offset = [](float v) { return static_cast<int>((v - 0.5f) * 40); };
        CHECK(p.at(kX + offset(uv.x), kY + offset(uv.y)).x == doctest::Approx(expected));
    }
}

TEST_CASE("normal maps tilt towards the light in the picture") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    // The left half leans to the left, the right half to the upper side.
    world.material("bumps", [] {
        MaterialData m = make_material({}, 0, 1);
        m.normal_image = embedded(make_image(64, 64, ImageUsage::Normal, [](int x, int) {
            return x < 32 ? Color{37, 128, 218} : Color{128, 218, 218};
        }));
        return Result<MaterialData>(m);
    });
    world.open_assets();
    world.assets.load_now<MaterialData>(AssetId("bumps"));
    world.shape(MeshShape::Box, {}, {2, 2, 2}, "bumps");
    const Entity sun = world.add({});
    world.registry.add(sun, DirectionalLight{.color = {}, .intensity = 3, .cast_shadows = false});
    world.look({0, 0, 4}, {});
    const auto light_from = [&](Vec3 rotation) {
        world.registry.get<Transform>(sun).rotation = rotation;
        world.registry.get<PreviousTransform>(sun).value.rotation = rotation;
        world.draw();
        return world.lit();
    };
    const Picture front = light_from({0, 0, 0});
    const Picture left = light_from({0, -45, 0});
    const Picture right = light_from({0, 45, 0});
    const Picture above = light_from({-45, 0, 0});
    const Picture below = light_from({45, 0, 0});
    CHECK(front.gray(kX - 10, kY) == doctest::Approx(front.gray(kX + 10, kY)).epsilon(0.03));
    CHECK(left.gray(kX - 10, kY) > 5 * right.gray(kX - 10, kY));
    CHECK(above.gray(kX + 10, kY) > 5 * below.gray(kX + 10, kY));
    CHECK(left.gray(kX + 10, kY) == doctest::Approx(right.gray(kX + 10, kY)).epsilon(0.03));
}

TEST_CASE("equal things are one draw call, and what is outside is not drawn") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    for (int i = 0; i < 500; ++i)
        world.shape(MeshShape::Box, {static_cast<float>(i % 25 - 12), static_cast<float>(i / 25 - 10), -20},
                    {0.5f, 0.5f, 0.5f});
    for (int i = 0; i < 100; ++i)
        world.shape(MeshShape::Box, {static_cast<float>(i - 50), 0, 20});  // behind the camera
    world.look({0, 0, 5}, {});
    world.draw();
    const RenderStats3D& stats = world.renderer->stats();
    CHECK(stats.objects == 500);
    CHECK(stats.culled == 100);
    CHECK(stats.draw_calls <= 4);  // depth and light, with at most two levels of detail
    CHECK(stats.triangles == 500 * 12 * 2);
    const Entity sun = world.add({}, {-90, 0, 0});
    world.registry.add(sun, DirectionalLight{});
    world.draw();
    CHECK(stats.shadow_maps == 4);
    CHECK(stats.draw_calls <= 8);
}

TEST_CASE("an offset moves only the picture, with the entity's turn and scale") {
    gpu::Device* d = device();
    if (!d) return;
    // The same places without an offset, and with one.
    const auto picture = [&](bool offset) {
        World world(*d);
        world.dark();
        world.registry.add(world.add({}, {-40, 30, 0}), DirectionalLight{});
        const Entity turned = world.shape(MeshShape::Box, offset ? Vec3{-1, 0, 0} : Vec3{-1, 1, 0}, {0.5f, 2, 1});
        const Entity rolled = world.shape(MeshShape::Capsule, offset ? Vec3{1.5f, 0, 0} : Vec3{1, 0, 0});
        world.registry.get<Transform>(rolled).rotation.z = 90;
        if (offset) {
            world.registry.get<MeshRenderer>(turned).offset = {0, 0.5f, 0};
            world.registry.get<MeshRenderer>(rolled).offset = {0, 0.5f, 0};
        }
        world.look({0, 1, 6}, {0, 1, 0});
        world.draw(40);  // also after they stand still on the graphics card
        return world.lit();
    };
    const Picture plain = picture(false);
    CHECK(*std::ranges::max_element(plain.pixels) > std::array<float, 4>{0.1f, 0, 0, 0});  // there is something to see
    CHECK(difference(plain, picture(true)) < 0.0005f);
}

TEST_CASE("things that are far away use a simpler mesh") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    world.shape(MeshShape::Sphere, {});
    world.renderer->set_settings([] {
        RenderSettings3D s = plain_settings();
        s.lod_pixels = 0.05f;
        return s;
    }());
    world.look({0, 0, 1.5f}, {});
    world.draw();
    const std::uint64_t close = world.renderer->stats().triangles;
    CHECK(close == shape_mesh(MeshShape::Sphere).parts[0].lods[0].index_count / 3 * 2);
    world.look({0, 0, 60}, {});
    world.draw();
    CHECK(world.renderer->stats().triangles <= close / 4);
}

TEST_CASE("missing and late assets") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    bool broken = true;
    world.material("m", [&]() -> Result<MaterialData> {
        if (broken) return Error{"broken for the test"};
        return glowing({0, 1, 0})();
    });
    world.model("bad", []() -> Result<ModelData> { return Error{"broken for the test"}; });
    world.image("bad_picture", []() -> Result<ImageData> { return Error{"broken for the test"}; });
    world.material("no_picture", [&] {
        MaterialData m = make_material({}, 0, 1);
        m.base_color_image.asset = AssetId("bad_picture");
        m.base_color_image.handle = world.assets.load_now<ImageData>(AssetId("bad_picture"));
        return Result<MaterialData>(m);
    });
    world.open_assets();
    const Entity e = world.shape(MeshShape::Box, {}, {2, 2, 2}, "m");
    world.look({0, 0, 4}, {});
    world.draw();  // still loading: not there
    world.assets.wait_all();
    world.draw();
    CHECK(near(world.lit().at(kX, kY), {1, 0, 1}));
    broken = false;
    world.assets.reload(AssetId("m"));
    world.assets.wait_all();
    world.draw();
    CHECK(near(world.lit().at(kX, kY), {0, 1, 0}));
    world.registry.get<MeshRenderer>(e) = model_renderer("bad");
    world.assets.load_now<ModelData>(AssetId("bad"));
    world.draw();
    CHECK(near(world.lit().at(kX, kY), {1, 0, 1}));
    world.registry.get<MeshRenderer>(e) = MeshRenderer{};  // no model at all
    world.draw();
    CHECK(near(world.lit().at(kX, kY), {}));
}

TEST_CASE("a skeleton moves the mesh, its box and its shadow") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    world.model("rod", [] {
        ModelData m = bending_rod(2, 0.4f);
        m.materials = {glowing({0, 1, 0})().value()};
        m.meshes[0].parts[0].material = 0;
        return Result<ModelData>(m);
    });
    world.open_assets();
    world.assets.load_now<ModelData>(AssetId("rod"));
    const Entity e = world.add({});
    world.registry.add(e, model_renderer("rod"));
    world.look({0, 1, 6}, {0, 1, 0});
    const auto at = [&](Vec3 v) {
        const Vec2 s = *world.view.world_to_screen(v);
        return world.lit().at(static_cast<int>(s.x), static_cast<int>(s.y)).y > 0.5f;
    };
    world.draw();
    CHECK(at({0, 1.8f, 0}));  // straight: the pose of the file
    CHECK_FALSE(at({0.8f, 1, 0}));
    const std::vector<Mat4> bent{Mat4{}, Mat4{}, Mat4::trs({0, 1, 0}, Quat::from_euler({0, 0, -90}), {1, 1, 1})};
    world.node_matrices = [&](Entity) { return std::span<const Mat4>(bent); };
    world.draw();
    CHECK_FALSE(at({0, 1.8f, 0}));
    CHECK(at({0.8f, 1, 0}));
    CHECK(at({0, 0.3f, 0}));
    // Only the bent part is in the picture.
    world.look({0.9f, 1, 1.5f}, {0.9f, 1, 0}, 20);
    world.draw();
    CHECK(world.renderer->stats().objects == 1);
    CHECK(world.lit().at(kX, kY).y > 0.5f);
}

TEST_CASE("the maps of the sun move in whole pixels and cover the view") {
    const RenderSettings3D settings;
    const Vec3 to_light = normalize(Vec3{0.3f, 0.8f, 0.2f});
    std::array<float, scene::kMaxCascades> first{};
    std::array<Vec2, scene::kMaxCascades> place{};
    const Vec3 fixed{3.1f, 0.4f, -2.7f};
    for (int step = 0; step < 50; ++step) {
        const float t = static_cast<float>(step);
        const Pose camera{{0.013f * t, 1.7f, 0.007f * t}, Quat::from_euler({-10, 3.7f * t, 0}), {1, 1, 1}};
        const View3D view = View3D::perspective(camera, 60, 0.1f, {1920, 1080});
        const scene::ExtractView v = scene::make_view(view, 1920, 1080);
        CHECK(v.near_plane == doctest::Approx(0.1f));
        std::array<float, scene::kMaxCascades> texels{};
        const std::vector<scene::ShadowMap> maps = scene::make_cascades(v, to_light, settings, texels);
        REQUIRE(maps.size() == 4);
        if (step == 0) first = texels;
        for (std::size_t i = 0; i < 4; ++i) {
            CHECK(texels[i] == first[i]);
            const Vec3 p = transform_point(maps[i].view_projection, fixed);
            const Vec2 pixel{p.x * 1024, p.y * 1024};
            if (step == 0) place[i] = pixel;
            const Vec2 moved = pixel - place[i];
            CHECK(std::abs(moved.x - std::round(moved.x)) < 0.02f);
            CHECK(std::abs(moved.y - std::round(moved.y)) < 0.02f);
        }
        CHECK(texels[0] < 0.02f);
        // Every place in the view, up to the end, is inside of one of the maps.
        for (const float depth : {0.2f, 1.0f, 3.0f, 10.0f, 30.0f, 60.0f, 99.0f}) {
            for (const Vec2 corner : {Vec2{1, 1}, Vec2{1919, 1}, Vec2{1, 1079}, Vec2{960, 540}}) {
                const Ray ray = view.screen_to_ray(corner);
                const Vec3 at = view.position + ray.direction * (depth / dot(ray.direction, v.forward));
                const bool covered = std::ranges::any_of(maps, [&](const scene::ShadowMap& m) {
                    const Vec3 p = transform_point(m.view_projection, at);
                    return std::abs(p.x) < 0.995f && std::abs(p.y) < 0.995f && p.z > 0 && p.z < 1;
                });
                CHECK(covered);
            }
        }
    }
}

TEST_CASE("temporal anti-aliasing: still pictures get smooth edges and keep their brightness") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark().sky_color = {128, 128, 128, 255};
    world.registry.view<Environment>().each([](Environment& e) { e.sky_intensity = 1; });
    world.material("white", glowing({1, 1, 1}));
    world.open_assets();
    world.assets.load_now<MaterialData>(AssetId("white"));
    const Entity box = world.shape(MeshShape::Box, {}, {2, 2, 0.1f}, "white");
    world.registry.get<Transform>(box).rotation =
        world.registry.get<PreviousTransform>(box).value.rotation = {0, 0, 10};
    world.look({0, 0, 5}, {});
    world.draw();
    const Picture hard = world.finished();
    RenderSettings3D settings = plain_settings();
    settings.anti_aliasing = AntiAliasing3D::Temporal;
    world.renderer->set_settings(settings);
    world.draw(32);
    const Picture smooth = world.finished();
    const auto between = [](const Picture& p) {
        int n = 0;
        for (int i = 0; i < p.width * p.height; ++i) {
            const float v = p.gray(i % p.width, i / p.width);
            n += v > 0.56f && v < 0.94f;
        }
        return n;
    };
    CHECK(between(hard) == 0);
    CHECK(between(smooth) > 70);
    CHECK(smooth.gray(kX, kY) == doctest::Approx(1.0).epsilon(0.01));
    CHECK(smooth.gray(5, 5) == doctest::Approx(hard.gray(5, 5)).epsilon(0.01));
    CHECK(difference(hard, smooth) < 0.01f);

    settings.anti_aliasing = AntiAliasing3D::Fast;
    world.renderer->set_settings(settings);
    world.draw();
    CHECK(between(world.finished()) > 60);
    CHECK(difference(hard, world.finished()) < 0.01f);
}

TEST_CASE("temporal anti-aliasing: moving things leave no traces") {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings = plain_settings();
    settings.anti_aliasing = AntiAliasing3D::Temporal;
    World world(*d, 160, 120, settings);
    world.dark();
    world.material("white", glowing({1, 1, 1}));
    world.model("rod", [] {
        ModelData m = bending_rod(2, 0.5f);
        m.materials = {glowing({1, 1, 1})().value()};
        m.meshes[0].parts[0].material = 0;
        return Result<ModelData>(m);
    });
    world.open_assets();
    world.assets.load_now<MaterialData>(AssetId("white"));
    world.assets.load_now<ModelData>(AssetId("rod"));
    world.look({0, 0, 5}, {});
    std::vector<Mat4> pose(3);
    world.node_matrices = [&](Entity) { return std::span<const Mat4>(pose); };
    Entity e;
    const auto place = [&](Vec3 p) {
        world.registry.get<Transform>(e).position = p;
        world.registry.get<PreviousTransform>(e).value.position = p;
    };
    SUBCASE("an object") {
        e = world.shape(MeshShape::Box, {-1.5f, 0, 0}, {0.8f, 0.8f, 0.8f}, "white");
        world.before_frame = [&](int i) { place({-1.5f + 0.1f * static_cast<float>(i), 0, 0}); };
    }
    SUBCASE("a skeleton") {
        e = world.add({0, -1, 0});
        world.registry.add(e, model_renderer("rod"));
        world.before_frame = [&](int i) {
            const float angle = 60.0f - 4.0f * static_cast<float>(i);
            pose[1] = Mat4::rotation(Quat::from_euler({0, 0, angle}));
            pose[2] = pose[1] * Mat4::translation({0, 1, 0});
        };
    }
    SUBCASE("the camera") {
        e = world.shape(MeshShape::Box, {}, {0.8f, 0.8f, 0.8f}, "white");
        world.before_frame = [&](int i) {
            world.look({0.1f * static_cast<float>(i) - 1.5f, 0, 5}, {0.1f * static_cast<float>(i) - 1.5f, 0, 0});
        };
    }
    world.draw(30);
    const Picture with = world.finished();
    settings.anti_aliasing = AntiAliasing3D::None;
    world.renderer->set_settings(settings);
    world.before_frame = {};
    world.draw();
    const Picture sharp = world.finished();
    // Only the pixels along the edges differ.
    int wrong = 0;
    for (int y = 2; y < 118; ++y) {
        for (int x = 2; x < 158; ++x) {
            float low = 1, high = 0;
            for (int j = -2; j <= 2; ++j) {
                for (int i = -2; i <= 2; ++i) {
                    low = std::min(low, sharp.gray(x + i, y + j));
                    high = std::max(high, sharp.gray(x + i, y + j));
                }
            }
            const float v = with.gray(x, y);
            wrong += v < low - 0.05f || v > high + 0.05f;
        }
    }
    CHECK(wrong == 0);
    CHECK(difference(with, sharp) < 0.03f);
    CHECK(difference(with, sharp) > 0);
}

TEST_CASE("every quality draws, also after changes of size") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d, 200, 112);
    Environment& environment = world.dark();
    environment.sky_intensity = 1;
    environment.ambient_intensity = 1;
    environment.sky_color = {100, 150, 200, 255};
    world.shape(MeshShape::Plane, {}, {20, 1, 20});
    world.shape(MeshShape::Box, {0, 0.5f, 0});
    const Entity sun = world.add({}, {-50, 30, 0});
    world.registry.add(sun, DirectionalLight{});
    const Entity lamp = world.add({1, 2, 1});
    world.registry.add(lamp, PointLight{.color = {}, .cast_shadows = true});
    world.look({0, 2, 5}, {});
    std::vector<Picture> pictures;
    for (const Quality3D quality : {Quality3D::High, Quality3D::Medium, Quality3D::Low}) {
        for (const ToneMapping tone : {ToneMapping::Aces, ToneMapping::Agx}) {
            world.registry.view<Environment>().each([&](Environment& e) { e.tone_mapping = tone; });
            world.renderer->set_settings(RenderSettings3D::preset(quality));
            world.draw(12);
            pictures.push_back(world.finished());
        }
    }
    CHECK(difference(pictures[0], pictures[2]) < 0.02f);
    CHECK(difference(pictures[0], pictures[4]) < 0.05f);
    CHECK(difference(pictures[0], pictures[1]) > 0.02f);
    RenderSettings3D settings;
    for (const float scale : {0.5f, 2.0f}) {
        settings.render_scale = scale;
        world.renderer->set_settings(settings);
        world.draw(3);
    }
    settings.shadow_size = settings.local_shadow_size = 0;
    settings.max_lights = 0;
    world.renderer->set_settings(settings);
    world.draw(2);
    CHECK(world.renderer->stats().shadow_maps == 0);
}

TEST_CASE("orthographic cameras") {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings = plain_settings();
    settings.ambient_occlusion = true;
    World world(*d, 160, 120, settings);
    world.dark();
    world.shape(MeshShape::Plane, {}, {20, 1, 20});
    world.shape(MeshShape::Box, {2, 0.5f, 0});
    const Entity sun = world.add({}, {-90, 0, 0});
    world.registry.add(sun, DirectionalLight{.color = {}, .intensity = kPi, .cast_shadows = true});
    const Entity lamp = world.add({-2, 1, 0});
    world.registry.add(lamp, PointLight{.color = {}, .intensity = kPi, .range = 1.8f});
    world.view = View3D::orthographic({{0, 5, 0}, Quat::from_euler({-90, 0, 0}), {1, 1, 1}}, 6, 0.1f, 50, {160, 120});
    world.draw();
    const Picture p = world.lit();
    CHECK(p.gray(kX, kY) == doctest::Approx(1.0).epsilon(0.03));
    CHECK(p.gray(kX - 40, kY) > 1.6f);  // 20 pixels per metre: under the lamp
    CHECK(p.gray(kX + 40, kY) == doctest::Approx(1.0).epsilon(0.03));  // the top of the box
}

TEST_CASE("into the picture of the 2D renderer, with 2D and debug lines on top") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d, 160, 120);
    world.dark();
    world.material("green", glowing({0, 1, 0}));
    world.open_assets();
    world.assets.load_now<MaterialData>(AssetId("green"));
    world.shape(MeshShape::Box, {}, {2, 2, 2}, "green");
    world.look({0, 0, 4}, {});
    std::unique_ptr<Renderer2D> two =
        must(create_gpu_renderer_2d(*d, nullptr, {.virtual_width = 160, .virtual_height = 120}));
    two->begin_frame({255, 0, 0, 255});
    world.renderer->debug_line({-5, 0, 1.01f}, {5, 0, 1.01f}, {0, 0, 255, 255});
    world.renderer->draw(world.registry, world.view, 1, *two);
    two->fill_rect({0, 0, 20, 20}, 0, {255, 255, 0, 255});
    const Image image = must(two->read_pixels());
    two->present();
    const auto at = [&](int x, int y) {
        const std::size_t i = (static_cast<std::size_t>(y) * 160 + static_cast<std::size_t>(x)) * 4;
        return std::array<int, 3>{image.rgba[i], image.rgba[i + 1], image.rgba[i + 2]};
    };
    CHECK(at(kX, kY - 15) == std::array<int, 3>{0, 255, 0});
    CHECK(at(5, 5) == std::array<int, 3>{255, 255, 0});
    CHECK(at(5, 110)[0] <= 1);  // the sky covers the clear colour
    bool line = false;
    for (int y = kY - 2; y <= kY + 2; ++y)
        line |= at(kX, y)[2] == 255;
    CHECK(line);
}

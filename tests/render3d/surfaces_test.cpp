// Materials beyond glTF: skin, hair, eyes, cloth, leaves, clear coats, layers of a ground, holes made of noise, and
// things that dissolve.
#include <algorithm>
#include <cmath>
#include <numeric>

#include "scene_support.hpp"

using namespace maze;
using namespace maze::test3d;

namespace {

constexpr int kX = 80, kY = 60;  // middle of the picture

ImageRef embedded(ImageData image) {
    ImageRef ref;
    ref.embedded = std::make_shared<const ImageData>(std::move(image));
    return ref;
}
float brightness(const Picture& p, int x0, int y0, int x1, int y1) {
    double sum = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            sum += static_cast<double>(p.gray(x, y));
    return static_cast<float>(sum / ((x1 - x0) * (y1 - y0)));
}

// A ball that fills most of the picture, or a card, in the light of a sun.
struct Studio {
    World world;
    Entity thing, sun;
    explicit Studio(gpu::Device& d, RenderSettings3D settings = plain_settings()) : world(d, 160, 120, settings) {}
    void open(std::initializer_list<const char*> ids) {
        world.open_assets();
        for (const char* id : ids)
            world.assets.load_now<MaterialData>(AssetId(id));
        thing = world.shape(MeshShape::Sphere, {});
        sun = world.add({});
        world.registry.add(sun, DirectionalLight{.color = {}, .intensity = 3, .cast_shadows = false});
        world.look({0, 0, 1.3f}, {}, 50);
    }
    Picture with(const char* material, int frames = 1) {
        world.registry.get<MeshRenderer>(thing).materials = {AssetId(material)};
        world.draw(frames);
        return world.lit();
    }
    // (0, 0, 0): from the camera onto the thing.
    void light(Vec3 rotation) {
        world.registry.get<Transform>(sun).rotation = rotation;
        world.registry.get<PreviousTransform>(sun).value.rotation = rotation;
    }
};

}  // namespace

TEST_CASE("a kind of surface without its own values looks like glTF") {
    gpu::Device* d = device();
    if (!d) return;
    Studio s(*d);
    s.world.material("plain", [] { return Result<MaterialData>(make_material({200, 120, 60}, 0, 0.5f)); });
    s.world.material("cloth", [] {
        MaterialData m = make_material({200, 120, 60}, 0, 0.5f);
        m.kind = MaterialKind::Cloth;
        return Result<MaterialData>(m);
    });
    s.world.material("ground", [] {
        MaterialData m = make_material({200, 120, 60}, 0, 0.5f);
        m.kind = MaterialKind::Ground;
        m.layers.resize(1);
        return Result<MaterialData>(m);
    });
    s.open({"plain", "cloth", "ground"});
    s.light({-30, 40, 0});
    const Picture plain = s.with("plain");
    CHECK(plain.gray(kX - 10, kY - 10) > 0.1f);
    CHECK(difference(plain, s.with("cloth")) < 0.0005f);
    CHECK(difference(plain, s.with("ground")) < 0.0005f);
}

TEST_CASE("skin: red light goes around the edge of the shadow") {
    gpu::Device* d = device();
    if (!d) return;
    Studio s(*d);
    s.world.dark();
    s.world.material("plain", [] { return Result<MaterialData>(make_material({}, 0, 1)); });
    s.world.material("skin", [] {
        MaterialData m = make_material({}, 0, 1);
        m.kind = MaterialKind::Skin;
        m.scatter_color = {1, 0.1f, 0.03f};
        return Result<MaterialData>(m);
    });
    s.open({"plain", "skin"});
    // A small thing, as light only goes some millimetres: a ball with 2 cm.
    s.world.registry.get<Transform>(s.thing).scale = {0.02f, 0.02f, 0.02f};
    s.world.registry.get<PreviousTransform>(s.thing).value.scale = {0.02f, 0.02f, 0.02f};
    s.world.view = View3D::perspective({{0, 0, 0.026f}, {}, {1, 1, 1}}, 50, 0.001f, {160, 120});
    s.light({0, 90, 0});  // from the right
    const Picture plain = s.with("plain"), skin = s.with("skin");
    const Vec3 behind_the_edge = skin.at(kX - 5, kY);
    CHECK(plain.gray(kX - 5, kY) < 0.001f);
    CHECK(behind_the_edge.x > 0.03f);
    CHECK(behind_the_edge.x > 2 * behind_the_edge.y);
    CHECK(behind_the_edge.y >= behind_the_edge.z);
    // Nothing is given that was not there: the whole ball is about as bright.
    CHECK(brightness(skin, 20, 0, 140, 120) == doctest::Approx(brightness(plain, 20, 0, 140, 120)).epsilon(0.15));
}

TEST_CASE("leaves and thin cloth let light through") {
    gpu::Device* d = device();
    if (!d) return;
    Studio s(*d);
    s.world.dark();
    for (const auto& [id, kind, through] : {std::tuple{"solid", MaterialKind::Foliage, 0.0f},
                                            {"leaf", MaterialKind::Foliage, 1.0f},
                                            {"cloth", MaterialKind::Cloth, 1.0f}}) {
        s.world.material(id, [kind = kind, through = through] {
            MaterialData m = make_material({120, 200, 60}, 0, 1);
            m.kind = kind;
            m.double_sided = true;
            m.translucency = through;
            m.scatter_color = {1, 1, 0.5f};
            return Result<MaterialData>(m);
        });
    }
    s.open({"solid", "leaf", "cloth"});
    MeshRenderer& mesh = s.world.registry.get<MeshRenderer>(s.thing);
    mesh.shape = MeshShape::Plane;
    s.world.registry.get<Transform>(s.thing).rotation =
        s.world.registry.get<PreviousTransform>(s.thing).value.rotation = {90, 0, 0};
    s.world.registry.get<DirectionalLight>(s.sun).cast_shadows = true;  // the leaf must not stand in its own shadow
    s.light({0, 180, 0});  // from behind
    const auto middle = [&](const char* id) { return s.with(id).at(kX, kY); };
    CHECK(middle("solid").y == 0.0f);
    const Vec3 leaf = middle("leaf");
    CHECK(leaf.y > 0.2f);
    CHECK(leaf.y > 2 * leaf.z);
    CHECK(middle("cloth").y > 0.2f);
    // Something else that stands before the light still does.
    s.world.shape(MeshShape::Box, {0, 0, -1}, {4, 4, 0.1f});
    CHECK(middle("leaf").y < 0.01f);
}

TEST_CASE("clear coats and sheen") {
    gpu::Device* d = device();
    if (!d) return;
    Studio s(*d);
    s.world.dark();
    s.world.material("rough", [] { return Result<MaterialData>(make_material({120, 40, 30}, 0, 1)); });
    s.world.material("varnish", [] {
        MaterialData m = make_material({120, 40, 30}, 0, 1);
        m.clear_coat = 1;
        return Result<MaterialData>(m);
    });
    s.world.material("velvet", [] {
        MaterialData m = make_material({120, 40, 30}, 0, 1);
        m.kind = MaterialKind::Cloth;
        m.sheen_color = {0.5f, 0.5f, 0.5f};
        return Result<MaterialData>(m);
    });
    s.open({"rough", "varnish", "velvet"});
    const Picture rough = s.with("rough"), varnish = s.with("varnish"), velvet = s.with("velvet");
    CHECK(varnish.gray(kX, kY) > 5 * rough.gray(kX, kY));  // the sun is mirrored in the middle
    CHECK(varnish.at(kX + 20, kY).x == doctest::Approx(rough.at(kX + 20, kY).x * 0.96f).epsilon(0.03));
    CHECK(velvet.gray(kX, kY) < rough.gray(kX, kY) * 1.15f);
    CHECK(velvet.gray(kX + 47, kY) > 1.5f * rough.gray(kX + 47, kY));  // near the edge
}

TEST_CASE("the highlight of hair is a line across the strands") {
    gpu::Device* d = device();
    if (!d) return;
    Studio s(*d);
    s.world.dark();
    for (const bool along_u : {false, true}) {
        s.world.material(along_u ? "across" : "down", [=] {
            MaterialData m = make_material({30, 20, 15}, 0, 0.3f);
            m.kind = MaterialKind::Hair;
            m.strands_along_u = along_u;
            return Result<MaterialData>(m);
        });
    }
    s.open({"down", "across"});
    // On a ball with strands that run down, the light from the camera makes a level band.
    const Picture down = s.with("down"), across = s.with("across");
    CHECK(down.gray(kX + 25, kY) > 2 * down.gray(kX, kY + 30));
    CHECK(across.gray(kX, kY + 25) > 1.3f * across.gray(kX + 30, kY + 2));
}

TEST_CASE("dark hair stays dark before the sun, with a bright edge") {
    gpu::Device* d = device();
    if (!d) return;
    Studio s(*d);
    s.world.dark();
    s.world.material("skull", [] { return Result<MaterialData>(make_material({0, 0, 0}, 0, 1)); });
    for (const auto& [id, through] : {std::pair{"thick", 0.0f}, {"thin", 1.0f}}) {
        s.world.material(id, [through = through] {
            MaterialData m = make_material({30, 24, 20}, 0, 1);
            m.kind = MaterialKind::Hair;
            m.double_sided = true;
            m.translucency = through;
            return Result<MaterialData>(m);
        });
    }
    s.open({"skull", "thick", "thin"});
    s.world.shape(MeshShape::Sphere, {}, {0.96f, 0.96f, 0.96f}, "skull");
    s.world.registry.get<DirectionalLight>(s.sun).cast_shadows = true;
    const auto mean = [&](const char* id) { return brightness(s.with(id), 30, 10, 130, 110); };
    const float front = mean("thick");
    CHECK(mean("thin") == doctest::Approx(front).epsilon(0.01));  // from the side of the camera it is the same
    s.light({-30, 0, 0});
    CHECK(mean("thin") == doctest::Approx(mean("thick")).epsilon(0.01));
    // Strands on top stand free: the skull does not shade them. Without shadows that is all of the hair, the worst case.
    s.light({-38, 145, 0});  // the sun is behind the head, above it and a little to the side
    s.world.registry.get<DirectionalLight>(s.sun).cast_shadows = false;
    const Picture before_the_sun = s.with("thick");
    const float free = brightness(before_the_sun, 30, 10, 130, 110), thin = mean("thin");
    float edge = 0;
    for (int y = 0; y < kY; ++y)
        for (int x = 0; x < 160; ++x)
            edge = std::max(edge, before_the_sun.gray(x, y));
    s.world.registry.get<DirectionalLight>(s.sun).cast_shadows = true;
    const float shaded = mean("thick");
    MESSAGE("mean: front " << front << ", before the sun " << free << ", thin hair " << thin << ", behind the skull "
                           << shaded << "; edge " << edge);
    CHECK(free < 0.2f * front);
    CHECK(shaded < 0.05f * front);
    CHECK(edge > 5 * free);
    CHECK(thin > 2 * free);
}

TEST_CASE("an eye shows its iris below a clear layer") {
    gpu::Device* d = device();
    if (!d) return;
    Studio s(*d);
    for (const float depth : {0.0f, 0.8f}) {
        s.world.material(depth > 0 ? "deep" : "flat", [=] {
            MaterialData m;
            m.kind = MaterialKind::Eye;
            m.base_color_image = embedded(make_image(256, 256, ImageUsage::Color, [](int x, int y) {
                const float r = std::hypot(static_cast<float>(x) - 127.5f, static_cast<float>(y) - 127.5f) / 256.0f;
                return r < 0.05f ? Color{0, 0, 0} : r < 0.15f ? Color{140, 60, 20} : Color{235, 230, 225};
            }));
            m.iris_radius = 0.15f;
            m.iris_depth = depth;
            m.iris_rim = 0;
            return Result<MaterialData>(m);
        });
    }
    s.open({"flat", "deep"});
    MeshRenderer& mesh = s.world.registry.get<MeshRenderer>(s.thing);
    mesh.shape = MeshShape::Plane;  // its picture is easy to find
    s.world.registry.get<Transform>(s.thing).rotation =
        s.world.registry.get<PreviousTransform>(s.thing).value.rotation = {90, 0, 0};
    s.light({-40, 0, 0});
    // The middle of the dark pupil along a line through the picture.
    const auto pupil = [&](const Picture& p) {
        float sum = 0, weight = 0;
        for (int x = 40; x < 120; ++x) {
            const float dark = p.at(x, kY).x < 0.12f ? 1.0f : 0.0f;
            sum += dark * static_cast<float>(x);
            weight += dark;
        }
        REQUIRE(weight > 2);
        return sum / weight;
    };
    s.world.look({0, 0, 1.2f}, {}, 50);
    CHECK(pupil(s.with("deep")) == doctest::Approx(79.5).epsilon(0.02));
    s.world.look({0.9f, 0, 0.8f}, {}, 50);  // from the right
    const float flat = pupil(s.with("flat"));
    CHECK(pupil(s.with("deep")) > flat + 1.0f);  // what lies deeper is seen through a place closer to the camera
}

TEST_CASE("fine pictures on top") {
    gpu::Device* d = device();
    if (!d) return;
    Studio s(*d);
    s.world.dark();
    const auto stripes = [](int x, int) { return x % 32 < 16 ? Color{188, 188, 188} : Color{60, 60, 60}; };
    s.world.material("detail", [=] {
        MaterialData m = make_material({128, 128, 128}, 0, 1);
        m.detail_image = embedded(make_image(32, 32, ImageUsage::Color, stripes));
        m.detail_uv_scale = {4, 4};
        return Result<MaterialData>(m);
    });
    s.world.material("neutral", [=] {
        MaterialData m = make_material({128, 128, 128}, 0, 1);
        m.detail_image = embedded(make_image(4, 4, ImageUsage::Color, [](int, int) { return Color{128, 128, 128}; }));
        return Result<MaterialData>(m);
    });
    s.world.material("plain", [] { return Result<MaterialData>(make_material({128, 128, 128}, 0, 1)); });
    s.open({"detail", "neutral", "plain"});
    s.world.registry.get<MeshRenderer>(s.thing).shape = MeshShape::Box;
    CHECK(difference(s.with("plain"), s.with("neutral")) < 0.002f);
    const Picture p = s.with("detail");
    int changes = 0;
    for (int x = 4; x < 156; ++x)
        changes += (p.gray(x, kY) > 0.2f) != (p.gray(x - 1, kY) > 0.2f);
    CHECK(changes >= 6);
}

TEST_CASE("layers of a ground follow the mask, and the higher one wins between them") {
    gpu::Device* d = device();
    if (!d) return;
    Studio s(*d);
    s.world.dark();
    s.world.material("ground", [] {
        MaterialData m;
        m.kind = MaterialKind::Ground;
        m.layers.resize(3);
        m.layers[0].color = {1, 0, 0};
        m.layers[1].color = {0, 1, 0};
        // Its height is 0 on the left and 1 on the right of each small tile.
        m.layers[1].packed_image = embedded(make_image(32, 32, ImageUsage::Data, [](int x, int) {
            return Color{255, 255, x < 16 ? std::uint8_t{0} : std::uint8_t{255}};
        }));
        m.layers[1].uv_scale = {4, 4};
        m.layers[2].color = {0, 0, 1};
        // From left to right: only the first, half and half, only the second, only the third.
        ImageData mask = make_image(4, 1, ImageUsage::Data, [](int x, int) {
            return x == 0 ? Color{0, 0, 0} : x == 1 ? Color{128, 0, 0} : x == 2 ? Color{255, 0, 0} : Color{0, 255, 0};
        });
        mask.filter = ImageFilter::Nearest;
        m.mask_image = embedded(std::move(mask));
        m.layer_sharpness = 1;
        m.layer_variation = 0;
        return Result<MaterialData>(m);
    });
    s.open({"ground"});
    s.world.registry.get<MeshRenderer>(s.thing).shape = MeshShape::Box;
    const Picture p = s.with("ground");
    // The box fills the picture from the left to the right.
    CHECK(p.at(20, kY).x > 0.5f);
    CHECK(p.at(20, kY).y < 0.02f);
    CHECK(p.at(100, kY).y > 0.5f);
    CHECK(p.at(100, kY).x < 0.02f);
    CHECK(p.at(140, kY).z > 0.5f);
    int red = 0, green = 0, both = 0;
    for (int x = 44; x < 76; ++x) {
        const Vec3 c = p.at(x, kY);
        (c.x > 0.6f && c.y < 0.2f ? red : c.y > 0.6f && c.x < 0.2f ? green : both) += 1;
    }
    CHECK(red >= 10);
    CHECK(green >= 10);
    CHECK(both <= 6);
}

TEST_CASE("opacity as noise covers as much as it says, and what is behind shows in the rest") {
    gpu::Device* d = device();
    if (!d) return;
    for (const bool temporal : {false, true}) {
        CAPTURE(temporal);
        RenderSettings3D settings = plain_settings();
        if (temporal) settings.anti_aliasing = AntiAliasing3D::Temporal;
        Studio s(*d, settings);
        s.world.dark();
        s.world.material("behind", [] {
            MaterialData m = make_material({0, 0, 0}, 0, 1);
            m.emissive = {0, 1, 0};
            return Result<MaterialData>(m);
        });
        s.world.material("hair", [] {
            MaterialData m = make_material({0, 0, 0}, 0, 1);
            m.base_color.w = 0.3f;
            m.emissive = {1, 0, 0};
            m.alpha_mode = AlphaMode::Hashed;
            return Result<MaterialData>(m);
        });
        s.open({"behind", "hair"});
        s.world.shape(MeshShape::Box, {0, 0, -2}, {10, 10, 1}, "behind");
        s.world.registry.get<MeshRenderer>(s.thing).shape = MeshShape::Box;
        const Picture p = s.with("hair", temporal ? 3 : 1);
        int red = 0, green = 0, other = 0;
        for (int y = 30; y < 90; ++y)
            for (int x = 50; x < 110; ++x) {
                const Vec3 c = p.at(x, y);
                (c.x > 0.9f && c.y < 0.1f ? red : c.y > 0.9f && c.x < 0.1f ? green : other) += 1;
            }
        CHECK(other == 0);
        if (!temporal) {  // nothing to mix with: no dots, but a hard edge at the half
            CHECK(red == 0);
            continue;
        }
        CHECK(static_cast<float>(red) / 3600.0f == doctest::Approx(0.3).epsilon(0.12));
        // Over some pictures it becomes even.
        s.world.draw(24);
        const Picture shown = s.world.finished();
        float least = 1, most = 0;
        for (int y = 40; y < 80; ++y)
            for (int x = 60; x < 100; ++x) {
                least = std::min(least, shown.at(x, y).x);
                most = std::max(most, shown.at(x, y).x);
            }
        CHECK(least > 0.2f);  // sRGB
        CHECK(most < 0.95f);
    }
}

TEST_CASE("a thing dissolves before its draw_distance instead of popping, and changes its model in the same way") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    const auto glowing = [](Vec3 color) {
        MaterialData m = make_material({0, 0, 0}, 0, 1);
        m.emissive = color;
        return m;
    };
    world.material("red", [=] { return Result<MaterialData>(glowing({1, 0, 0})); });
    for (const auto& [id, color] : {std::pair{"near", Vec3{1, 0, 0}}, {"far", Vec3{0, 1, 0}}}) {
        world.model(id, [=, color = color] {
            ModelData m;
            m.meshes = {shape_mesh(MeshShape::Box)};
            m.meshes[0].parts[0].material = 0;
            m.bounds = m.meshes[0].bounds;
            m.nodes = {{.name = "box", .parent = -1, .local = {}, .mesh = 0, .skin = -1}};
            m.materials = {glowing(color)};
            return Result<ModelData>(std::move(m));
        });
    }
    world.open_assets();
    world.assets.load_now<MaterialData>(AssetId("red"));
    const auto share = [&](auto matches) {
        world.draw(2);
        const Picture p = world.lit();
        int n = 0;
        for (int y = 50; y < 70; ++y)
            for (int x = 70; x < 90; ++x)
                n += matches(p.at(x, y)) ? 1 : 0;
        return static_cast<float>(n) / 400.0f;
    };
    const auto red = [](Vec3 c) { return c.x > 0.5f; };
    const auto green = [](Vec3 c) { return c.y > 0.5f; };
    const Entity e = world.shape(MeshShape::Box, {}, {4, 4, 0.1f}, "red");
    world.registry.get<MeshRenderer>(e).draw_distance = 20;
    world.registry.get<MeshRenderer>(e).fade_distance = 5;
    SUBCASE("dissolves") {
        for (const bool on_card : {false, true}) {
            CAPTURE(on_card);
            RenderSettings3D settings = plain_settings();
            settings.gpu_culling = on_card;
            world.renderer->set_settings(settings);
            const MeshRenderer like = world.registry.get<MeshRenderer>(e);  // new entities move the components
            if (on_card) {
                for (int i = 0; i < 20; ++i) {  // company, so that it is worth a draw call
                    const Entity other = world.shape(MeshShape::Box, {100, 0, 0}, {4, 4, 0.1f}, "red");
                    world.registry.get<MeshRenderer>(other) = like;
                }
            }
            world.renderer->reset_history();
            world.look({0, 0, 10}, {});
            CHECK(share(red) == 1.0f);
            world.look({0, 0, 17.55f}, {});
            CHECK(share(red) == doctest::Approx(0.5).epsilon(0.15));
            world.look({0, 0, 21}, {});
            CHECK(share(red) == 0.0f);
            settings.detail_distance = 1.5f;  // now up to 30 metres
            world.renderer->set_settings(settings);
            CHECK(share(red) > 0.4f);
        }
    }
    SUBCASE("other models for the distance") {
        MeshRenderer& mesh = world.registry.get<MeshRenderer>(e);
        mesh = model_renderer("near");
        mesh.lod_models = {AssetId("far")};
        mesh.lod_distances = {20, 0, 0};
        for (const char* id : {"near", "far"})
            world.assets.load_now<ModelData>(AssetId(id));
        world.look({0, 0, 10}, {});
        CHECK(share(red) == 1.0f);
        world.look({0, 0, 19}, {});  // half of the last tenth
        CHECK(share(red) + share(green) == 1.0f);
        CHECK(share(red) == doctest::Approx(0.5).epsilon(0.15));
        world.look({0, 0, 21}, {});
        CHECK(share(green) > 0.9f);
        CHECK(share(red) == 0.0f);
    }
}

TEST_CASE("decals lie on solid things in their box, in the same light") {
    gpu::Device* d = device();
    if (!d) return;
    RenderSettings3D settings = plain_settings();
    World world(*d, 160, 120, settings);
    world.dark();
    for (const auto& [id, color] : {std::pair{"grey", Color{128, 128, 128, 255}},
                                    {"red", Color{255, 0, 0, 255}},
                                    {"blue", Color{0, 0, 255, 255}}})
        world.material(id, [color = color] { return Result<MaterialData>(make_material(color, 0, 1)); });
    world.material("picture", [] {
        MaterialData m = make_material({0, 255, 0}, 0, 1);
        ImageData image = make_image(2, 2, ImageUsage::Color, [](int x, int y) {
            return Color{255, 255, 255, static_cast<std::uint8_t>(x == 1 && y == 0 ? 255 : 0)};  // the top right
        });
        image.filter = ImageFilter::Nearest;
        m.base_color_image = embedded(std::move(image));
        return Result<MaterialData>(m);
    });
    world.open_assets();
    for (const char* id : {"grey", "red", "blue", "picture"})
        world.assets.load_now<MaterialData>(AssetId(id));
    world.shape(MeshShape::Box, {0, -0.5f, 0}, {20, 1, 20}, "grey");
    world.shape(MeshShape::Box, {2, 0.5f, 0}, {1, 1, 1}, "grey");  // its sides stand across the direction of the decal
    world.registry.add(world.add({}, {-60, 0, 0}),
                       DirectionalLight{.color = {}, .intensity = 3, .cast_shadows = false});
    const auto decal = [&](Vec3 place, const char* material, int order) {
        const Entity e = world.add(place);
        world.registry.add(e, Decal{.material = AssetId(material), .size = {2, 0.4f, 2}, .order = order});
        return e;
    };
    world.look({0, 6, 0.01f}, {}, 60);  // from above: 17.3 pixels for one metre
    const auto shown = [&](float x, float z) {
        return world.lit().at(80 + static_cast<int>(x * 17.3f), 60 + static_cast<int>(z * 17.3f));
    };
    const auto equal = [](Vec3 a, Vec3 b) { return length(a - b) < 0.02f; };

    world.draw();
    const Vec3 ground = shown(-1, 0);
    const Entity red = decal({-1, 0, 0}, "red", 0);
    for (const int reflections : {0, 1}) {  // with and without the second target
        CAPTURE(reflections);
        settings.reflections = reflections;
        world.renderer->set_settings(settings);
        world.registry.view<Environment>().each(
            [&](Environment& e) { e.reflections = static_cast<float>(reflections); });
        world.draw();
        CHECK(shown(-1, 0).x > 2 * ground.x);
        CHECK(shown(-1, 0).y < 0.1f * ground.y + 0.05f);
        CHECK(equal(shown(-1, 1.3f), ground));  // beside it
        CHECK(equal(shown(0.3f, 0), ground));
    }
    // The higher order is on top, whatever came first.
    const Entity blue = decal({-1, 0, 0}, "blue", -1);
    world.draw();
    CHECK(shown(-1, 0).x > shown(-1, 0).z);
    world.registry.get<Decal>(blue).order = 1;
    world.draw();
    CHECK(shown(-1, 0).z > shown(-1, 0).x);
    // Too high above the ground, and half as strong.
    world.registry.get<Transform>(blue).position.y = world.registry.get<PreviousTransform>(blue).value.position.y = 1;
    world.registry.get<Decal>(red).color = {255, 255, 255, 128};
    world.draw();
    CHECK(shown(-1, 0).x > 1.5f * ground.x);
    CHECK(shown(-1, 0).y == doctest::Approx(0.5 * static_cast<double>(ground.y)).epsilon(0.1));
    // The right side of the picture is at +x, its top at -z.
    world.registry.destroy(red);
    world.registry.destroy(blue);
    const Entity picture = decal({0, 0, 2}, "picture", 0);
    world.draw();
    CHECK(shown(0.5f, 1.5f).y > 1.5f * shown(0.5f, 1.5f).x);
    CHECK(equal(shown(-0.5f, 1.5f), ground));
    CHECK(equal(shown(0.5f, 2.5f), ground));
    CHECK(equal(shown(-0.5f, 2.5f), ground));
    // Turned with the entity.
    world.registry.get<Transform>(picture).rotation.y =
        world.registry.get<PreviousTransform>(picture).value.rotation.y = 90;
    world.draw();
    CHECK(shown(-0.5f, 1.5f).y > 1.5f * shown(-0.5f, 1.5f).x);
}

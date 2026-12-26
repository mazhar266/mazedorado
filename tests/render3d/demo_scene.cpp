#include "demo_scene.hpp"

#include <algorithm>
#include <cmath>

namespace maze::test3d {
namespace {

float noise(int x, int y) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 1023u) / 1023.0f;
}

constexpr int kSize = 256, kTile = 64;  // pixels: a picture has 4 x 4 stones

// 0 in the gap between two stones, 1 on top.
float stone_height(int x, int y) {
    x &= kSize - 1;
    y &= kSize - 1;
    const int row = y / kTile;
    const int shifted = (x + (row & 1) * kTile / 2) & (kSize - 1);
    const int dx = std::min(shifted % kTile, kTile - 1 - shifted % kTile);
    const int dy = std::min(y % kTile, kTile - 1 - y % kTile);
    return std::clamp((static_cast<float>(std::min(dx, dy)) - 1.0f) / 4.0f, 0.0f, 1.0f);
}
float stone_shade(int x, int y) {
    const int row = (y & (kSize - 1)) / kTile;
    const int shifted = ((x & (kSize - 1)) + (row & 1) * kTile / 2) & (kSize - 1);
    return noise(shifted / kTile + 7, row + 3);
}
std::uint8_t byte(float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.0f, 255.0f)); }

ImageRef embed(ImageData image) {
    ImageRef ref;
    ref.embedded = std::make_shared<const ImageData>(std::move(image));
    return ref;
}

MaterialData stones(Vec2 scale, Color tint) {
    MaterialData m;
    m.base_color_image = embed(make_image(kSize, kSize, ImageUsage::Color, [=](int x, int y) {
        const float shade =
            (0.55f + 0.35f * stone_shade(x, y) + 0.1f * noise(x, y)) * (0.35f + 0.65f * stone_height(x, y));
        return Color{byte(tint.r * shade), byte(tint.g * shade), byte(tint.b * shade)};
    }));
    m.normal_image = embed(make_image(kSize, kSize, ImageUsage::Normal, [](int x, int y) {
        const float dx = stone_height(x + 1, y) - stone_height(x - 1, y);
        const float dy = stone_height(x, y - 1) - stone_height(x, y + 1);  // up in the picture
        const Vec3 n = normalize(Vec3{-dx * 1.5f, -dy * 1.5f, 1.0f});
        return Color{byte(n.x * 127.5f + 127.5f), byte(n.y * 127.5f + 127.5f), byte(n.z * 127.5f + 127.5f)};
    }));
    m.metallic_roughness_image = embed(make_image(kSize, kSize, ImageUsage::Data, [](int x, int y) {
        return Color{255, byte(255 * (stone_height(x, y) > 0.5f ? 0.35f + 0.4f * stone_shade(x, y) : 0.95f)), 0};
    }));
    m.occlusion_image = embed(make_image(kSize, kSize, ImageUsage::Data, [](int x, int y) {
        return Color{byte(255 * (0.4f + 0.6f * stone_height(x, y))), 0, 0};
    }));
    m.metallic = 1;
    m.uv_scale = scale;
    return m;
}

Vec3 on_circle(float degrees, float radius, float height) {
    return {std::cos(to_radians(degrees)) * radius, height, std::sin(to_radians(degrees)) * radius};
}

}  // namespace

std::vector<Mat4> rod_pose(float time) {
    const Mat4 low = Mat4::rotation(Quat::from_euler({0, 0, 12 * std::sin(time * 2)}));
    return {Mat4{}, low, low * Mat4::trs({0, 1, 0}, Quat::from_euler({0, 0, 55 + 25 * std::sin(time * 3)}), {1, 1, 1})};
}

void build_demo(World& world) {
    world.material("floor", [] { return Result<MaterialData>(stones({4, 4}, {210, 190, 165})); });
    world.material("wall", [] { return Result<MaterialData>(stones({4, 1}, {200, 130, 100})); });
    for (int i = 0; i < 6; ++i) {
        const float roughness = static_cast<float>(i) / 5.0f;
        world.material(std::format("gold{}", i),
                       [=] { return Result<MaterialData>(make_material({255, 205, 110}, 1, roughness)); });
        world.material(std::format("paint{}", i),
                       [=] { return Result<MaterialData>(make_material({35, 90, 170}, 0, roughness)); });
    }
    world.material("fence", [] {
        MaterialData m = make_material({170, 175, 180}, 1, 0.45f);
        m.base_color_image = embed(make_image(64, 64, ImageUsage::Color, [](int x, int y) {
            const int a = (x + y) % 32, b = (x - y + 64) % 32;
            return Color{255, 255, 255, static_cast<std::uint8_t>(a < 5 || b < 5 ? 255 : 0)};
        }));
        m.alpha_mode = AlphaMode::Mask;
        m.double_sided = true;
        m.uv_scale = {4, 2};
        return Result<MaterialData>(m);
    });
    world.material("glass", [] {
        MaterialData m = make_material({120, 220, 200, 70}, 0, 0.05f);
        m.alpha_mode = AlphaMode::Blend;
        return Result<MaterialData>(m);
    });
    for (const auto& [id, light] : {std::pair{"red", Vec3{14, 1.2f, 0.5f}}, {"blue", Vec3{0.6f, 3, 16}}}) {
        world.material(id, [light = light] {
            MaterialData m = make_material({0, 0, 0}, 0, 0.6f);
            m.emissive = light;
            return Result<MaterialData>(m);
        });
    }
    world.model("rod", [] {
        ModelData model = bending_rod(2, 0.3f);
        model.materials = {make_material({215, 60, 50}, 0, 0.35f)};
        model.meshes[0].parts[0].material = 0;
        return Result<ModelData>(std::move(model));
    });
    world.open_assets();

    world.shape(MeshShape::Plane, {}, {16, 1, 16}, "floor");
    world.shape(MeshShape::Box, {0, 1.25f, -5}, {16, 2.5f, 0.4f}, "wall");
    world.shape(MeshShape::Box, {-6.5f, 1.25f, 0}, {0.4f, 2.5f, 10}, "wall");
    for (int i = 0; i < 6; ++i) {
        const float x = -3.4f + static_cast<float>(i) * 1.1f;
        world.shape(MeshShape::Sphere, {x, 0.45f, -1.2f}, {0.9f, 0.9f, 0.9f}, std::format("gold{}", i));
        world.shape(MeshShape::Sphere, {x, 0.45f, 0.2f}, {0.9f, 0.9f, 0.9f}, std::format("paint{}", i));
    }
    // A fence with holes: the plane stands up and can be seen from both sides.
    const Entity fence = world.shape(MeshShape::Plane, {4.2f, 0.75f, 0.2f}, {3, 1, 1.5f}, "fence");
    world.registry.get<Transform>(fence).rotation = {90, 40, 0};
    world.shape(MeshShape::Box, {2.4f, 0.6f, 2.0f}, {1.4f, 1.2f, 0.08f}, "glass");
    world.shape(MeshShape::Capsule, {2.7f, 0.5f, 1.3f}, {0.5f, 0.5f, 0.5f}, "paint2");
    world.shape(MeshShape::Box, {-2.2f, 1.7f, -4.75f}, {1.6f, 0.12f, 0.1f}, "red");
    world.shape(MeshShape::Box, {1.4f, 1.7f, -4.75f}, {1.6f, 0.12f, 0.1f}, "blue");
    world.shape(MeshShape::Cylinder, {-4.9f, 0.9f, -3.4f}, {0.7f, 1.8f, 0.7f}, "wall");

    const Entity rod = world.add({-4.4f, 0, 1.4f}, {0, 25, 0});
    MeshRenderer mesh;
    mesh.model = AssetId("rod");
    world.registry.add(rod, mesh);

    const Entity sun = world.add({}, {-32, -52, 0});
    world.registry.add(sun, DirectionalLight{.color = {255, 196, 140}, .intensity = 4.0f, .cast_shadows = true});
    const Entity spot = world.add({4.6f, 4.2f, -3.5f}, {-68, 20, 0});
    world.registry.add(spot, SpotLight{.color = {170, 210, 255},
                                       .intensity = 45,
                                       .range = 9,
                                       .inner_angle = 22,
                                       .outer_angle = 32,
                                       .cast_shadows = true});
    const Entity lamp = world.add({-2.8f, 1.5f, 2.6f});
    world.registry.add(lamp, PointLight{.color = {255, 170, 90}, .intensity = 5, .range = 6, .cast_shadows = true});
    constexpr std::array<Color, 4> kColors{{{255, 80, 60}, {90, 255, 120}, {90, 130, 255}, {255, 90, 230}}};
    for (int i = 0; i < 48; ++i) {
        const Entity e =
            world.add(on_circle(static_cast<float>(i) * 137.5f, 0.75f * std::sqrt(static_cast<float>(i) + 1), 0.15f) +
                      Vec3{0, 0, 0.5f});
        world.registry.add(
            e, PointLight{.color = kColors[static_cast<std::size_t>(i) % 4], .intensity = 0.12f, .range = 1.6f});
    }
    Environment environment;
    environment.sky_color = {60, 95, 165};
    environment.horizon_color = {245, 175, 130};
    environment.ground_color = {70, 60, 55};
    environment.sky_intensity = 0.55f;
    environment.fog_color = {235, 170, 135};
    environment.fog_density = 0.012f;
    environment.fog_start = 4;
    environment.exposure = 0.4f;
    environment.tone_mapping = ToneMapping::Aces;
    world.registry.add(world.registry.create(), environment);
    world.look({1.6f, 2.5f, 6.2f}, {-0.4f, 0.55f, -0.8f}, 55);
}

}  // namespace maze::test3d

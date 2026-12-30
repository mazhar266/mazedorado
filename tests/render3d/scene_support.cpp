#include "scene_support.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "maze/render2d/renderer.hpp"

namespace maze::test3d {
namespace {

struct Shared {
    std::unique_ptr<gpu::Device> device;
    std::string problem;
    std::size_t seen = 0;
    Shared() {
        Result<std::unique_ptr<gpu::Device>> result = gpu::Device::create({.validation = true});
        // One line that CI looks for.
        if (result) {
            device = std::move(result).value();
            std::printf("\ngpu tests: device %s (%s)\n", device->capabilities().adapter.c_str(),
                        gpu::to_string(device->capabilities().backend));
        } else {
            problem = result.error();
            std::printf("\ngpu tests: skipped, %s\n", problem.c_str());
        }
        std::fflush(stdout);
    }
};
Shared& shared() {
    static Shared instance;
    return instance;
}

float from_half(std::uint16_t h) {
    const int exponent = h >> 10 & 31;
    const auto part = static_cast<float>(h & 1023);
    const float size = exponent == 0    ? std::ldexp(part, -24)
                       : exponent == 31 ? std::numeric_limits<float>::infinity()
                                        : std::ldexp(part + 1024.0f, exponent - 25);
    return (h & 0x8000) != 0 ? -size : size;
}

template <class T>
void register_made(AssetManager& assets, const char* type,
                   const std::map<std::string, std::function<Result<T>()>>& makers,
                   const ImagePrepare* prepare = nullptr, const ImageFinish* finish = nullptr) {
    assets.register_type<T>(type, [&makers, prepare, finish](const AssetSource& source) -> Result<AssetFinish<T>> {
        Result<T> made = makers.at(source.info.id.str())();
        if (!made) return Error{made.error()};
        if constexpr (std::is_same_v<T, ImageData>) {
            if (prepare && *prepare) must((*prepare)(made.value()));
        }
        auto data = std::make_shared<T>(std::move(made).value());
        return AssetFinish<T>([data, finish]() -> Result<std::shared_ptr<const T>> {
            if constexpr (std::is_same_v<T, ImageData>) {
                if (finish && *finish) (*finish)(data);
            }
            return std::shared_ptr<const T>(data);
        });
    });
}

}  // namespace

gpu::Device* device() {
    Shared& s = shared();
    if (!s.device) {
        const char* wish = std::getenv("MAZE_GPU_TESTS");
        if (wish && std::strcmp(wish, "require") == 0) FAIL("MAZE_GPU_TESTS=require, but: ", s.problem);
        MESSAGE("SKIPPED, no graphics device: ", s.problem);
    }
    return s.device.get();
}

void expect_no_messages(gpu::Device& device) {
    std::size_t& seen = shared().seen;
    const std::vector<std::string> messages = device.validation_messages();
    for (; seen < messages.size(); ++seen)
        FAIL_CHECK(messages[seen]);
}

void Picture::save(const std::string& name) const {
    Image image{.width = width, .height = height, .rgba = {}};
    for (const auto& p : pixels) {
        for (int i = 0; i < 4; ++i)
            image.rgba.push_back(static_cast<std::uint8_t>(
                std::lround(std::clamp(i == 3 ? 1.0f : p[static_cast<std::size_t>(i)], 0.0f, 1.0f) * 255.0f)));
    }
    must(write_png(image, name));
}

float difference(const Picture& a, const Picture& b) {
    REQUIRE(a.pixels.size() == b.pixels.size());
    double sum = 0;
    for (std::size_t i = 0; i < a.pixels.size(); ++i) {
        for (std::size_t c = 0; c < 3; ++c)
            sum += std::abs(a.pixels[i][c] - b.pixels[i][c]);
    }
    return static_cast<float>(sum / static_cast<double>(a.pixels.size() * 3));
}

RenderSettings3D plain_settings() {
    RenderSettings3D s;
    s.anti_aliasing = AntiAliasing3D::None;
    s.ambient_occlusion = false;
    s.bloom = 0;
    s.shadow_size = 1024;
    s.local_shadow_size = 2048;
    return s;
}

World::World(gpu::Device& d, int w, int h, RenderSettings3D settings) : device(d), width(w), height(h) {
    register_made<ImageData>(assets, "image", images, &prepare, &finish);
    register_made<MaterialData>(assets, "material", materials);
    register_made<ModelData>(assets, "model", models);
    renderer = must(SceneRenderer3D::create(
        device, assets, jobs,
        [this](Entity e, float) { return node_matrices ? node_matrices(e) : std::span<const Mat4>{}; }, settings));
    renderer->keep_lit_picture(true);
    target = must(device.create_texture({.width = width,
                                         .height = height,
                                         .usage = gpu::TextureUsage::ColorTarget | gpu::TextureUsage::ShaderRead,
                                         .name = "target"}));
    look({0, 2, 5}, {});
}

World::~World() {
    renderer.reset();
    device.destroy(target);
    device.wait_idle();
    expect_no_messages(device);
}

void World::image(const std::string& id, std::function<Result<ImageData>()> make) {
    images[id] = std::move(make);
    list_ += Json{{"id", id}, {"type", "image"}, {"path", id}}.dump() + ",";
}
void World::material(const std::string& id, std::function<Result<MaterialData>()> make) {
    materials[id] = std::move(make);
    list_ += Json{{"id", id}, {"type", "material"}, {"path", id}}.dump() + ",";
}
void World::model(const std::string& id, std::function<Result<ModelData>()> make) {
    models[id] = std::move(make);
    list_ += Json{{"id", id}, {"type", "model"}, {"path", id}}.dump() + ",";
}
void World::open_assets() {
    for (const auto& [id, make] : images)
        dir.write(id, "x");
    for (const auto& [id, make] : materials)
        dir.write(id, "x");
    for (const auto& [id, make] : models)
        dir.write(id, "x");
    if (!list_.empty()) list_.pop_back();
    dir.write("assets.json", R"({"version": 1, "assets": [)" + list_ + "]}");
    must(assets.open_manifest(dir.path(), "assets.json"));
}

void World::load_all() {
    for (const auto& [id, make] : materials)
        loaded_materials_.push_back(assets.load_now<MaterialData>(AssetId(id)));
    for (const auto& [id, make] : models)
        loaded_models_.push_back(assets.load_now<ModelData>(AssetId(id)));
    assets.wait_all();
}

Entity World::add(Vec3 position, Vec3 rotation, Vec3 scale) {
    const Entity e = registry.create();
    registry.add(e, Transform{position, rotation, scale});
    registry.add(e, PreviousTransform{Transform{position, rotation, scale}});
    return e;
}
Entity World::shape(MeshShape shape, Vec3 position, Vec3 scale, const std::string& material) {
    const Entity e = add(position, {}, scale);
    MeshRenderer mesh;
    mesh.shape = shape;
    if (!material.empty()) mesh.materials = {AssetId(material)};
    registry.add(e, mesh);
    return e;
}
Environment& World::dark() {
    if (!environment_) environment_ = registry.create();
    Environment e;
    e.sky = SkyKind::Color;
    e.sky_color = {0, 0, 0, 255};
    e.sky_intensity = 0;
    e.ambient_intensity = 0;
    e.tone_mapping = ToneMapping::None;
    return registry.add(environment_, e);
}
void World::look(Vec3 from, Vec3 to, float fov) {
    const Vec3 forward = normalize(to - from, {0, 0, -1});
    view = View3D::perspective({from, Quat::look_rotation(forward), {1, 1, 1}}, fov, 0.1f,
                               {static_cast<float>(width), static_cast<float>(height)});
}

void World::draw(int frames) {
    for (int i = 0; i < frames; ++i) {
        if (before_frame) before_frame(i);
        assets.update();
        gpu::CommandList& commands = device.begin_frame();
        renderer->draw(registry, view, 1.0f, SceneTarget3D{.commands = commands, .texture = target, .area = {}});
        must(device.end_frame());
    }
}

Picture World::lit() {
    const gpu::Pixels raw = must(device.read_texture(renderer->lit_picture()));
    Picture p{.width = raw.width, .height = raw.height, .pixels = {}};
    p.pixels.resize(raw.data.size() / 8);
    for (std::size_t i = 0; i < p.pixels.size() * 4; ++i) {
        std::uint16_t h = 0;
        std::memcpy(&h, raw.data.data() + i * 2, 2);
        p.pixels[i / 4][i % 4] = from_half(h);
    }
    return p;
}
Picture World::finished() {
    const gpu::Pixels raw = must(device.read_texture(target));
    Picture p{.width = raw.width, .height = raw.height, .pixels = {}};
    p.pixels.resize(raw.data.size() / 4);
    for (std::size_t i = 0; i < raw.data.size(); ++i)
        p.pixels[i / 4][i % 4] = static_cast<float>(std::to_integer<int>(raw.data[i])) / 255.0f;
    return p;
}

ImageData make_image(int width, int height, ImageUsage usage, const std::function<Color(int, int)>& color) {
    ImageData image;
    image.width = width;
    image.height = height;
    image.usage = usage;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const Color c = color(x, y);
            for (const std::uint8_t v : {c.r, c.g, c.b, c.a})
                image.pixels.push_back(std::byte{v});
        }
    }
    return image;
}

MaterialData make_material(Color color, float metallic, float roughness) {
    const auto linear = [](std::uint8_t v) { return std::pow(static_cast<float>(v) / 255.0f, 2.2f); };
    MaterialData m;
    m.base_color = {linear(color.r), linear(color.g), linear(color.b), static_cast<float>(color.a) / 255.0f};
    m.metallic = metallic;
    m.roughness = roughness;
    return m;
}

MeshRenderer model_renderer(const std::string& id) {
    MeshRenderer mesh;
    mesh.model = AssetId(id);
    return mesh;
}

ModelData bending_rod(float height, float thickness) {
    ModelData model;
    MeshPart part;
    const float r = thickness * 0.5f;
    constexpr int kRings = 16;
    const std::array<Vec3, 4> sides{{{0, 0, 1}, {1, 0, 0}, {0, 0, -1}, {-1, 0, 0}}};
    for (const Vec3 normal : sides) {
        const Vec3 right = cross({0, 1, 0}, normal);
        const auto first = static_cast<std::uint32_t>(part.vertices.size());
        for (int i = 0; i <= kRings; ++i) {
            const float t = static_cast<float>(i) / kRings;
            for (const float s : {-1.0f, 1.0f}) {
                Vertex v;
                v.position = normal * r + right * (s * r) + Vec3{0, t * height, 0};
                v.normal = normal;
                v.tangent = {right.x, right.y, right.z, 1};
                v.uv = v.uv2 = {s * 0.5f + 0.5f, 1.0f - t};
                part.vertices.push_back(v);
                const float upper = std::clamp((t - 0.35f) / 0.3f, 0.0f, 1.0f);
                part.skin.push_back({.joints = {0, 1, 0, 0}, .weights = {1.0f - upper, upper, 0, 0}});
            }
            if (i == kRings) break;
            const std::uint32_t a = first + static_cast<std::uint32_t>(i) * 2;
            for (const std::uint32_t n : {a, a + 1, a + 3, a, a + 3, a + 2})
                part.indices.push_back(n);
        }
    }
    part.lods = {{.first_index = 0, .index_count = static_cast<std::uint32_t>(part.indices.size()), .error = 0}};
    part.joint_bounds.resize(2);
    for (std::size_t i = 0; i < part.vertices.size(); ++i) {
        part.bounds.include(part.vertices[i].position);
        for (std::size_t j = 0; j < 2; ++j)
            if (part.skin[i].weights[j] > 0) part.joint_bounds[j].include(part.vertices[i].position);
    }
    model.bounds = part.bounds;
    model.meshes.push_back({.name = "rod", .parts = {part}, .bounds = part.bounds});
    model.nodes = {
        {.name = "rod", .parent = -1, .local = {}, .mesh = 0, .skin = 0},
        {.name = "low", .parent = -1, .local = {}, .mesh = -1, .skin = -1},
        {.name = "high", .parent = 1, .local = {{0, height * 0.5f, 0}, {}, {1, 1, 1}}, .mesh = -1, .skin = -1}};
    model.skins.push_back(
        {.name = "bones", .joints = {1, 2}, .inverse_bind = {Mat4{}, Mat4::translation({0, -height * 0.5f, 0})}});
    return model;
}

}  // namespace maze::test3d

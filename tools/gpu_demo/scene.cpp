#include "scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "shaders/scene.hpp"

namespace demo {
namespace {

using namespace maze;
using namespace maze::gpu;

// Column by column, as the shaders want it.
using Matrix = std::array<float, 16>;

Matrix operator*(const Matrix& a, const Matrix& b) {
    Matrix r{};
    for (std::size_t column = 0; column < 4; ++column) {
        for (std::size_t row = 0; row < 4; ++row) {
            for (std::size_t i = 0; i < 4; ++i)
                r[column * 4 + row] += a[i * 4 + row] * b[column * 4 + i];
        }
    }
    return r;
}
Matrix move(float x, float y, float z) { return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1}; }
Matrix turn_x(float a) {
    return {1, 0, 0, 0, 0, std::cos(a), std::sin(a), 0, 0, -std::sin(a), std::cos(a), 0, 0, 0, 0, 1};
}
Matrix turn_y(float a) {
    return {std::cos(a), 0, -std::sin(a), 0, 0, 1, 0, 0, std::sin(a), 0, std::cos(a), 0, 0, 0, 0, 1};
}
// Right-handed, looks along -z. Depth is 1 at `near_plane` and goes to 0 at infinity.
Matrix perspective(float degrees, float aspect, float near_plane) {
    const float f = 1.0f / std::tan(to_radians(degrees) * 0.5f);
    return {f / aspect, 0, 0, 0, 0, f, 0, 0, 0, 0, 0, -1, 0, 0, near_plane, 0};
}

struct Object {
    Matrix clip_from_world;
    Matrix world_from_model;
};
static_assert(sizeof(Object) == 128);  // what every adapter has for push constants

struct Vertex {
    Vec3 position;
    Vec3 normal;
    Vec2 uv;
};
struct Shape {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
};

Shape make_cube() {
    Shape shape;
    // Normal and the direction of u for each side; v is what is left.
    constexpr std::array<std::array<Vec3, 3>, 6> kSides{{{{{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}},
                                                         {{{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}},
                                                         {{{0, 1, 0}, {1, 0, 0}, {0, 0, -1}}},
                                                         {{{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}},
                                                         {{{0, 0, 1}, {1, 0, 0}, {0, 1, 0}}},
                                                         {{{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}}}}};
    for (const auto& [normal, right, up] : kSides) {
        const auto first = static_cast<std::uint32_t>(shape.vertices.size());
        for (const Vec2 corner : {Vec2{-1, -1}, Vec2{1, -1}, Vec2{1, 1}, Vec2{-1, 1}}) {
            shape.vertices.push_back(
                {normal + right * corner.x + up * corner.y, normal, {corner.x * 0.5f + 0.5f, 0.5f - corner.y * 0.5f}});
        }
        for (const std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u})
            shape.indices.push_back(first + i);
    }
    return shape;
}

Shape make_ring(float radius, float thickness) {
    constexpr std::uint32_t kAround = 64;
    constexpr std::uint32_t kTube = 24;
    Shape shape;
    for (std::uint32_t i = 0; i <= kAround; ++i) {
        const float u = static_cast<float>(i) / kAround;
        const float a = u * 2 * std::numbers::pi_v<float>;
        for (std::uint32_t j = 0; j <= kTube; ++j) {
            const float v = static_cast<float>(j) / kTube;
            const float b = v * 2 * std::numbers::pi_v<float>;
            const Vec3 normal{std::cos(b) * std::cos(a), std::sin(b), std::cos(b) * std::sin(a)};
            const Vec3 center{radius * std::cos(a), 0, radius * std::sin(a)};
            shape.vertices.push_back({center + normal * thickness, normal, {u * 12, v * 3}});
        }
    }
    for (std::uint32_t i = 0; i < kAround; ++i) {
        for (std::uint32_t j = 0; j < kTube; ++j) {
            const std::uint32_t a = i * (kTube + 1) + j;
            const std::uint32_t b = a + kTube + 1;
            for (const std::uint32_t k : {a, a + 1, b + 1, a, b + 1, b})
                shape.indices.push_back(k);
        }
    }
    return shape;
}

// A checkerboard with a frame, with all mip levels.
Result<Texture> make_texture(Device& device, Color light, Color dark, const char* name) {
    constexpr int kSize = 256;
    std::vector<std::vector<std::uint8_t>> levels;
    std::vector<std::uint8_t>& first = levels.emplace_back();
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const bool frame = std::min({x, y, kSize - 1 - x, kSize - 1 - y}) < 8;
            const Color c = frame ? Color{250, 250, 250, 255} : (x / 32 + y / 32) % 2 == 0 ? light : dark;
            first.insert(first.end(), {c.r, c.g, c.b, c.a});
        }
    }
    for (int size = kSize / 2; size >= 1; size /= 2) {
        const std::vector<std::uint8_t> above = levels.back();
        std::vector<std::uint8_t>& level = levels.emplace_back();
        const auto at = [&](int x, int y, int c) {
            return int{above[static_cast<std::size_t>((y * size * 2 + x) * 4 + c)]};
        };
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                for (int c = 0; c < 4; ++c) {
                    const int sum = at(x * 2, y * 2, c) + at(x * 2 + 1, y * 2, c) + at(x * 2, y * 2 + 1, c) +
                                    at(x * 2 + 1, y * 2 + 1, c);
                    level.push_back(static_cast<std::uint8_t>(sum / 4));
                }
            }
        }
    }
    std::vector<std::span<const std::byte>> data;
    for (const auto& level : levels)
        data.push_back(std::as_bytes(std::span(level)));
    return device.create_texture(
        {.format = Format::RGBA8Srgb, .width = kSize, .height = kSize, .mips = 0, .name = name}, data);
}

}  // namespace

Result<std::unique_ptr<Scene>> Scene::create(Device& device, Format color, Format depth) {
    std::unique_ptr<Scene> scene(new Scene(device));
    const Result<PipelineLayout> layout = device.create_pipeline_layout(
        {.push_constants = sizeof(Object),
         .groups = {{{{.type = BindingType::Texture, .slot = 0}, {.type = BindingType::Sampler, .slot = 0}}}},
         .name = "scene"});
    if (!layout) return Error{layout.error()};
    const Result<Pipeline> pipeline = device.create_graphics_pipeline(
        {.layout = layout.value(),
         .shaders = {shaders::scene::vertexMain, shaders::scene::fragmentMain},
         .attributes = {{.location = 0, .format = Format::RGB32Float, .offset = offsetof(Vertex, position)},
                        {.location = 1, .format = Format::RGB32Float, .offset = offsetof(Vertex, normal)},
                        {.location = 2, .format = Format::RG32Float, .offset = offsetof(Vertex, uv)}},
         .vertex_buffers = {{.stride = sizeof(Vertex)}},
         .colors = {{.format = color}},
         .depth = {.format = depth},
         .name = "scene"});
    if (!pipeline) return Error{pipeline.error()};
    scene->pipeline_ = pipeline.value();
    const Result<Sampler> sampler = device.create_sampler({.anisotropy = 8, .name = "scene"});
    if (!sampler) return Error{sampler.error()};
    scene->sampler_ = sampler.value();

    const auto fill = [&](Mesh& mesh, const Shape& shape, Color light, Color dark, const char* name) -> Result<void> {
        const auto vertices = std::as_bytes(std::span(shape.vertices));
        const auto indices = std::as_bytes(std::span(shape.indices));
        const Result<Buffer> v =
            device.create_buffer({.size = vertices.size(), .usage = BufferUsage::Vertex, .name = name}, vertices);
        const Result<Buffer> i =
            device.create_buffer({.size = indices.size(), .usage = BufferUsage::Index, .name = name}, indices);
        const Result<Texture> t = make_texture(device, light, dark, name);
        if (!v) return Error{v.error()};
        if (!i) return Error{i.error()};
        if (!t) return Error{t.error()};
        const std::array entries{BindGroupEntry::sampled(0, {t.value()}), BindGroupEntry::sampling(0, scene->sampler_)};
        const Result<BindGroup> group = device.create_bind_group(layout.value(), 1, entries);
        if (!group) return Error{group.error()};
        mesh = {v.value(), i.value(), static_cast<std::uint32_t>(shape.indices.size()), t.value(), group.value()};
        return {};
    };
    if (Result<void> r = fill(scene->cube_, make_cube(), {230, 140, 40, 255}, {120, 50, 20, 255}, "cube"); !r) {
        return Error{r.error()};
    }
    if (Result<void> r = fill(scene->ring_, make_ring(1.6f, 0.35f), {90, 170, 230, 255}, {20, 60, 120, 255}, "ring");
        !r) {
        return Error{r.error()};
    }
    return scene;
}

Scene::~Scene() {
    for (const Mesh& mesh : {cube_, ring_}) {
        device_.destroy(mesh.group);
        device_.destroy(mesh.texture);
        device_.destroy(mesh.vertices);
        device_.destroy(mesh.indices);
    }
    device_.destroy(sampler_);
    device_.destroy(pipeline_);
}

void Scene::draw(CommandList& commands, float aspect, float seconds) const {
    const Matrix clip = perspective(50, aspect, 0.1f) * move(0, 0, -5.5f) * turn_x(0.45f);
    commands.set_pipeline(pipeline_);
    const auto draw = [&](const Mesh& mesh, const Matrix& place) {
        commands.push_constants(Object{clip, place});
        commands.bind_group(1, mesh.group);
        commands.set_vertex_buffer(0, mesh.vertices);
        commands.set_index_buffer(mesh.indices);
        commands.draw_indexed({.index_count = mesh.count});
    };
    draw(cube_, turn_y(seconds * 0.8f + 0.5f));
    draw(ring_, turn_y(-seconds * 0.4f) * turn_x(seconds * 0.5f + 0.35f));
}

}  // namespace demo

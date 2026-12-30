#include <cmath>
#include <cstring>

#include "maze/core/log.hpp"
#include "shaders/compute.hpp"
#include "shaders/test.hpp"
#include "spirv.hpp"
#include "support.hpp"

using namespace maze;
using namespace maze::gpu;
using namespace maze::gpu::test;

namespace {

Push tinted(float r, float g, float b, float a = 1.0f) {
    Push push;
    push.tint[0] = r;
    push.tint[1] = g;
    push.tint[2] = b;
    push.tint[3] = a;
    return push;
}

PipelineLayout push_layout(Device& d) {
    return must(d.create_pipeline_layout({.push_constants = sizeof(Push), .name = "push"}));
}

Buffer vertices(Device& d, const std::vector<Vertex>& data) {
    return must(d.create_buffer(
        {.size = data.size() * sizeof(Vertex), .usage = BufferUsage::Vertex, .name = "vertices"}, bytes_of(data)));
}

}  // namespace

TEST_CASE("the top of clip space is the top of the picture, and front faces are counter-clockwise") {
    Device* d = device();
    if (!d) return;
    const Texture target = make_target(*d, 64, 64);
    const PipelineLayout layout = push_layout(*d);
    const Pipeline pipeline = must(d->create_graphics_pipeline(vertex_pipeline(layout, Format::RGBA8Unorm)));
    std::vector<Vertex> data = quad(-1, 0, 0, 1, 0.5f);  // top left quarter
    std::vector<Vertex> back = quad(0, -1, 1, 0, 0.5f);  // bottom right quarter, turned round
    std::ranges::reverse(back);
    data.insert(data.end(), back.begin(), back.end());
    const Buffer buffer = vertices(*d, data);

    CommandList& commands = d->begin_frame();
    commands.transition(target, State::ColorTarget);
    commands.begin_rendering({.colors = {{.view = {target}, .clear = {0, 0, 1, 1}}}});
    commands.set_pipeline(pipeline);
    commands.set_vertex_buffer(0, buffer);
    commands.push_constants(tinted(1, 0, 0));
    commands.draw({.vertex_count = 12});
    commands.end_rendering();
    must(d->end_frame());

    const Pixels pixels = must(d->read_texture(target));
    CHECK(pixel(pixels, 16, 16) == Rgba{255, 0, 0, 255});
    CHECK(pixel(pixels, 48, 16) == Rgba{0, 0, 255, 255});
    CHECK(pixel(pixels, 16, 48) == Rgba{0, 0, 255, 255});
    CHECK(pixel(pixels, 48, 48) == Rgba{0, 0, 255, 255});
    d->destroy(pipeline);
    d->destroy(buffer);
    d->destroy(target);
    expect_no_messages(*d);
}

TEST_CASE("every vertex shader gets a position that is the same in all passes") {
    // The mark itself: OpDecorate, 3 words long; the id of the position; Invariant.
    const auto marks = [](std::span<const std::uint32_t> code) {
        int count = 0;
        for (std::size_t i = 5; i < code.size(); i += code[i] >> 16) {
            REQUIRE((code[i] >> 16) > 0u);
            count += code[i] == (3u << 16 | 71u) && code[i + 2] == 18;
        }
        return count;
    };
    const std::span<const std::byte> vertex = shaders::test::vertexMain.spirv;
    const std::vector<std::uint32_t> marked = with_invariant_position(vertex);
    CHECK(marked.size() * 4 == vertex.size() + 12);
    CHECK(marks(marked) == 1);
    CHECK(with_invariant_position(std::as_bytes(std::span(marked))) == marked);  // not twice

    const std::span<const std::byte> fragment = shaders::test::fragmentMain.spirv;
    const std::vector<std::uint32_t> same = with_invariant_position(fragment);
    REQUIRE(same.size() * 4 == fragment.size());
    CHECK(std::memcmp(same.data(), fragment.data(), fragment.size()) == 0);

    CHECK(with_invariant_position({}).empty());
    CHECK(with_invariant_position(vertex.first(vertex.size() - 4)).size() * 4 <= vertex.size() + 8);  // cut off
}

TEST_CASE("reversed depth, blending, push constant matrix, scissor and load") {
    Device* d = device();
    if (!d) return;
    const Texture target = make_target(*d, 64, 64);
    const Texture depth = must(d->create_texture({.format = Format::Depth32Float,
                                                  .width = 64,
                                                  .height = 64,
                                                  .usage = TextureUsage::DepthTarget | TextureUsage::ShaderRead,
                                                  .name = "depth"}));
    const PipelineLayout layout = push_layout(*d);
    GraphicsPipelineDesc desc = vertex_pipeline(layout, Format::RGBA8Unorm);
    desc.depth.format = Format::Depth32Float;
    const Pipeline solid = must(d->create_graphics_pipeline(desc));
    desc.colors[0].blend = Blend::Alpha;
    desc.depth.write = false;
    const Pipeline glass = must(d->create_graphics_pipeline(desc));
    std::vector<Vertex> data = quad(-1, -1, 1, 1, 0.8f);          // near
    const std::vector<Vertex> far_quad = quad(-1, -1, 1, 1, 0.2f);
    data.insert(data.end(), far_quad.begin(), far_quad.end());
    const Buffer buffer = vertices(*d, data);

    CommandList& commands = d->begin_frame();
    commands.transition(target, State::ColorTarget);
    commands.transition(depth, State::DepthWrite);
    commands.begin_rendering({.colors = {{.view = {target}}}, .depth = {.view = {depth}}});
    commands.set_pipeline(solid);
    commands.set_vertex_buffer(0, buffer);
    // Left half only: x is scaled by one half and moved. The translation is in the last column.
    Push left = tinted(1, 0, 0);
    left.transform[0] = 0.5f;
    left.transform[12] = -0.5f;
    commands.push_constants(left);
    commands.draw({.vertex_count = 6});
    commands.push_constants(tinted(0, 1, 0));
    commands.draw({.vertex_count = 6, .first_vertex = 6});  // hidden on the left, visible on the right
    commands.end_rendering();

    // A second pass on the same targets.
    commands.transition(target, State::ColorTarget);
    commands.transition(depth, State::DepthRead);
    commands.begin_rendering({.colors = {{.view = {target}, .load = Load::Keep}},
                              .depth = {.view = {depth}, .load = Load::Keep, .read_only = true}});
    commands.set_pipeline(glass);
    commands.set_vertex_buffer(0, buffer);
    commands.set_scissor({0, 32, 64, 32});
    commands.push_constants(tinted(0, 0, 1, 0.5f));
    commands.draw({.vertex_count = 6});
    commands.end_rendering();
    must(d->end_frame());

    const Pixels pixels = must(d->read_texture(target));
    CHECK(pixel(pixels, 10, 10) == Rgba{255, 0, 0, 255});
    CHECK(pixel(pixels, 50, 10) == Rgba{0, 255, 0, 255});
    CHECK(similar(pixel(pixels, 10, 50), Rgba{128, 0, 128, 255}));
    CHECK(similar(pixel(pixels, 50, 50), Rgba{0, 128, 128, 255}));
    const Pixels depths = must(d->read_texture(depth));
    float value = 0;
    std::memcpy(&value, depths.data.data(), sizeof(value));
    CHECK(value == doctest::Approx(0.8f));
    for (const Pipeline p : {solid, glass})
        d->destroy(p);
    d->destroy(buffer);
    d->destroy(target);
    d->destroy(depth);
    expect_no_messages(*d);
}

TEST_CASE("textures, samplers and sRGB") {
    Device* d = device();
    if (!d) return;
    const PipelineLayout layout = must(d->create_pipeline_layout(
        {.push_constants = sizeof(Push),
         .groups = {{{{.type = BindingType::Texture, .slot = 0}, {.type = BindingType::Sampler, .slot = 0}}}},
         .name = "textured"}));
    CHECK(layout == must(d->create_pipeline_layout({.push_constants = sizeof(Push),
                                                    .groups = {{{{.type = BindingType::Texture, .slot = 0},
                                                                 {.type = BindingType::Sampler, .slot = 0}}}}})));
    GraphicsPipelineDesc desc = vertex_pipeline(layout, Format::RGBA8Unorm);
    desc.shaders[1] = shaders::test::texturedMain;
    const Pipeline pipeline = must(d->create_graphics_pipeline(desc));
    // Top left red, top right green, bottom left blue, bottom right grey 188, which is half as bright as white.
    const std::array<std::uint8_t, 16> colors{255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 188, 188, 188, 255};
    const std::span<const std::byte> data = std::as_bytes(std::span(colors));
    const Texture picture =
        must(d->create_texture({.format = Format::RGBA8Srgb, .width = 2, .height = 2, .name = "picture"}, {&data, 1}));
    const Sampler sampler =
        must(d->create_sampler({.min = Filter::Nearest, .mag = Filter::Nearest, .name = "nearest"}));
    const std::array entries{BindGroupEntry::sampled(0, {picture}), BindGroupEntry::sampling(0, sampler)};
    const BindGroup group = must(d->create_bind_group(layout, 1, entries));
    const Texture target = make_target(*d, 64, 64);
    const Buffer buffer = vertices(*d, quad(-1, -1, 1, 1, 0.5f));

    for (int i = 0; i < 5; ++i) {  // more frames than fit in flight
        CommandList& commands = d->begin_frame();
        commands.transition(target, State::ColorTarget);
        commands.begin_rendering({.colors = {{.view = {target}}}});
        commands.set_pipeline(pipeline);
        commands.bind_group(1, i % 2 == 0 ? group : must(d->transient_bind_group(layout, 1, entries)));
        commands.set_vertex_buffer(0, buffer);
        commands.push_constants(Push{});
        commands.draw({.vertex_count = 6});
        commands.end_rendering();
        must(d->end_frame());
    }
    const Pixels pixels = must(d->read_texture(target));
    CHECK(pixel(pixels, 16, 16) == Rgba{255, 0, 0, 255});
    CHECK(pixel(pixels, 48, 16) == Rgba{0, 255, 0, 255});
    CHECK(pixel(pixels, 16, 48) == Rgba{0, 0, 255, 255});
    CHECK(similar(pixel(pixels, 48, 48), Rgba{128, 128, 128, 255}));

    // Mistakes are errors, not crashes.
    CHECK_FALSE(d->create_bind_group(layout, 1, std::span(entries).first(1)));
    CHECK_FALSE(d->create_bind_group(layout, 2, entries));
    CHECK_FALSE(d->create_bind_group(layout, 1, std::array{BindGroupEntry::sampled(5, {picture})}));
    CHECK_FALSE(d->transient_bind_group(layout, 1, entries));
    CHECK_FALSE(d->create_pipeline_layout({.groups = {{{{.type = BindingType::Texture, .slot = 0, .count = 4},
                                                        {.type = BindingType::Texture, .slot = 3}}}}}));
    d->destroy(group);
    d->destroy(pipeline);
    d->destroy(sampler);
    d->destroy(buffer);
    d->destroy(picture);
    d->destroy(target);
    expect_no_messages(*d);
}

TEST_CASE("bindless textures") {
    Device* d = device();
    if (!d || !d->capabilities().bindless) return;
    const PipelineLayout layout = must(d->create_pipeline_layout(
        {.push_constants = sizeof(Push),
         .groups = {{},
                    {{{.type = BindingType::Sampler, .slot = 0},
                      {.type = BindingType::Texture, .slot = 0, .count = 1000, .bindless = true}}}},
         .name = "bindless"}));
    GraphicsPipelineDesc desc = vertex_pipeline(layout, Format::RGBA8Unorm);
    desc.shaders[1] = shaders::test::bindlessMain;
    const Pipeline pipeline = must(d->create_graphics_pipeline(desc));
    const Sampler sampler = must(d->create_sampler({}));
    const BindGroup group = must(d->create_bind_group(layout, 2, std::array{BindGroupEntry::sampling(0, sampler)}));
    std::vector<Texture> textures;
    for (std::uint32_t i = 0; i < 4; ++i) {
        const std::array<std::uint8_t, 4> color{static_cast<std::uint8_t>(i * 60), 10, 20, 255};
        const std::span<const std::byte> data = std::as_bytes(std::span(color));
        textures.push_back(must(d->create_texture({.name = "one pixel"}, {&data, 1})));
        // The elements between stay empty.
        must(d->update_bind_group(group, std::array{BindGroupEntry::sampled(0, {textures.back()}, i * 7)}));
    }
    CHECK_FALSE(d->update_bind_group(group, std::array{BindGroupEntry::sampled(0, {textures[0]}, 1000)}));
    const Texture target = make_target(*d, 64, 16);
    const Buffer buffer = vertices(*d, quad(-1, -1, 1, 1, 0.5f));
    CommandList& commands = d->begin_frame();
    commands.transition(target, State::ColorTarget);
    commands.begin_rendering({.colors = {{.view = {target}}}});
    commands.set_pipeline(pipeline);
    commands.bind_group(2, group);
    commands.set_vertex_buffer(0, buffer);
    commands.push_constants(Push{});
    commands.draw({.vertex_count = 6});
    commands.end_rendering();
    must(d->end_frame());
    const Pixels pixels = must(d->read_texture(target));
    for (int i = 0; i < 4; ++i)
        CHECK(pixel(pixels, i * 16 + 8, 8) == Rgba{i * 60, 10, 20, 255});
    for (const Texture texture : textures)
        d->destroy(texture);
    d->destroy(group);
    d->destroy(sampler);
    d->destroy(pipeline);
    d->destroy(buffer);
    d->destroy(target);
    expect_no_messages(*d);
}

TEST_CASE("compute: structures have the same layout in C++ and Slang") {
    Device* d = device();
    if (!d) return;
    struct Element {
        float a[3];
        float b;
        float c[2];
        std::uint32_t d;
        std::uint32_t e;
    };
    static_assert(sizeof(Element) == 32);
    struct Settings {
        float transform[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 10, 20, 30, 1};  // moves by (10, 20, 30)
        float offset[3] = {0.5f, 0.25f, 0.125f};
        float scale = 2.0f;
        std::uint32_t count = 0;
        std::uint32_t pad[3] = {};
    };
    const PipelineLayout layout =
        must(d->create_pipeline_layout({.groups = {{{{.type = BindingType::ConstantBuffer, .slot = 0},
                                                     {.type = BindingType::StructuredBuffer, .slot = 0},
                                                     {.type = BindingType::StorageBuffer, .slot = 0}}}},
                                        .name = "compute"}));
    const Pipeline pipeline =
        must(d->create_compute_pipeline({.layout = layout, .shader = shaders::compute::layoutMain, .name = "layout"}));
    std::vector<Element> elements;
    for (std::uint32_t i = 0; i < 10; ++i) {
        const auto f = static_cast<float>(i);
        elements.push_back({{f, f * 2, f * 3}, 100, {1000, 10000}, i, 7});
    }
    const Buffer input = must(d->create_buffer(
        {.size = elements.size() * 32, .usage = BufferUsage::ShaderRead, .name = "elements"}, bytes_of(elements)));
    const Buffer output = must(d->create_buffer(
        {.size = 160, .usage = BufferUsage::ShaderWrite | BufferUsage::ShaderRead, .name = "results"}));

    CommandList& commands = d->begin_frame();
    Settings settings;
    settings.count = 10;
    const std::array entries{BindGroupEntry::constants(0, must(d->transient_constants(settings))),
                             BindGroupEntry::structured(0, {.buffer = input, .stride = 32}),
                             BindGroupEntry::storage(0, BufferBinding{.buffer = output, .stride = 16})};
    commands.transition(output, State::ShaderWriteCompute);
    commands.set_pipeline(pipeline);
    commands.bind_group(1, must(d->transient_bind_group(layout, 1, entries)));
    commands.dispatch({.x = 3});
    must(d->end_frame());

    const std::vector<std::byte> bytes = must(d->read_buffer(output));
    std::array<float, 40> results{};
    std::memcpy(results.data(), bytes.data(), sizeof(results));
    for (std::size_t i = 0; i < 10; ++i) {
        const auto f = static_cast<float>(i);
        CHECK(results[i * 4] == doctest::Approx((f + 10) * 2 + 0.5));
        CHECK(results[i * 4 + 1] == doctest::Approx((f * 2 + 20) * 2 + 0.25));
        CHECK(results[i * 4 + 2] == doctest::Approx((f * 3 + 30) * 2 + 0.125));
        CHECK(results[i * 4 + 3] == doctest::Approx(11107 + f));
    }
    d->destroy(input);
    d->destroy(output);
    d->destroy(pipeline);
    expect_no_messages(*d);
}

TEST_CASE("compute writes a texture") {
    Device* d = device();
    if (!d) return;
    const PipelineLayout layout = must(
        d->create_pipeline_layout({.groups = {{{{.type = BindingType::StorageTexture, .slot = 1}}}}, .name = "image"}));
    const Pipeline pipeline =
        must(d->create_compute_pipeline({.layout = layout, .shader = shaders::compute::computeMain, .name = "image"}));
    const Texture image = must(d->create_texture(
        {.width = 100, .height = 50, .usage = TextureUsage::ShaderRead | TextureUsage::ShaderWrite, .name = "image"}));
    const BindGroup group =
        must(d->create_bind_group(layout, 1, std::array{BindGroupEntry::storage(1, TextureView{image})}));
    CommandList& commands = d->begin_frame();
    commands.transition(image, State::ShaderWriteCompute);
    commands.set_pipeline(pipeline);
    commands.bind_group(1, group);
    commands.dispatch({13, 7, 1});
    commands.transition(image, State::ShaderWriteCompute);  // waits for the first
    commands.dispatch({13, 7, 1});
    commands.transition(image, State::ShaderRead);
    must(d->end_frame());
    const Pixels pixels = must(d->read_texture(image));
    CHECK(similar(pixel(pixels, 99, 49), Rgba{99, 49, 255, 255}, 1));
    CHECK(similar(pixel(pixels, 3, 40), Rgba{3, 40, 255, 255}, 1));
    d->destroy(group);
    d->destroy(image);
    d->destroy(pipeline);
    expect_no_messages(*d);
}

TEST_CASE("graphics, compute and graphics again in one frame") {
    Device* d = device();
    if (!d) return;
    const PipelineLayout image_layout = must(
        d->create_pipeline_layout({.groups = {{{{.type = BindingType::StorageTexture, .slot = 1}}}}, .name = "image"}));
    const Pipeline compute = must(
        d->create_compute_pipeline({.layout = image_layout, .shader = shaders::compute::computeMain, .name = "image"}));
    const Texture image =
        must(d->create_texture({.width = 8, .height = 8, .usage = TextureUsage::ShaderWrite, .name = "image"}));
    const Pipeline graphics = must(d->create_graphics_pipeline(vertex_pipeline(push_layout(*d), Format::RGBA8Unorm)));
    const Texture target = make_target(*d, 16, 16);
    const Buffer buffer = vertices(*d, quad(-1, -1, 1, 1, 0.5f));

    CommandList& commands = d->begin_frame();
    for (const bool green : {false, true}) {
        commands.transition(target, State::ColorTarget);
        commands.begin_rendering({.colors = {{.view = {target}}}});
        commands.set_pipeline(graphics);
        commands.set_vertex_buffer(0, buffer);
        commands.push_constants(tinted(green ? 0.0f : 1.0f, green ? 1.0f : 0.0f, 0));
        commands.draw({.vertex_count = 6});
        commands.end_rendering();

        commands.transition(image, State::ShaderWriteCompute);
        commands.set_pipeline(compute);
        const std::array entries{BindGroupEntry::storage(1, TextureView{image})};
        commands.bind_group(1, must(d->transient_bind_group(image_layout, 1, entries)));
        commands.dispatch({});
    }
    must(d->end_frame());
    CHECK(pixel(must(d->read_texture(target)), 8, 8) == Rgba{0, 255, 0, 255});
    d->destroy(compute);
    d->destroy(graphics);
    d->destroy(image);
    d->destroy(target);
    d->destroy(buffer);
    expect_no_messages(*d);
}

TEST_CASE("indirect draws written by a compute shader") {
    Device* d = device();
    if (!d) return;
    const PipelineLayout layout =
        must(d->create_pipeline_layout({.groups = {{},
                                                   {{{.type = BindingType::StorageBuffer, .slot = 0},
                                                     {.type = BindingType::StorageBuffer, .slot = 1}}}},
                                        .name = "draws"}));
    const Pipeline fill =
        must(d->create_compute_pipeline({.layout = layout, .shader = shaders::compute::drawsMain, .name = "draws"}));
    const Pipeline pipeline = must(d->create_graphics_pipeline(vertex_pipeline(push_layout(*d), Format::RGBA8Unorm)));
    const auto usage = BufferUsage::Indirect | BufferUsage::ShaderWrite;
    const Buffer draws = must(d->create_buffer({.size = 64, .usage = usage, .name = "draws"}));
    const Buffer count = must(d->create_buffer({.size = 4, .usage = usage, .name = "count"}));
    std::vector<Vertex> data = quad(-1, 0, 1, 1, 0.5f);  // draws 0 and 1
    const std::vector<Vertex> more = quad(-1, -1, 1, 0, 0.5f);  // draws 2 and 3
    data.insert(data.end(), more.begin(), more.end());
    const Buffer buffer = vertices(*d, data);
    const Texture target = make_target(*d, 32, 32);

    CommandList& commands = d->begin_frame();
    commands.transition(draws, State::ShaderWriteCompute);
    commands.transition(count, State::ShaderWriteCompute);
    commands.set_pipeline(fill);
    commands.bind_group(2, must(d->transient_bind_group(
                               layout, 2,
                               std::array{BindGroupEntry::storage(0, BufferBinding{.buffer = draws, .stride = 16}),
                                          BindGroupEntry::storage(1, BufferBinding{.buffer = count, .stride = 4})})));
    commands.dispatch({});
    commands.transition(draws, State::IndirectBuffer);
    commands.transition(count, State::IndirectBuffer);
    commands.transition(target, State::ColorTarget);
    commands.begin_rendering({.colors = {{.view = {target}}}});
    commands.set_pipeline(pipeline);
    commands.set_vertex_buffer(0, buffer);
    commands.push_constants(tinted(1, 1, 0));
    const bool counted = d->capabilities().draw_indirect_count;
    commands.draw_indirect({.arguments = draws, .max_count = counted ? 4u : 2u, .count = counted ? count : Buffer{}});
    commands.end_rendering();
    must(d->end_frame());
    const Pixels pixels = must(d->read_texture(target));
    CHECK(pixel(pixels, 5, 5) == Rgba{255, 255, 0, 255});
    CHECK(pixel(pixels, 28, 10) == Rgba{255, 255, 0, 255});
    CHECK(pixel(pixels, 5, 28) == Rgba{0, 0, 0, 255});
    for (const Buffer b : {draws, count, buffer})
        d->destroy(b);
    d->destroy(fill);
    d->destroy(pipeline);
    d->destroy(target);
    expect_no_messages(*d);
}

TEST_CASE("mesh shaders") {
    Device* d = device();
    if (!d || !d->capabilities().mesh_shaders) return;
    GraphicsPipelineDesc desc;
    desc.layout = must(d->create_pipeline_layout({.name = "empty"}));
    desc.shaders = {shaders::test::meshMain, shaders::test::meshFragmentMain};
    desc.colors = {{.format = Format::RGBA8Unorm}};
    desc.name = "mesh";
    const Pipeline pipeline = must(d->create_graphics_pipeline(desc));
    const Texture target = make_target(*d, 16, 16);
    CommandList& commands = d->begin_frame();
    commands.transition(target, State::ColorTarget);
    commands.begin_rendering({.colors = {{.view = {target}}}});
    commands.set_pipeline(pipeline);
    commands.draw_mesh_tasks({});
    commands.end_rendering();
    must(d->end_frame());
    CHECK(pixel(must(d->read_texture(target)), 8, 8) == Rgba{0, 255, 0, 255});
    d->destroy(pipeline);
    d->destroy(target);
    expect_no_messages(*d);
}

TEST_CASE("multisampling with resolve") {
    Device* d = device();
    if (!d) return;
    const Texture many = must(d->create_texture(
        {.width = 32, .height = 32, .samples = 4, .usage = TextureUsage::ColorTarget, .name = "samples"}));
    const Texture target = make_target(*d, 32, 32);
    GraphicsPipelineDesc desc = vertex_pipeline(push_layout(*d), Format::RGBA8Unorm);
    desc.samples = 4;
    const Pipeline pipeline = must(d->create_graphics_pipeline(desc));
    const Buffer buffer = vertices(*d, quad(-1, -1, 1, 1, 0.5f));
    CommandList& commands = d->begin_frame();
    commands.transition(many, State::ColorTarget);
    commands.transition(target, State::ResolveTarget);
    commands.begin_rendering({.colors = {{.view = {many}, .store = Store::Discard, .resolve = {target}}}});
    commands.set_pipeline(pipeline);
    commands.set_vertex_buffer(0, buffer);
    commands.push_constants(tinted(1, 1, 1));
    commands.draw({.vertex_count = 3});  // one triangle: a diagonal edge
    commands.end_rendering();
    must(d->end_frame());
    const Pixels pixels = must(d->read_texture(target));
    CHECK(pixel(pixels, 28, 28) == Rgba{255, 255, 255, 255});
    CHECK(pixel(pixels, 3, 3) == Rgba{0, 0, 0, 255});
    const int edge = pixel(pixels, 16, 15)[0];
    CHECK(edge > 0);
    CHECK(edge < 255);
    d->destroy(pipeline);
    d->destroy(buffer);
    d->destroy(many);
    d->destroy(target);
    expect_no_messages(*d);
}

TEST_CASE("wrong commands are logged and skipped") {
    Device* d = device();
    if (!d) return;
    const log::Level level = log::level();
    log::set_level(log::Level::Off);
    CommandList& commands = d->begin_frame();
    commands.draw({.vertex_count = 3});
    commands.end_rendering();
    commands.set_pipeline({});
    commands.bind_group(1, {});
    commands.dispatch({});
    commands.transition(Texture{}, State::ShaderRead);
    commands.begin_rendering({});
    commands.set_viewport({0, 0, 1, 1});
    must(d->end_frame());
    CHECK_FALSE(d->end_frame());
    log::set_level(level);
    expect_no_messages(*d);
}

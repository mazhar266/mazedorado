#include "scene_lens.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "shaders/camera.hpp"

namespace maze::scene {

using gpu::BindGroupEntry;
using gpu::BindingType;
using gpu::Format;
using gpu::State;

namespace {
constexpr int kTile = 16;  // as in camera.slang
constexpr float kLargestDisc = 0.028f;  // parts of the height of the picture
constexpr float kLongestWay = 0.06f;

Vec4 size_of(int width, int height) {
    const auto w = static_cast<float>(width), h = static_cast<float>(height);
    return {w, h, 1.0f / w, 1.0f / h};
}
}  // namespace

struct CameraEffects::Push {
    Vec4 size, source;
    float focus = 1, lens = 0, largest = 0;
    std::uint32_t rings = 3;
    float shutter = 0, seconds = 0, speed = 1, low = 0;
    float high = 0;
    Float2 unused;
    std::uint32_t flags = 0;
};

CameraEffects::~CameraEffects() {
    for (const gpu::Pipeline p :
         {prepare_, lens_tiles_, blur_, fill_, apply_, motion_tiles_, motion_blur_, count_, expose_})
        if (p) device_.destroy(p);
    if (counts_) device_.destroy(counts_);
    if (nothing_) device_.destroy(nothing_);
}

Result<void> CameraEffects::init(gpu::Sampler smooth) {
    using B = BindingType;
    smooth_ = smooth;
    gpu::BindGroupLayout group{{{.type = B::ConstantBuffer, .slot = 0},
                                {.type = B::StorageTexture, .slot = 0},
                                {.type = B::StorageBuffer, .slot = 1},
                                {.type = B::Sampler, .slot = 0}}};
    for (std::uint32_t slot = 0; slot < 5; ++slot)
        group.bindings.push_back({.type = B::Texture, .slot = slot});
    Result<gpu::PipelineLayout> layout =
        device_.create_pipeline_layout({.push_constants = sizeof(Push), .groups = {group}, .name = "camera"});
    if (!layout) return Error{layout.error()};
    layout_ = layout.value();
    namespace code = shaders::camera;
    for (const auto& [target, shader] :
         {std::pair{&prepare_, &code::lensPrepareMain}, std::pair{&lens_tiles_, &code::lensTilesMain},
          std::pair{&blur_, &code::lensBlurMain}, std::pair{&fill_, &code::lensFillMain},
          std::pair{&apply_, &code::lensApplyMain}, std::pair{&motion_tiles_, &code::motionTilesMain},
          std::pair{&motion_blur_, &code::motionBlurMain}, std::pair{&count_, &code::exposureCountMain},
          std::pair{&expose_, &code::exposureMain}}) {
        Result<gpu::Pipeline> made =
            device_.create_compute_pipeline({.layout = layout_, .shader = *shader, .name = shader->entry});
        if (!made) return Error{made.error()};
        *target = made.value();
    }
    const std::vector<std::uint32_t> empty(kExposureBins + 4);
    Result<gpu::Buffer> buffer =
        device_.create_buffer({.size = empty.size() * sizeof(std::uint32_t),
                               .usage = gpu::BufferUsage::ShaderRead | gpu::BufferUsage::ShaderWrite,
                               .name = "exposure"},
                              std::as_bytes(std::span(empty)));
    if (!buffer) return Error{buffer.error()};
    counts_ = buffer.value();
    Result<gpu::Texture> nothing =
        device_.create_texture({.format = Format::RGBA16Float,
                                .usage = gpu::TextureUsage::ShaderRead | gpu::TextureUsage::ShaderWrite,
                                .name = "nothing"});
    if (!nothing) return Error{nothing.error()};
    nothing_ = nothing.value();
    return {};
}

void CameraEffects::run(PassContext& pass, gpu::Pipeline pipeline, const Push& push, const Inputs& in,
                        gpu::Texture colors, gpu::Texture depth, gpu::Texture motion, gpu::Texture tiles,
                        gpu::Texture blurred, gpu::Texture output, int width, int height) {
    const auto sampled = [&](std::uint32_t slot, gpu::Texture texture) {
        return BindGroupEntry::sampled(slot, {.texture = texture ? texture : in.white});
    };
    const std::array entries{BindGroupEntry::constants(0, in.frame),
                             sampled(0, colors),
                             sampled(1, depth),
                             sampled(2, motion),
                             sampled(3, tiles),
                             sampled(4, blurred),
                             BindGroupEntry::storage(0, gpu::TextureView{.texture = output}),
                             BindGroupEntry::storage(1, gpu::BufferBinding{counts_, 0, 0, 4}),
                             BindGroupEntry::sampling(0, smooth_)};
    const Result<gpu::BindGroup> group = device_.transient_bind_group(layout_, 1, entries);
    if (!check(group, "camera")) return;
    pass.commands.set_pipeline(pipeline);
    pass.commands.bind_group(1, group.value());
    pass.commands.push_constants(push);
    pass.commands.dispatch(
        {static_cast<std::uint32_t>((width + 7) / 8), static_cast<std::uint32_t>((height + 7) / 8), 1});
}

float CameraEffects::lens_radius(float focus, float f_stop, float projection_y) {
    constexpr float kFilm = 0.024f;  // metres, its height
    const float length = 0.5f * kFilm * std::max(std::abs(projection_y), 1e-3f);
    const float opening = length / std::max(f_stop, 0.01f);
    return opening * length / std::max(focus - length, 0.01f) / kFilm * 0.5f;
}

GraphTexture CameraEffects::add_focus(RenderGraph& graph, const Inputs& in, float focus, float lens, int quality) {
    const int half_width = (in.width + 1) / 2, half_height = (in.height + 1) / 2;
    const int tiles_x = (half_width + kTile / 2 - 1) / (kTile / 2), tiles_y = (half_height + kTile / 2 - 1) / (kTile / 2);
    const auto picture = [&](Format format, int w, int h, const char* name) {
        return graph.create({.format = format, .width = w, .height = h, .name = name});
    };
    const GraphTexture small_id = picture(Format::RGBA16Float, half_width, half_height, "picture for the lens");
    const GraphTexture tiles_id = picture(Format::RG16Float, tiles_x, tiles_y, "blur in tiles");
    const GraphTexture blurred_id = picture(Format::RGBA16Float, half_width, half_height, "blurred by the lens");
    const GraphTexture filled_id = picture(Format::RGBA16Float, half_width, half_height, "blurred by the lens");
    const GraphTexture result_id = picture(Format::RGBA16Float, in.width, in.height, "seen through the lens");
    Push small;
    small.size = size_of(half_width, half_height);
    small.source = size_of(in.width, in.height);
    small.focus = focus;
    small.lens = lens;
    small.largest = kLargestDisc;
    small.rings = quality == 1 ? 2u : quality == 2 ? 3u : 5u;
    graph.add_pass("focus")
        .read(in.picture, State::ShaderReadCompute)
        .read(in.depth, State::ShaderReadCompute)
        .write(small_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& p) {
            run(p, prepare_, small, in, p.texture(in.picture), p.texture(in.depth), {}, {}, {}, p.texture(small_id),
                half_width, half_height);
        });
    Push tiles = small;
    tiles.size = size_of(tiles_x, tiles_y);
    tiles.source = small.size;
    graph.add_pass("focus tiles")
        .read(small_id, State::ShaderReadCompute)
        .write(tiles_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& p) {
            run(p, lens_tiles_, tiles, in, p.texture(small_id), {}, {}, {}, {}, p.texture(tiles_id), tiles_x, tiles_y);
        });
    Push blur = small;
    blur.source = small.size;
    graph.add_pass("focus blur")
        .read(small_id, State::ShaderReadCompute)
        .read(tiles_id, State::ShaderReadCompute)
        .write(blurred_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& p) {
            run(p, blur_, blur, in, p.texture(small_id), {}, {}, p.texture(tiles_id), {}, p.texture(blurred_id),
                half_width, half_height);
        });
    graph.add_pass("focus fill")
        .read(blurred_id, State::ShaderReadCompute)
        .read(small_id, State::ShaderReadCompute)
        .write(filled_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& p) {
            run(p, fill_, blur, in, p.texture(blurred_id), {}, {}, p.texture(small_id), {}, p.texture(filled_id),
                half_width, half_height);
        });
    Push whole = small;
    whole.size = small.source;
    whole.source = small.size;
    graph.add_pass("focus result")
        .read(in.picture, State::ShaderReadCompute)
        .read(in.depth, State::ShaderReadCompute)
        .read(filled_id, State::ShaderReadCompute)
        .read(small_id, State::ShaderReadCompute)
        .write(result_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& p) {
            run(p, apply_, whole, in, p.texture(in.picture), p.texture(in.depth), {}, p.texture(small_id),
                p.texture(filled_id), p.texture(result_id), in.width, in.height);
        });
    return result_id;
}

GraphTexture CameraEffects::add_motion_blur(RenderGraph& graph, const Inputs& in, float shutter, bool sky_moves) {
    const int tiles_x = (in.width + kTile - 1) / kTile, tiles_y = (in.height + kTile - 1) / kTile;
    const GraphTexture tiles_id = graph.create(
        {.format = Format::RG16Float, .width = tiles_x, .height = tiles_y, .name = "motion in tiles"});
    const GraphTexture result_id = graph.create(
        {.format = Format::RGBA16Float, .width = in.width, .height = in.height, .name = "blurred by motion"});
    Push whole;
    whole.size = whole.source = size_of(in.width, in.height);
    whole.shutter = shutter;
    whole.largest = kLongestWay;
    whole.flags = sky_moves ? 1 : 0;
    Push tiles = whole;
    tiles.size = size_of(tiles_x, tiles_y);
    graph.add_pass("motion tiles")
        .read(in.depth, State::ShaderReadCompute)
        .read(in.motion, State::ShaderReadCompute)
        .write(tiles_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& p) {
            run(p, motion_tiles_, tiles, in, {}, p.texture(in.depth), p.texture(in.motion), {}, {}, p.texture(tiles_id),
                tiles_x, tiles_y);
        });
    graph.add_pass("motion blur")
        .read(in.picture, State::ShaderReadCompute)
        .read(in.depth, State::ShaderReadCompute)
        .read(in.motion, State::ShaderReadCompute)
        .read(tiles_id, State::ShaderReadCompute)
        .write(result_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& p) {
            run(p, motion_blur_, whole, in, p.texture(in.picture), p.texture(in.depth), p.texture(in.motion),
                p.texture(tiles_id), {}, p.texture(result_id), in.width, in.height);
        });
    return result_id;
}

GraphBuffer CameraEffects::add_exposure(RenderGraph& graph, const Inputs& in, const Exposure& exposure) {
    const GraphBuffer counts_id = graph.import("exposure", counts_);
    Push push;
    const int width = std::max(1, in.width / 4), height = std::max(1, in.height / 4);
    push.size = size_of(width, height);
    push.source = size_of(in.width, in.height);
    push.low = std::min(exposure.low, exposure.high);
    push.high = std::max(exposure.low, exposure.high);
    push.speed = exposure.speed;
    push.seconds = exposed_ ? exposure.seconds : -1.0f;
    exposed_ = true;
    const GraphTexture nothing_id = graph.import("nothing", nothing_, true);
    graph.add_pass("count brightness")
        .read(in.picture, State::ShaderReadCompute)
        .write(counts_id, State::ShaderWriteCompute)
        .write(nothing_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& p) {
            run(p, count_, push, in, p.texture(in.picture), {}, {}, {}, {}, p.texture(nothing_id), width, height);
        });
    graph.add_pass("exposure")
        .write(counts_id, State::ShaderWriteCompute)
        .write(nothing_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& p) {
            run(p, expose_, push, in, {}, {}, {}, {}, {}, p.texture(nothing_id), 1, 1);
        });
    return counts_id;
}

}  // namespace maze::scene

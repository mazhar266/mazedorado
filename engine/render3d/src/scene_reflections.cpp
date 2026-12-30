#include "scene_reflections.hpp"

#include <algorithm>

#include "shaders/reflections.hpp"

namespace maze::scene {

using gpu::BindGroupEntry;
using gpu::BindingType;
using gpu::Format;
using gpu::State;

namespace {

struct Push {
    Vec4 size;
    std::uint32_t scale = 2, steps = 0, moving = 0, has_history = 0;
    float strength = 1, levels = 0;
    Float2 unused;
};
struct Textures {  // what a pass does not use is white
    gpu::Texture depth = {}, surface = {}, colors = {}, traced = {}, distances = {}, history = {}, motion = {};
    gpu::TextureView output = {}, distance_output = {};
};
constexpr int kLevels = 6;

}  // namespace

Reflections::~Reflections() {
    release();
    for (const gpu::Pipeline p : {trace_, calm_, apply_})
        if (p) device_.destroy(p);
}

std::uint64_t Reflections::memory() const {
    std::uint64_t sum = 0;
    for (const gpu::Texture t : history_)
        sum += texture_bytes(device_, t);
    return sum;
}

void Reflections::release() {
    for (gpu::Texture& t : history_) {
        if (t) device_.destroy(t);
        t = {};
    }
    width_ = height_ = 0;
    valid_ = false;
}

Result<void> Reflections::init(gpu::Sampler smooth) {
    using B = BindingType;
    smooth_ = smooth;
    gpu::BindGroupLayout group{{{.type = B::ConstantBuffer, .slot = 0},
                                {.type = B::StorageTexture, .slot = 0},
                                {.type = B::StorageTexture, .slot = 1},
                                {.type = B::Sampler, .slot = 0}}};
    for (std::uint32_t slot = 0; slot < 8; ++slot)
        group.bindings.push_back({.type = B::Texture, .slot = slot});
    Result<gpu::PipelineLayout> layout =
        device_.create_pipeline_layout({.push_constants = sizeof(Push), .groups = {group}, .name = "reflections"});
    if (!layout) return Error{layout.error()};
    layout_ = layout.value();
    namespace code = shaders::reflections;
    for (const auto& [target, shader] : {std::pair{&trace_, &code::traceMain}, std::pair{&calm_, &code::calmMain},
                                         std::pair{&apply_, &code::applyMain}}) {
        Result<gpu::Pipeline> made =
            device_.create_compute_pipeline({.layout = layout_, .shader = *shader, .name = shader->entry});
        if (!made) return Error{made.error()};
        *target = made.value();
    }
    return {};
}

Result<void> Reflections::resize(int width, int height) {
    if (width == width_ && height == height_) return {};
    release();
    for (gpu::Texture& t : history_) {
        Result<gpu::Texture> made =
            device_.create_texture({.format = Format::RGBA16Float,
                                    .width = width,
                                    .height = height,
                                    .usage = gpu::TextureUsage::ShaderRead | gpu::TextureUsage::ShaderWrite,
                                    .name = "calm reflections"});
        if (!made) return Error{made.error()};
        t = made.value();
    }
    width_ = width;
    height_ = height;
    return {};
}

void Reflections::add_passes(RenderGraph& graph, const Inputs& in) {
    const int scale = in.quality >= 3 ? 1 : 2;
    const int width = (in.width + scale - 1) / scale, height = (in.height + scale - 1) / scale;
    // Without room for the last picture there is still this one.
    const bool room = check(resize(width, height), "reflections");
    if (!room) return;
    const std::size_t now = number_ & 1;
    const GraphTexture old_id = graph.import("last reflections", history_[1 - now], !valid_);
    const GraphTexture calm_id = graph.import("calm reflections", history_[now], true);
    const bool history = valid_ && in.history && in.motion;

    const int levels = std::min(kLevels, gpu::mip_count(width, height));
    const GraphTexture blurred_id = graph.create(
        {.format = Format::RGBA16Float, .width = width, .height = height, .mips = levels, .name = "blurred picture"});
    const GraphTexture traced_id =
        graph.create({.format = Format::RGBA16Float, .width = width, .height = height, .name = "found reflections"});
    const GraphTexture distance_id =
        graph.create({.format = Format::R16Float, .width = width, .height = height, .name = "length of reflections"});

    Push push;
    push.size = {static_cast<float>(width), static_cast<float>(height), 1.0f / static_cast<float>(width),
                 1.0f / static_cast<float>(height)};
    push.scale = static_cast<std::uint32_t>(scale);
    push.steps = in.quality == 1 ? 24u : in.quality == 2 ? 40u : 64u;
    push.moving = in.motion ? 1 : 0;
    push.has_history = history ? 1 : 0;
    push.strength = in.strength;
    push.levels = static_cast<float>(levels - 1);
    const auto run = [this, in, push](PassContext& pass, gpu::Pipeline pipeline, const Textures& t, int w, int h) {
        const auto sampled = [&](std::uint32_t slot, gpu::Texture texture) {
            return BindGroupEntry::sampled(slot, {.texture = texture ? texture : in.white});
        };
        const std::array entries{BindGroupEntry::constants(0, in.frame),
                                 sampled(0, t.depth),
                                 sampled(1, t.surface),
                                 sampled(2, t.colors),
                                 sampled(3, t.traced),
                                 sampled(4, t.distances),
                                 sampled(5, t.history),
                                 sampled(6, t.motion),
                                 BindGroupEntry::sampled(7, {.texture = in.cube}),
                                 BindGroupEntry::storage(0, t.output),
                                 BindGroupEntry::storage(1, t.distance_output.texture ? t.distance_output : t.output),
                                 BindGroupEntry::sampling(0, smooth_)};
        const Result<gpu::BindGroup> group = device_.transient_bind_group(layout_, 1, entries);
        if (!check(group, "reflections")) return;
        pass.commands.set_pipeline(pipeline);
        pass.commands.bind_group(1, group.value());
        pass.commands.push_constants(push);
        pass.commands.dispatch({static_cast<std::uint32_t>((w + 7) / 8), static_cast<std::uint32_t>((h + 7) / 8), 1});
    };

    graph.add_pass("blurred picture")
        .read(in.solid, State::ShaderReadCompute)
        .write(blurred_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& pass) {
            levels_.fill(pass, pass.texture(in.solid), pass.texture(blurred_id), true);
        });
    graph.add_pass("trace reflections")
        .read(in.depth, State::ShaderReadCompute)
        .read(in.surface, State::ShaderReadCompute)
        .read(blurred_id, State::ShaderReadCompute)
        .write(traced_id, State::ShaderWriteCompute)
        .write(distance_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& pass) {
            run(pass, trace_,
                {.depth = pass.texture(in.depth),
                 .surface = pass.texture(in.surface),
                 .colors = pass.texture(blurred_id),
                 .output = pass.view(traced_id),
                 .distance_output = pass.view(distance_id)},
                width, height);
        });
    {
        auto pass = graph.add_pass("calm reflections");
        for (const GraphTexture t : {in.depth, in.surface, traced_id, distance_id})
            pass.read(t, State::ShaderReadCompute);
        if (in.motion) pass.read(in.motion, State::ShaderReadCompute);
        if (history) pass.read(old_id, State::ShaderReadCompute);
        pass.write(calm_id, State::ShaderWriteCompute).run([=, this](PassContext& p) {
            run(p, calm_,
                {.depth = p.texture(in.depth),
                 .surface = p.texture(in.surface),
                 .traced = p.texture(traced_id),
                 .distances = p.texture(distance_id),
                 .history = history ? p.texture(old_id) : gpu::Texture{},
                 .motion = in.motion ? p.texture(in.motion) : gpu::Texture{},
                 .output = p.view(calm_id)},
                width, height);
        });
    }
    graph.add_pass("reflections")
        .read(in.depth, State::ShaderReadCompute)
        .read(in.surface, State::ShaderReadCompute)
        .read(in.solid, State::ShaderReadCompute)
        .read(calm_id, State::ShaderReadCompute)
        .read(in.specular, State::ShaderReadCompute)
        .write(in.output, State::ShaderWriteCompute)
        .run([=, this](PassContext& pass) {
            run(pass, apply_,
                {.depth = pass.texture(in.depth),
                 .surface = pass.texture(in.surface),
                 .colors = pass.texture(in.solid),
                 .traced = pass.texture(calm_id),
                 .output = pass.view(in.output)},
                in.width, in.height);
        });
}

void Reflections::finished(bool used) {
    ++number_;
    valid_ = used;
    unused_ = used ? 0 : unused_ + 1;
    if (unused_ == kKeepUnused) release();
}

}  // namespace maze::scene

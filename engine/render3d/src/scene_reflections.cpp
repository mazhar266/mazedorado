#include "scene_reflections.hpp"

#include <algorithm>
#include <tuple>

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

// Places in the buffer `work`, as in the shader. All numbers have 32 bits.
constexpr std::uint64_t kWorkSmall = 0, kWorkDraw = 3 * 4, kWorkLevels = 10 * 4;
constexpr std::uint64_t kWorkSize = kWorkLevels + kLevels * sizeof(gpu::DispatchArguments);

}  // namespace

Reflections::~Reflections() {
    release();
    for (const gpu::Pipeline p : {search_, decide_, trace_, calm_, apply_})
        if (p) device_.destroy(p);
    if (work_) device_.destroy(work_);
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

Result<void> Reflections::init(gpu::Sampler smooth, gpu::Format picture) {
    using B = BindingType;
    smooth_ = smooth;
    const auto layout = [&](gpu::PipelineLayout& target, std::initializer_list<std::uint32_t> textures,
                            std::initializer_list<gpu::Binding> others) -> Result<void> {
        gpu::BindGroupLayout group{{{.type = B::ConstantBuffer, .slot = 0}}};
        for (const std::uint32_t slot : textures)
            group.bindings.push_back({.type = B::Texture, .slot = slot});
        group.bindings.insert(group.bindings.end(), others);
        Result<gpu::PipelineLayout> made =
            device_.create_pipeline_layout({.push_constants = sizeof(Push), .groups = {group}, .name = "reflections"});
        if (!made) return Error{made.error()};
        target = made.value();
        return {};
    };
    if (Result<void> r = layout(search_layout_, {0, 1}, {{.type = B::StorageBuffer, .slot = 2}}); !r) return r;
    if (Result<void> r = layout(layout_, {0, 1, 2, 3, 4, 5, 6},
                                {{.type = B::StructuredBuffer, .slot = 8},
                                 {.type = B::StorageTexture, .slot = 0},
                                 {.type = B::StorageTexture, .slot = 1},
                                 {.type = B::Sampler, .slot = 0}});
        !r)
        return r;
    if (Result<void> r = layout(draw_layout_, {0, 1, 3, 7}, {{.type = B::Sampler, .slot = 0}}); !r) return r;
    namespace code = shaders::reflections;
    for (const auto& [target, l, shader] :
         {std::tuple{&search_, search_layout_, &code::searchMain},
          std::tuple{&decide_, search_layout_, &code::decideMain}, std::tuple{&trace_, layout_, &code::traceMain},
          std::tuple{&calm_, layout_, &code::calmMain}}) {
        Result<gpu::Pipeline> made =
            device_.create_compute_pipeline({.layout = l, .shader = *shader, .name = shader->entry});
        if (!made) return Error{made.error()};
        *target = made.value();
    }
    Result<gpu::Pipeline> drawn =
        device_.create_graphics_pipeline({.layout = draw_layout_,
                                          .shaders = {code::applyVertex, code::applyFragment},
                                          .cull = gpu::Cull::None,
                                          .colors = {{.format = picture, .blend = gpu::Blend::Additive}},
                                          .name = "reflections"});
    if (!drawn) return Error{drawn.error()};
    apply_ = drawn.value();
    const std::vector<std::byte> nothing(kWorkSize);
    Result<gpu::Buffer> work = device_.create_buffer(
        {.size = kWorkSize,
         .usage = gpu::BufferUsage::ShaderRead | gpu::BufferUsage::ShaderWrite | gpu::BufferUsage::Indirect,
         .name = "work for reflections"},
        nothing);
    if (!work) return Error{work.error()};
    work_ = work.value();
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
    const GraphBuffer work_id = graph.import("work for reflections", work_);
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
    const auto run = [this, in, push](PassContext& pass, gpu::Pipeline pipeline, const Textures& t) {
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
                                 BindGroupEntry::structured(8, {.buffer = work_, .stride = 4}),
                                 BindGroupEntry::storage(0, t.output),
                                 BindGroupEntry::storage(1, t.distance_output.texture ? t.distance_output : t.output),
                                 BindGroupEntry::sampling(0, smooth_)};
        const Result<gpu::BindGroup> group = device_.transient_bind_group(layout_, 1, entries);
        if (!check(group, "reflections")) return;
        pass.commands.set_pipeline(pipeline);
        pass.commands.bind_group(1, group.value());
        pass.commands.push_constants(push);
        pass.commands.dispatch_indirect(work_, kWorkSmall);
    };
    constexpr State kWork = State::IndirectBuffer | State::ShaderReadCompute;

    graph.add_pass("find reflections")
        .read(in.depth, State::ShaderReadCompute)
        .read(in.surface, State::ShaderReadCompute)
        .write(work_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& pass) {
            const std::array entries{BindGroupEntry::constants(0, in.frame),
                                     BindGroupEntry::sampled(0, pass.view(in.depth)),
                                     BindGroupEntry::sampled(1, pass.view(in.surface)),
                                     BindGroupEntry::storage(2, gpu::BufferBinding{work_, 0, 0, 4})};
            const Result<gpu::BindGroup> group = device_.transient_bind_group(search_layout_, 1, entries);
            if (!check(group, "reflections")) return;
            pass.commands.set_pipeline(search_);
            pass.commands.bind_group(1, group.value());
            pass.commands.push_constants(push);
            pass.commands.dispatch(
                {static_cast<std::uint32_t>((width + 7) / 8), static_cast<std::uint32_t>((height + 7) / 8), 1});
            pass.commands.transition(work_, State::ShaderWriteCompute);  // all of it is written before the next one
            pass.commands.set_pipeline(decide_);
            pass.commands.bind_group(1, group.value());
            pass.commands.push_constants(push);
            pass.commands.dispatch({1, 1, 1});
        });
    graph.add_pass("blurred picture")
        .read(in.lit, State::ShaderReadCompute)
        .read(work_id, kWork)
        .write(blurred_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& pass) {
            levels_.fill(pass, pass.texture(in.lit), pass.texture(blurred_id), true, work_, kWorkLevels);
        });
    graph.add_pass("trace reflections")
        .read(in.depth, State::ShaderReadCompute)
        .read(in.surface, State::ShaderReadCompute)
        .read(blurred_id, State::ShaderReadCompute)
        .read(work_id, kWork)
        .write(traced_id, State::ShaderWriteCompute)
        .write(distance_id, State::ShaderWriteCompute)
        .run([=, this](PassContext& pass) {
            run(pass, trace_,
                {.depth = pass.texture(in.depth),
                 .surface = pass.texture(in.surface),
                 .colors = pass.texture(blurred_id),
                 .output = pass.view(traced_id),
                 .distance_output = pass.view(distance_id)});
        });
    {
        auto pass = graph.add_pass("calm reflections");
        for (const GraphTexture t : {in.depth, in.surface, traced_id, distance_id})
            pass.read(t, State::ShaderReadCompute);
        pass.read(work_id, kWork);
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
                 .output = p.view(calm_id)});
        });
    }
    graph.add_pass("reflections")
        .read(in.depth, State::ShaderReadGraphics)
        .read(in.surface, State::ShaderReadGraphics)
        .read(calm_id, State::ShaderReadGraphics)
        .read(in.specular, State::ShaderReadGraphics)
        .read(work_id, State::IndirectBuffer)
        .write(in.lit, State::ColorTarget)
        .run([=, this](PassContext& pass) {
            const std::array entries{BindGroupEntry::constants(0, in.frame),
                                     BindGroupEntry::sampled(0, pass.view(in.depth)),
                                     BindGroupEntry::sampled(1, pass.view(in.surface)),
                                     BindGroupEntry::sampled(3, pass.view(calm_id)),
                                     BindGroupEntry::sampled(7, {.texture = in.cube}),
                                     BindGroupEntry::sampling(0, smooth_)};
            const Result<gpu::BindGroup> group = device_.transient_bind_group(draw_layout_, 1, entries);
            if (!check(group, "reflections")) return;
            pass.commands.begin_rendering({.colors = {{.view = pass.view(in.lit), .load = gpu::Load::Keep}}});
            pass.commands.set_pipeline(apply_);
            pass.commands.bind_group(1, group.value());
            pass.commands.push_constants(push);
            pass.commands.draw_indirect({.arguments = work_, .offset = kWorkDraw});
            pass.commands.end_rendering();
        });
}

void Reflections::finished(bool used) {
    ++number_;
    valid_ = used;
    unused_ = used ? 0 : unused_ + 1;
    if (unused_ == kKeepUnused) release();
}

}  // namespace maze::scene

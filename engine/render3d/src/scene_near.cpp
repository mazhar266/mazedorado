#include "scene_near.hpp"

#include <algorithm>
#include <vector>

#include "shaders/near_light.hpp"

namespace maze::scene {

using gpu::BindGroupEntry;
using gpu::BindingType;
using gpu::Format;
using gpu::State;

namespace {

struct Push {
    float radius = 0, contact = 0, strength = 0, exposure = 1;
    std::uint32_t directions = 0, steps = 0, moving = 0, parts = 0;
    std::uint32_t has_history = 0;
    float levels = 0;
    Float2 unused;
};
struct Textures {  // what a pass does not use is white
    gpu::Texture depth = {}, motion = {}, colors = {}, glow = {}, open = {}, last_glow = {}, last_open = {},
                 depths = {};
    gpu::Texture output = {}, second_output = {};
};
constexpr float kRadius = 4.0f;  // metres in which light goes from one surface to another
constexpr float kOpenRadius = 1.6f;  // the same when nothing comes back for what is taken away
constexpr int kLevels = 6;

}  // namespace

NearLight::~NearLight() {
    release();
    for (const gpu::Pipeline p : {depths_, last_, glow_, calm_, shade_, open_, calm_open_, shade_open_})
        if (p) device_.destroy(p);
}

std::uint64_t NearLight::memory() const {
    std::uint64_t sum = 0;
    for (const gpu::Texture t : glow_history_)
        sum += texture_bytes(device_, t);
    for (const gpu::Texture t : open_history_)
        sum += texture_bytes(device_, t);
    return sum;
}

void NearLight::release() {
    for (gpu::Texture* t : {&glow_history_[0], &glow_history_[1], &open_history_[0], &open_history_[1]}) {
        if (*t) device_.destroy(*t);
        *t = {};
    }
    width_ = height_ = 0;
    valid_ = false;
}

Result<void> NearLight::init(gpu::Sampler smooth) {
    using B = BindingType;
    smooth_ = smooth;
    gpu::BindGroupLayout group{{{.type = B::ConstantBuffer, .slot = 0},
                                {.type = B::StorageTexture, .slot = 0},
                                {.type = B::StorageTexture, .slot = 1},
                                {.type = B::Sampler, .slot = 0}}};
    for (std::uint32_t slot = 0; slot < 8; ++slot)
        group.bindings.push_back({.type = B::Texture, .slot = slot});
    Result<gpu::PipelineLayout> layout =
        device_.create_pipeline_layout({.push_constants = sizeof(Push), .groups = {group}, .name = "near light"});
    if (!layout) return Error{layout.error()};
    layout_ = layout.value();
    namespace code = shaders::near_light;
    for (const auto& [target, shader] :
         {std::pair{&depths_, &code::depthsMain}, std::pair{&last_, &code::lastMain},
          std::pair{&glow_, &code::glowMain}, std::pair{&calm_, &code::calmMain}, std::pair{&shade_, &code::shadeMain},
          std::pair{&open_, &code::openMain}, std::pair{&calm_open_, &code::calmOpenMain},
          std::pair{&shade_open_, &code::shadeOpenMain}}) {
        Result<gpu::Pipeline> made =
            device_.create_compute_pipeline({.layout = layout_, .shader = *shader, .name = shader->entry});
        if (!made) return Error{made.error()};
        *target = made.value();
    }
    return {};
}

Result<void> NearLight::resize(int width, int height, bool bounce) {
    if (width == width_ && height == height_ && bounce == bounce_) return {};
    release();
    std::vector<gpu::Texture*> wanted{&open_history_[0], &open_history_[1]};
    if (bounce) wanted.insert(wanted.end(), {&glow_history_[0], &glow_history_[1]});
    for (gpu::Texture* t : wanted) {
        Result<gpu::Texture> made =
            device_.create_texture({.format = Format::RGBA16Float,
                                    .width = width,
                                    .height = height,
                                    .usage = gpu::TextureUsage::ShaderRead | gpu::TextureUsage::ShaderWrite,
                                    .name = "calm bounced light"});
        if (!made) return Error{made.error()};
        *t = made.value();
    }
    width_ = width;
    height_ = height;
    bounce_ = bounce;
    return {};
}

NearLight::Outputs NearLight::add_passes(RenderGraph& graph, const Inputs& in) {
    const int half_width = (in.width + 1) / 2, half_height = (in.height + 1) / 2;
    const bool open = in.open && check(resize(half_width, half_height, in.bounce > 0.0f), "bounced light");
    const bool bounce = open && in.bounce > 0.0f;
    const auto picture = [&](Format format, int w, int h, int mips, const char* name) {
        return graph.create({.format = format, .width = w, .height = h, .mips = mips, .name = name});
    };
    Push base;
    base.radius = bounce ? kRadius : kOpenRadius;
    base.contact = in.contact;
    base.strength = in.bounce;
    base.exposure = in.exposure;
    base.directions = 2;
    base.steps = 6;
    base.moving = in.motion ? 1 : 0;
    const auto run = [this, in](PassContext& pass, gpu::Pipeline pipeline, const Push& push, const Textures& t, int w,
                                int h) {
        const auto sampled = [&](std::uint32_t slot, gpu::Texture texture) {
            return BindGroupEntry::sampled(slot, {.texture = texture ? texture : in.white});
        };
        const gpu::Texture second = t.second_output ? t.second_output : t.output;
        const std::array entries{BindGroupEntry::constants(0, in.frame),
                                 sampled(0, t.depth),
                                 sampled(1, t.motion),
                                 sampled(2, t.colors),
                                 sampled(3, t.glow),
                                 sampled(4, t.open),
                                 sampled(5, t.last_glow),
                                 sampled(6, t.last_open),
                                 sampled(7, t.depths),
                                 BindGroupEntry::storage(0, gpu::TextureView{.texture = t.output}),
                                 BindGroupEntry::storage(1, gpu::TextureView{.texture = second}),
                                 BindGroupEntry::sampling(0, smooth_)};
        const Result<gpu::BindGroup> group = device_.transient_bind_group(layout_, 1, entries);
        if (!check(group, "near light")) return;
        pass.commands.set_pipeline(pipeline);
        pass.commands.bind_group(1, group.value());
        pass.commands.push_constants(push);
        pass.commands.dispatch({static_cast<std::uint32_t>((w + 7) / 8), static_cast<std::uint32_t>((h + 7) / 8), 1});
    };
    const GraphTexture motion = in.motion, depth = in.depth;

    GraphTexture glow_id, open_id;
    if (open && !bounce) {
        const GraphTexture raw_id = picture(Format::RGBA16Float, half_width, half_height, 1, "open directions");
        graph.add_pass("open sky")
            .read(depth, State::ShaderReadCompute)
            .write(raw_id, State::ShaderWriteCompute)
            .run([=, this](PassContext& p) {
                run(p, open_, base, {.depth = p.texture(depth), .output = p.texture(raw_id)}, half_width, half_height);
            });
        const std::size_t now = number_ & 1;
        const bool history = valid_ && motion;
        const GraphTexture old_id = graph.import("last open directions", open_history_[1 - now], !valid_);
        open_id = graph.import("calm open directions", open_history_[now], true);
        Push push = base;
        push.has_history = history ? 1 : 0;
        auto pass = graph.add_pass("calm open sky");
        pass.read(depth, State::ShaderReadCompute)
            .read(raw_id, State::ShaderReadCompute)
            .write(open_id, State::ShaderWriteCompute);
        if (history) pass.read(motion, State::ShaderReadCompute).read(old_id, State::ShaderReadCompute);
        pass.run([=, this](PassContext& p) {
            run(p, calm_open_, push,
                {.depth = p.texture(depth),
                 .motion = history ? p.texture(motion) : gpu::Texture{},
                 .open = p.texture(raw_id),
                 .last_open = history ? p.texture(old_id) : gpu::Texture{},
                 .output = p.texture(open_id)},
                half_width, half_height);
        });
    } else if (open) {
        const int levels = std::min(kLevels, gpu::mip_count(half_width, half_height));
        GraphTexture colors_id;
        if (in.last && bounce) {
            colors_id = picture(Format::RGBA16Float, half_width, half_height, levels, "last light");
            auto pass = graph.add_pass("last light");
            pass.read(in.last, State::ShaderReadCompute).write(colors_id, State::ShaderWriteCompute);
            if (motion) pass.read(motion, State::ShaderReadCompute);
            pass.run([=, this](PassContext& p) {
                const gpu::Texture target = p.texture(colors_id);
                run(p, last_, base,
                    {.motion = motion ? p.texture(motion) : gpu::Texture{},
                     .colors = p.texture(in.last),
                     .output = target},
                    half_width, half_height);
                levels_.fill(p, {}, target, false);
            });
        }
        const GraphTexture depths_id = picture(Format::R16Float, half_width, half_height, 1, "how deep things are");
        graph.add_pass("depth of things")
            .read(depth, State::ShaderReadCompute)
            .write(depths_id, State::ShaderWriteCompute)
            .run([=, this](PassContext& p) {
                run(p, depths_, base, {.depth = p.texture(depth), .output = p.texture(depths_id)}, half_width,
                    half_height);
            });
        const GraphTexture raw_glow_id = picture(Format::RGBA16Float, half_width, half_height, 1, "bounced light");
        const GraphTexture raw_open_id = picture(Format::RGBA16Float, half_width, half_height, 1, "open directions");
        Push push = base;
        push.has_history = colors_id ? 1 : 0;
        push.levels = static_cast<float>(levels - 1);
        {
            auto pass = graph.add_pass("bounced light");
            pass.read(depth, State::ShaderReadCompute)
                .read(depths_id, State::ShaderReadCompute)
                .write(raw_glow_id, State::ShaderWriteCompute)
                .write(raw_open_id, State::ShaderWriteCompute);
            if (colors_id) pass.read(colors_id, State::ShaderReadCompute);
            pass.run([=, this](PassContext& p) {
                run(p, glow_, push,
                    {.depth = p.texture(depth),
                     .colors = colors_id ? p.texture(colors_id) : gpu::Texture{},
                     .depths = p.texture(depths_id),
                     .output = p.texture(raw_glow_id),
                     .second_output = p.texture(raw_open_id)},
                    half_width, half_height);
            });
        }
        const std::size_t now = number_ & 1;
        const bool history = valid_ && motion;
        const GraphTexture old_glow_id = graph.import("last bounced light", glow_history_[1 - now], !valid_);
        const GraphTexture old_open_id = graph.import("last open directions", open_history_[1 - now], !valid_);
        glow_id = graph.import("calm bounced light", glow_history_[now], true);
        open_id = graph.import("calm open directions", open_history_[now], true);
        push.has_history = history ? 1 : 0;
        {
            auto pass = graph.add_pass("calm bounced light");
            pass.read(depth, State::ShaderReadCompute)
                .read(raw_glow_id, State::ShaderReadCompute)
                .read(raw_open_id, State::ShaderReadCompute)
                .write(glow_id, State::ShaderWriteCompute)
                .write(open_id, State::ShaderWriteCompute);
            if (history) {
                pass.read(motion, State::ShaderReadCompute)
                    .read(old_glow_id, State::ShaderReadCompute)
                    .read(old_open_id, State::ShaderReadCompute);
            }
            pass.run([=, this](PassContext& p) {
                Textures t{.depth = p.texture(depth),
                           .glow = p.texture(raw_glow_id),
                           .open = p.texture(raw_open_id),
                           .output = p.texture(glow_id),
                           .second_output = p.texture(open_id)};
                if (history) {
                    t.motion = p.texture(motion);
                    t.last_glow = p.texture(old_glow_id);
                    t.last_open = p.texture(old_open_id);
                }
                run(p, calm_, push, t, half_width, half_height);
            });
        }
    }

    Outputs out;
    const GraphTexture shade_id = picture(Format::RGBA8Unorm, in.width, in.height, 1, "near shade");
    out.shade = shade_id;
    if (bounce) out.glow = picture(Format::RGBA16Float, in.width, in.height, 1, "near glow");
    const GraphTexture light_id = out.glow, half_id = open ? glow_id : in.occlusion;
    Push push = base;
    push.parts = open           ? kNearOcclusion | kNearOpen | (bounce ? kNearGlow : 0u)
                 : in.occlusion ? static_cast<std::uint32_t>(kNearOcclusion)
                                : 0u;
    auto pass = graph.add_pass("near shade");
    pass.read(depth, State::ShaderReadCompute).write(shade_id, State::ShaderWriteCompute);
    if (half_id) pass.read(half_id, State::ShaderReadCompute);
    if (open_id) pass.read(open_id, State::ShaderReadCompute);
    if (light_id) pass.write(light_id, State::ShaderWriteCompute);
    pass.run([=, this](PassContext& p) {
        run(p, open && !bounce ? shade_open_ : shade_, push,
            {.depth = p.texture(depth),
             .glow = half_id ? p.texture(half_id) : gpu::Texture{},
             .open = open_id ? p.texture(open_id) : gpu::Texture{},
             .output = p.texture(shade_id),
             .second_output = light_id ? p.texture(light_id) : gpu::Texture{}},
            in.width, in.height);
    });
    return out;
}

void NearLight::finished(bool used) {
    ++number_;
    valid_ = used && open_history_[0];
    unused_ = used ? 0 : unused_ + 1;
    if (unused_ == kKeepUnused) release();
}

}  // namespace maze::scene

#include "scene_levels.hpp"

#include <algorithm>
#include <array>

#include "shaders/levels.hpp"

namespace maze::scene {

using gpu::BindGroupEntry;
using gpu::BindingType;
using gpu::State;

PictureLevels::~PictureLevels() {
    if (pipeline_) device_.destroy(pipeline_);
}

Result<void> PictureLevels::init(gpu::Sampler smooth) {
    using B = BindingType;
    smooth_ = smooth;
    Result<gpu::PipelineLayout> layout = device_.create_pipeline_layout(
        {.groups = {{{{.type = B::Texture, .slot = 0}, {.type = B::StorageTexture, .slot = 0}, {.type = B::Sampler}}}},
         .name = "levels"});
    if (!layout) return Error{layout.error()};
    layout_ = layout.value();
    const gpu::ShaderCode& code = shaders::levels::levelMain;
    Result<gpu::Pipeline> made =
        device_.create_compute_pipeline({.layout = layout_, .shader = code, .name = code.entry});
    if (!made) return Error{made.error()};
    pipeline_ = made.value();
    return {};
}

void PictureLevels::fill(PassContext& pass, gpu::Texture from, gpu::Texture target, bool first, gpu::Buffer work,
                         std::uint64_t offset) {
    const gpu::TextureDesc* desc = device_.describe(target);
    if (!desc) return;
    const int mips = desc->mips, width = desc->width, height = desc->height;
    const auto one = [&](gpu::TextureView source, int mip) {
        const std::array entries{BindGroupEntry::sampled(0, source),
                                 BindGroupEntry::storage(0, gpu::TextureView{.texture = target, .mip = mip}),
                                 BindGroupEntry::sampling(0, smooth_)};
        const Result<gpu::BindGroup> group = device_.transient_bind_group(layout_, 1, entries);
        if (!check(group, "levels")) return;
        const auto groups = [mip](int size) { return static_cast<std::uint32_t>((std::max(size >> mip, 1) + 7) / 8); };
        pass.commands.set_pipeline(pipeline_);
        pass.commands.bind_group(1, group.value());
        if (work)
            pass.commands.dispatch_indirect(work,
                                            offset + static_cast<std::uint64_t>(mip) * sizeof(gpu::DispatchArguments));
        else
            pass.commands.dispatch({groups(width), groups(height), 1});
    };
    const auto change = [&](int mip, State before, State after) {
        const std::array barrier{
            gpu::TextureBarrier{.texture = target, .before = before, .after = after, .mip = mip, .mips = 1}};
        pass.commands.barrier(barrier);
    };
    if (first) one({.texture = from}, 0);
    for (int mip = 1; mip < mips; ++mip) {
        change(mip - 1, State::ShaderWriteCompute, State::ShaderReadCompute);
        one({.texture = target, .mip = mip - 1, .mips = 1}, mip);
        change(mip - 1, State::ShaderReadCompute, State::ShaderWriteCompute);
    }
}

}  // namespace maze::scene

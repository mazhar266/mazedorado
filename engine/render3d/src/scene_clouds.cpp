#include "scene_clouds.hpp"

#include <array>

#include "scene_shared.hpp"
#include "shaders/cloud_shapes.hpp"

namespace maze::scene {

using gpu::BindGroupEntry;
using gpu::State;

namespace {
constexpr int kSize = 512;  // as in clouds.slang
}

CloudShapes::~CloudShapes() {
    if (pipeline_) device_.destroy(pipeline_);
    if (texture_) device_.destroy(texture_);
}

Result<void> CloudShapes::make() {
    if (texture_) return {};
    Result<gpu::PipelineLayout> layout = device_.create_pipeline_layout(
        {.groups = {{{{.type = gpu::BindingType::StorageTexture, .slot = 0}}}}, .name = "cloud shapes"});
    if (!layout) return Error{layout.error()};
    layout_ = layout.value();
    const gpu::ShaderCode& code = shaders::cloud_shapes::shapesMain;
    if (!pipeline_) {
        Result<gpu::Pipeline> made =
            device_.create_compute_pipeline({.layout = layout_, .shader = code, .name = code.entry});
        if (!made) return Error{made.error()};
        pipeline_ = made.value();
    }
    Result<gpu::Texture> texture =
        device_.create_texture({.format = gpu::Format::RGBA8Unorm,
                                .width = kSize,
                                .height = kSize,
                                .mips = 0,
                                .usage = gpu::TextureUsage::ShaderRead | gpu::TextureUsage::ShaderWrite,
                                .name = "cloud shapes"});
    if (!texture) return Error{texture.error()};
    texture_ = texture.value();
    return {};
}

GraphTexture CloudShapes::add_pass(RenderGraph& graph) {
    if (!check(make(), "clouds")) return {};
    const GraphTexture id = graph.import("cloud shapes", texture_, !drawn_);
    if (drawn_) return id;
    drawn_ = true;
    graph.add_pass("cloud shapes").write(id, State::ShaderWriteCompute).run([this](PassContext& pass) {
        const std::array entries{BindGroupEntry::storage(0, gpu::TextureView{.texture = texture_})};
        const Result<gpu::BindGroup> group = device_.transient_bind_group(layout_, 1, entries);
        if (!check(group, "clouds")) return;
        pass.commands.set_pipeline(pipeline_);
        pass.commands.bind_group(1, group.value());
        pass.commands.dispatch({kSize / 8, kSize / 8, 1});
        levels_.fill(pass, {}, texture_, false);
    });
    return id;
}

}  // namespace maze::scene

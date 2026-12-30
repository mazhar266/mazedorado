#pragma once
// The picture that the clouds are made of, see shaders/scene/cloud_shapes.slang. Made once, in the first picture that has
// clouds.
#include "maze/gpu/device.hpp"
#include "render_graph.hpp"
#include "scene_levels.hpp"

namespace maze::scene {

class CloudShapes {
public:
    CloudShapes(gpu::Device& device, PictureLevels& levels) : device_(device), levels_(levels) {}
    ~CloudShapes();
    CloudShapes(const CloudShapes&) = delete;
    CloudShapes& operator=(const CloudShapes&) = delete;

    // Empty if it cannot be made; the log then has the reason.
    GraphTexture add_pass(RenderGraph& graph);
    gpu::Texture texture() const { return texture_; }

private:
    Result<void> make();

    gpu::Device& device_;
    PictureLevels& levels_;
    gpu::PipelineLayout layout_;
    gpu::Pipeline pipeline_;
    gpu::Texture texture_;
    bool drawn_ = false;
};

}  // namespace maze::scene

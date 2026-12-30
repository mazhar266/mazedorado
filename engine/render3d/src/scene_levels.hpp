#pragma once
// Makes the smaller levels of a picture, each blurred and half as large as the one before.
#include "maze/gpu/device.hpp"
#include "render_graph.hpp"
#include "scene_shared.hpp"

namespace maze::scene {

class PictureLevels {
public:
    explicit PictureLevels(gpu::Device& device) : device_(device) {}
    ~PictureLevels();
    PictureLevels(const PictureLevels&) = delete;
    PictureLevels& operator=(const PictureLevels&) = delete;
    Result<void> init(gpu::Sampler smooth);

    // Inside of a pass that writes `target` as ShaderWriteCompute. `from` fills the largest level, if `first` is set;
    // otherwise the largest level is there already. `work`: a buffer with the DispatchArguments of each level.
    void fill(PassContext& pass, gpu::Texture from, gpu::Texture target, bool first, gpu::Buffer work = {},
              std::uint64_t offset = 0);

private:
    gpu::Device& device_;
    gpu::Sampler smooth_;
    gpu::PipelineLayout layout_;
    gpu::Pipeline pipeline_;
};

}  // namespace maze::scene

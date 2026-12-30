#pragma once
// Effects of the camera on the finished light: blur by distance, blur by motion, automatic exposure. See
// shaders/scene/camera.slang.
#include "maze/gpu/device.hpp"
#include "render_graph.hpp"
#include "scene_shared.hpp"

namespace maze::scene {

class CameraEffects {
public:
    explicit CameraEffects(gpu::Device& device) : device_(device) {}
    ~CameraEffects();
    CameraEffects(const CameraEffects&) = delete;
    CameraEffects& operator=(const CameraEffects&) = delete;
    Result<void> init(gpu::Sampler smooth);

    struct Inputs {
        gpu::BufferBinding frame = {};
        GraphTexture picture = {};
        GraphTexture depth = {}, motion = {};
        gpu::Texture white = {};
        int width = 0, height = 0;  // of `picture`
    };
    // Radius of the disc that a point very far away becomes, as a part of the height of the picture.
    static float lens_radius(float focus, float f_stop, float projection_y);
    GraphTexture add_focus(RenderGraph& graph, const Inputs& inputs, float focus, float lens, int quality);
    GraphTexture add_motion_blur(RenderGraph& graph, const Inputs& inputs, float shutter, bool sky_moves);

    struct Exposure {
        float low = 0, high = 0;  // stops
        float speed = 1;
        float seconds = 0;  // since the last picture
    };
    // The result is a buffer; the picture must be multiplied with the float at kExposureFactor.
    GraphBuffer add_exposure(RenderGraph& graph, const Inputs& inputs, const Exposure& exposure);
    gpu::Buffer exposure_buffer() const { return counts_; }
    void forget() { exposed_ = false; }

private:
    struct Push;
    void run(PassContext& pass, gpu::Pipeline pipeline, const Push& push, const Inputs& in, gpu::Texture colors,
             gpu::Texture depth, gpu::Texture motion, gpu::Texture tiles, gpu::Texture blurred, gpu::Texture output,
             int width, int height);

    gpu::Device& device_;
    gpu::Sampler smooth_;
    gpu::PipelineLayout layout_;
    gpu::Pipeline prepare_, lens_tiles_, blur_, fill_, apply_, motion_tiles_, motion_blur_, count_, expose_;
    gpu::Buffer counts_;
    gpu::Texture nothing_;  // for passes that write only `counts`
    bool exposed_ = false;  // the buffer has the exposure of the last picture
};
inline constexpr std::uint32_t kExposureBins = 128;
inline constexpr std::uint32_t kExposureFactor = kExposureBins + 3;  // index of a float in the buffer

}  // namespace maze::scene

#pragma once
// What surfaces close to each other do: light that goes from one to the other ("bounce_light"), and fine shadows of the
// sun ("contact_shadows"). See shaders/scene/near_light.slang.
#include <array>

#include "maze/gpu/device.hpp"
#include "render_graph.hpp"
#include "scene_levels.hpp"
#include "scene_shared.hpp"

namespace maze::scene {

class NearLight {
public:
    NearLight(gpu::Device& device, PictureLevels& levels) : device_(device), levels_(levels) {}
    ~NearLight();
    NearLight(const NearLight&) = delete;
    NearLight& operator=(const NearLight&) = delete;
    Result<void> init(gpu::Sampler smooth);

    struct Inputs {
        gpu::BufferBinding frame = {};
        GraphTexture depth = {};
        GraphTexture motion = {};  // empty without temporal anti-aliasing
        GraphTexture occlusion = {};  // of occlusion.slang, half size; empty: none. Not used with `open`
        GraphTexture last = {};  // the last lit picture; empty: there is none
        gpu::Texture white = {};
        int width = 0, height = 0;
        bool open = false;  // how open each place is, from which side; replaces `occlusion`
        float bounce = 0;  // also how much light comes from what is near: strength. Needs `open`
        float contact = 0;  // metres
        float exposure = 1;  // now / then
    };
    struct Outputs {
        GraphTexture shade, glow;  // `near_shade` and `near_glow` of light.slang; the second only with `bounce`
    };
    Outputs add_passes(RenderGraph& graph, const Inputs& inputs);
    void finished(bool used);
    void forget() { valid_ = false; }  // the camera is somewhere else now
    std::uint64_t memory() const;  // bytes that are kept from picture to picture
    void release();

private:
    Result<void> resize(int width, int height, bool bounce);

    gpu::Device& device_;
    PictureLevels& levels_;
    gpu::Sampler smooth_;
    gpu::PipelineLayout layout_;
    gpu::Pipeline depths_, last_, glow_, calm_, shade_;
    gpu::Pipeline open_, calm_open_, shade_open_;  // the same for less, without light that comes back
    std::array<gpu::Texture, 2> glow_history_, open_history_;  // the first two only with that light
    int width_ = 0, height_ = 0;
    bool bounce_ = false;
    std::uint32_t number_ = 0;
    int unused_ = 0;  // pictures in a row
    bool valid_ = false;
};

}  // namespace maze::scene

#pragma once
// Reflections of what is in the picture ("reflections"), see shaders/scene/reflections.slang. The graphics card looks first
// whether something in the picture reflects at all. If not, the other passes have nothing to do.
#include <array>

#include "maze/gpu/device.hpp"
#include "render_graph.hpp"
#include "scene_levels.hpp"
#include "scene_shared.hpp"

namespace maze::scene {

class Reflections {
public:
    Reflections(gpu::Device& device, PictureLevels& levels) : device_(device), levels_(levels) {}
    ~Reflections();
    Reflections(const Reflections&) = delete;
    Reflections& operator=(const Reflections&) = delete;
    Result<void> init(gpu::Sampler smooth, gpu::Format picture);

    struct Inputs {
        gpu::BufferBinding frame = {};
        GraphTexture depth = {}, surface = {};
        GraphTexture lit = {};  // the solid picture, to which the reflections are added
        GraphTexture motion = {};  // empty without temporal anti-aliasing: then nothing of the last pictures is used
        GraphTexture specular = {};  // the reflected sky, which is `cube`
        gpu::Texture cube = {};
        gpu::Texture white = {};
        int width = 0, height = 0;
        int quality = 1;  // 1 to 3
        float strength = 1;
        bool history = false;  // the last picture fits to this one
    };
    void add_passes(RenderGraph& graph, const Inputs& inputs);
    void finished(bool used);
    void forget() { valid_ = false; }  // the camera is somewhere else now
    std::uint64_t memory() const;  // bytes that are kept from picture to picture
    void release();

private:
    Result<void> resize(int width, int height);

    gpu::Device& device_;
    PictureLevels& levels_;
    gpu::Sampler smooth_;
    gpu::PipelineLayout layout_, search_layout_, draw_layout_;
    gpu::Pipeline search_, decide_, trace_, calm_, apply_;
    gpu::Buffer work_;  // what the passes have to do, see reflections.slang
    std::array<gpu::Texture, 2> history_;
    int width_ = 0, height_ = 0;
    std::uint32_t number_ = 0;
    int unused_ = 0;  // pictures in a row
    bool valid_ = false;
};

}  // namespace maze::scene

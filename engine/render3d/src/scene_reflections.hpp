#pragma once
// Reflections of what is in the picture ("reflections"), see shaders/scene/reflections.slang.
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
    Result<void> init(gpu::Sampler smooth);

    struct Inputs {
        gpu::BufferBinding frame = {};
        GraphTexture depth = {}, surface = {}, solid = {};  // solid: the lit picture so far
        GraphTexture motion = {};  // empty without temporal anti-aliasing: then nothing of the last pictures is used
        GraphTexture specular = {};  // the reflected sky, which is `cube`
        gpu::Texture cube = {};
        GraphTexture output = {};  // the same picture with reflections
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
    gpu::PipelineLayout layout_;
    gpu::Pipeline trace_, calm_, apply_;
    std::array<gpu::Texture, 2> history_;
    int width_ = 0, height_ = 0;
    std::uint32_t number_ = 0;
    int unused_ = 0;  // pictures in a row
    bool valid_ = false;
};

}  // namespace maze::scene

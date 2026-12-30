#pragma once
// Fog with light in it ("volumetric_fog"): shafts of the sun between leaves, the glow around lamps, banks of fog that
// move with the wind. The view is cut into cells, see shaders/scene/volume.slang. Costs as much as the number of cells,
// whatever the size of the picture is.
#include <array>
#include <functional>
#include <vector>

#include "maze/ecs/registry.hpp"
#include "maze/gpu/device.hpp"
#include "maze/render3d/components.hpp"
#include "maze/render3d/scene_renderer.hpp"
#include "render_graph.hpp"
#include "scene_extract.hpp"
#include "scene_shared.hpp"

namespace maze::scene {

class VolumetricFog {
public:
    explicit VolumetricFog(gpu::Device& device) : device_(device) {}
    ~VolumetricFog();
    VolumetricFog(const VolumetricFog&) = delete;
    VolumetricFog& operator=(const VolumetricFog&) = delete;
    // `light`: the layout of space3 in light.slang.
    Result<void> init(const gpu::BindGroupLayout& light);

    // Clouds in the fog move with the wind, in steps of the game.
    void step(Vec3 wind, float dt) { drift_ = drift_ + wind * dt; }

    // Before the constants of the frame are written: decides whether there is a volume in this picture, and completes
    // their fog part.
    Result<void> prepare(const Registry& registry, const ExtractView& view, float alpha, const Environment& environment,
                         const RenderSettings3D& settings, FrameConstants& frame);
    bool active() const { return active_; }

    struct Inputs {
        gpu::BufferBinding frame = {};
        std::vector<GraphTexture> textures = {};  // that the light group needs
        std::vector<GraphBuffer> buffers = {};
        gpu::Texture nothing = {};  // a volume without fog
        std::function<Result<gpu::BindGroup>(PassContext&, gpu::PipelineLayout)> light_group = {};
    };
    // The result is `fog_volume` of light.slang.
    GraphTexture add_passes(RenderGraph& graph, const Inputs& inputs);
    void finished(const ExtractView& view);  // after the picture: the next one may use it
    void forget() { valid_ = false; }
    std::uint64_t memory() const;  // bytes that are kept from picture to picture
    void release();

private:
    struct Constants {
        Mat4 previous_view_projection;
        Vec4 previous_camera, previous_forward;
        std::uint32_t cells[4] = {};
        Vec4 shift, drift;
        float begin = 0.3f, range = 1, light = 0, noise = 0;
    };
    struct Box {
        Vec4 rows[3];
        Vec3 half_size;
        float edge = 0;
        Vec3 color;
        float density = 0;
    };
    static_assert(sizeof(Box) == 80);
    Result<void> resize(int x, int y, int z);

    gpu::Device& device_;
    gpu::PipelineLayout layout_;
    gpu::Pipeline light_pipeline_, sum_pipeline_;
    std::array<gpu::Texture, 2> cells_;
    int x_ = 0, y_ = 0, z_ = 0;
    bool active_ = false, valid_ = false;
    std::uint32_t number_ = 0;
    int unused_ = 0;  // pictures in a row
    Vec3 drift_;
    std::vector<Box> boxes_;
    Constants constants_;
    gpu::BufferBinding constants_binding_, boxes_binding_;
    // Of the last picture
    Mat4 last_view_projection_;
    Vec4 last_camera_, last_forward_;
    float last_exposure_ = 1;
    Vec3 last_sun_;
};

}  // namespace maze::scene

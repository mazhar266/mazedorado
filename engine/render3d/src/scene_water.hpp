#pragma once
// Draws the component Water: after the solid picture, before what is transparent. Two passes, only when some water is in
// the picture: "below the water" copies the picture and its depth, "water" draws all surfaces. A pixel of water costs
// about as much as two of a usual material, and a ray through the picture for its reflection.
#include <functional>
#include <vector>

#include "maze/ecs/registry.hpp"
#include "maze/gpu/device.hpp"
#include "maze/render3d/components.hpp"
#include "maze/render3d/water.hpp"
#include "render_graph.hpp"
#include "scene_extract.hpp"
#include "scene_shared.hpp"

namespace maze::scene {

class WaterDrawing {
public:
    explicit WaterDrawing(gpu::Device& device) : device_(device) {}
    ~WaterDrawing();
    WaterDrawing(const WaterDrawing&) = delete;
    WaterDrawing& operator=(const WaterDrawing&) = delete;
    // `light`: the layout of space3 in light.slang.
    Result<void> init(const gpu::BindGroupLayout& light);

    void step(const Registry& registry, double seconds);  // things that move in the water leave rings
    void clear() { rings_.clear(), movers_.clear(); }

    // What of it is in the picture. `seconds`: of this picture. `reflections`: the setting; how many steps a ray through
    // the picture makes.
    void collect(const Registry& registry, const ExtractView& view, float alpha, double seconds, int reflections);
    bool visible() const { return !surfaces_.empty(); }
    int draw_calls() const { return static_cast<int>(surfaces_.size()); }
    std::uint64_t triangles() const;

    struct Inputs {
        gpu::BufferBinding frame, weather;
        GraphTexture lit, depth;
        GraphTexture motion;  // none: nobody needs it
        std::vector<GraphTexture> textures;  // that the light group needs
        std::vector<GraphBuffer> buffers;
        std::function<Result<gpu::BindGroup>(PassContext&, gpu::PipelineLayout)> light_group;
        int width = 0, height = 0;
    };
    // Draws into lit, depth and motion.
    void add_passes(RenderGraph& graph, const Inputs& inputs);

private:
    static constexpr std::size_t kRings = 24;
    struct Constants {  // as in water.slang
        Vec4 place, axis, color;
        Vec4 waves[WaterWaves::kCount], waves_before[WaterWaves::kCount];
        Vec4 drift[2];
        Vec4 grid;
        float ripples = 0, foam = 0, shore = 0, refraction = 0;
        float roughness = 0, wave_height = 0, longest = 0;
        std::uint32_t ring_count = 0;
        std::uint32_t trace_steps = 0;
        float unused[3] = {};
        Vec4 rings[kRings];
    };
    struct Ring {
        float x, z;
        double born;
        float strength;
    };
    struct Mover {
        Entity entity;
        Vec3 last;  // where it left its last ring
        double time = 0;
        std::uint64_t seen = 0;
    };
    Result<gpu::Pipeline> pipeline(bool motion);
    Result<void> make_ripples();

    gpu::Device& device_;
    gpu::PipelineLayout layout_, copy_layout_;
    gpu::Pipeline copy_pipeline_;
    gpu::Pipeline pipelines_[2];
    gpu::Texture ripples_;
    gpu::Sampler sampler_;
    std::vector<Constants> surfaces_;
    std::vector<Ring> rings_;
    std::vector<Mover> movers_;
    std::uint64_t steps_ = 0;
    double last_seconds_ = -1;
};

}  // namespace maze::scene

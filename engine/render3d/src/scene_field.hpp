#pragma once
// Objects that stand still, kept on the graphics card. A compute shader decides which of them are seen, and writes the
// draw calls, so 100,000 of them cost the processor little. Whatever moves, is transparent, has a skeleton or is one of
// a kind goes the other way, through Extractor. An object changes from one to the other by itself.
#include <memory>
#include <span>
#include <vector>

#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/gpu/device.hpp"
#include "maze/render3d/components.hpp"
#include "scene_resources.hpp"
#include "scene_shared.hpp"

namespace maze::scene {

struct Item;

// As in cull.slang.
struct CullView {
    Vec4 planes[6];
    Vec3 camera;
    float pixels = 1;
    float lod_pixels = 1, min_pixels = 0, near_plane = 0.1f;
    std::uint32_t flags = 0;
    Vec3 light;
    float range = 0;
    std::uint32_t count = 0;
    float shadow_texel = 0;
    std::uint32_t unused[2] = {};
    void set_planes(const Frustum& frustum);
};
inline constexpr std::uint32_t kCullOrthographic = 1, kCullShadow = 2;

class Field {
public:
    Field(gpu::Device& device, Resources& resources) : device_(device), resources_(resources) {}
    ~Field();
    Field(const Field&) = delete;
    Field& operator=(const Field&) = delete;
    Result<void> init();

    // --- once per picture, in this order

    void begin(bool on);  // off: it stays empty
    // Is it still here, unchanged? Any thread, for different entities.
    bool keeps(const Registry& registry, float alpha, Entity e, const MeshRenderer& mesh);
    void end();  // whatever was not asked for, or has changed, leaves
    // ... draw ...
    struct Candidate {
        Entity entity;
        const MeshRenderer* mesh = nullptr;
        Pose pose = {};
        std::span<const Item> items;
        float reach = 1;  // of its draw_distance
    };
    // After drawing: these have stood still for a while. They are here from the next picture on. `now`: do not wait
    // until it is worth the effort.
    void offer(const Registry& registry, std::span<const Candidate> candidates, bool now);
    void clear();

    // --- drawing

    std::uint32_t size() const { return count_; }  // objects, also those that left
    std::uint64_t version() const { return version_; }  // changes with everything that a shadow map would show
    bool depends_on_camera() const { return distances_; }  // the shadows: some objects have a draw_distance
    bool windy() const { return windy_; }  // something that casts a shadow moves in the wind
    gpu::BufferBinding objects() const { return {.buffer = objects_, .stride = sizeof(ObjectData)}; }
    struct Draw {  // for one group of equal objects
        const GpuModel* model = nullptr;
        const GpuPart* part = nullptr;
        const GpuMaterial* material = nullptr;
        bool mirrored = false;
        bool partly = false;  // dissolves before its draw_distance
        bool wet = false;  // whatever the weather
        std::uint32_t first_command = 0, first_place = 0, room = 0, lods = 0;
    };
    std::span<const Draw> draws() const { return draws_; }
    // Results of culling: one for the picture, and one that every shadow map uses in turn.
    enum Target { kPicture, kShadow };
    struct Culled {
        gpu::Buffer commands, visible;
    };
    // Outside of a render pass. Afterwards both buffers are ready for drawing.
    Result<void> cull(gpu::CommandList& commands, CullView view, Target target);
    const Culled& result(Target target) const { return results_[target]; }

private:
    struct CullObject {
        Vec3 center;
        std::uint32_t group = 0;
        Vec3 half_size;
        float scale = 1;
        float draw_distance = 0;
        std::uint32_t flags = 0;
        float level_start = 0, level_end = 0;
    };
    static_assert(sizeof(CullObject) == 48);
    struct CullGroup {
        std::uint32_t first_command = 0, lods = 0, first_place = 0, room = 0;
        float error[kMaxLods] = {};
    };
    static_assert(sizeof(CullGroup) == 48);

    struct Member {
        Entity entity;  // null: none
        MeshRenderer mesh;
        Transform transform;
        Pose pose;  // used if it has a parent
        bool parented = false;
        bool seen = false;
        std::uint32_t first = 0, count = 0;  // in stored_
    };
    struct Stored {  // what is needed to build the buffers again
        ObjectData object;
        CullObject cull;
        const GpuModel* model = nullptr;
        const GpuPart* part = nullptr;
        const GpuMaterial* material = nullptr;
        std::uint64_t key = 0;
        std::uint32_t entity = 0;
        std::uint32_t slot = 0;  // in the buffers
    };
    Result<void> build();
    void free_buffers();

    gpu::Device& device_;
    Resources& resources_;
    gpu::PipelineLayout layout_;
    gpu::Pipeline pipeline_;

    std::vector<Member> members_;  // by entity index
    std::vector<std::uint32_t> inside_;  // entity indices
    std::vector<Stored> stored_;
    std::vector<Draw> draws_;
    std::uint32_t count_ = 0;
    bool distances_ = false, windy_ = false;
    std::uint64_t version_ = 1;
    std::uint64_t epoch_ = 0;  // of the resources
    std::uint32_t groups_ = 0, commands_ = 0;
    int waited_ = 0;  // pictures since the last build
    std::size_t left_ = 0;  // objects that left since then
    gpu::Buffer objects_, cull_objects_, cull_groups_, template_, levels_;
    Culled results_[2];
};

}  // namespace maze::scene

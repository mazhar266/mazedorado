#pragma once
// What the renderer needs to know from the registry for one picture: things to draw, lights, and the views that they are
// drawn for. No graphics card is used here, except that new models and materials are uploaded.
#include <array>
#include <span>
#include <vector>

#include "maze/core/jobs.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/render3d/components.hpp"
#include "maze/render3d/scene_renderer.hpp"
#include "scene_field.hpp"
#include "scene_particles.hpp"
#include "scene_resources.hpp"
#include "scene_weather.hpp"

namespace maze::scene {

// One part of a mesh at one place.
struct Item {
    const GpuModel* model = nullptr;
    const GpuPart* part = nullptr;
    const GpuMaterial* material = nullptr;
    Mat4 world, previous;
    Aabb bounds;  // in the world
    Vec4 color;
    std::uint32_t flags = 0;
    std::uint32_t skin = kNoSkin, previous_skin = kNoSkin;  // rows
    std::uint32_t skin_rows = 0;
    std::uint32_t slot = 0;  // in the buffer of objects, for items that are drawn
    std::uint8_t lod = 0;
    bool casts = false;
    bool in_picture = false;
    bool cover_only = false;  // seen by nobody but the map from above
    bool decal = false;  // `previous` is the inverse of `world`
    bool moves = false;  // or has moved a moment ago, or has a skeleton
    int order = 0;
    float distance = 0;  // along the view
    float scale = 1;  // largest
    float fade_end = 0, fade_scale = 0;  // of ObjectData; kPartly is only set while it matters
    float wetness = 0;
    float level_start = 0, level_end = 0;  // of ObjectData; the same
};

struct Batch {  // items that differ only in their object data: one draw call
    const Item* first = nullptr;
    std::uint32_t begin = 0;  // in the list of instances
    std::uint32_t count = 0;
    float distance = 0;  // along the view, of the first one
};
struct DrawList {
    std::vector<Batch> batches;
    std::size_t solid = 0;  // lists that only write depth: so many come first that have no holes
};

struct ShadowMap {  // one tile or one cascade
    Mat4 view_projection;
    Frustum frustum;
    Vec3 center;  // of a point or spot light; nothing further than `range` counts
    float range = 0;  // 0: sun
    int x = 0, y = 0, size = 0;  // pixels
    std::uint64_t contents = 0;  // of everything that decides how the map looks
    bool unchanged = false;  // the texture still has it from the last picture; the lists are empty
    DrawList list;
    // A map of the sun with the setting still_shadows: `list` has only what stands still, and a second texture keeps it.
    enum class Still { Off, Draw, Keep } still = Still::Off;  // of the second texture; Keep: `list` is empty
    std::uint64_t still_contents = 0;  // 0: not possible for this map
    DrawList moving;
};

struct Scene {
    std::vector<Item> items;
    std::vector<Vec4> skin_rows;  // of this picture, then of the last one
    Environment environment;
    DirectionalConstants directional[kMaxDirectional];
    std::uint32_t directional_count = 0;
    std::vector<LightData> lights;  // the most important ones first
    float light_far = 0;  // distance along the view that no light reaches beyond
    std::vector<ShadowMap> cascades;
    std::array<float, kMaxCascades> cascade_texel{};
    std::vector<ShadowMap> local_shadows;
    std::vector<ShadowViewData> shadow_views;
    std::vector<ShadowMap> cover;  // one map from above if it rains or is wet; what lies below something stays dry
    WeatherConstants weather;
    bool wet = false;  // every material needs to know about it

    DrawList solid;  // colour matters: lit pass
    DrawList solid_depth;  // only depth matters: merged further
    DrawList decals;  // from the lowest to the highest
    DrawList transparent;  // from back to front
    std::vector<std::uint32_t> instances;  // slots of items; the batches point here
    std::vector<ObjectData> objects;
    RenderStats3D stats;
    int lights_without_shadow = 0;  // there was no room
    int lights_left_out = 0;
};

struct ExtractView {
    View3D view;
    bool orthographic = false;
    Vec3 forward;
    float near_plane = 0.1f;
    int width = 0, height = 0;  // pixels
    float exposure = 1;  // factor
};
ExtractView make_view(const View3D& view, int width, int height);

// The shadow maps of the sun, the closest part of the view first. `texels`: metres per pixel of each one.
std::vector<ShadowMap> make_cascades(const ExtractView& view, Vec3 to_light, const RenderSettings3D& settings,
                                     std::array<float, kMaxCascades>& texels);

class Extractor {
public:
    Extractor(gpu::Device& device, Resources& resources, AssetManager& assets, JobSystem& jobs,
              SceneRenderer3D::NodeMatrices node_matrices)
        : field_(device, resources), resources_(resources), assets_(assets), jobs_(jobs),
          node_matrices_(std::move(node_matrices)) {}

    // The result is valid until the next call.
    Scene& extract(const Registry& registry, ExtractView& view, float alpha, const RenderSettings3D& settings);
    void forget();  // the places of the last picture
    void step(const Registry& registry, float dt) { weather_.step(registry, dt); }
    void clear() {  // for a new scene
        forget();
        weather_.clear();
    }
    const WindField& wind() const { return weather_.wind(); }
    double seconds(float alpha) const { return weather_.seconds(alpha); }
    Field& field() { return field_; }
    void feed_field(const Registry& registry);  // after drawing: gives it what stands still
    void forget_shadows() {  // their textures are new
        drawn_maps_.clear();
        still_maps_ = {};
    }

private:
    Field field_;
    bool first_picture_ = true;
    bool use_field_ = false;
    bool wind_shadows_ = true;
    float still_shadows_ = 0;
    Vec3 still_camera_;  // where it was when the shadows of still things were decided
    float reach_ = 1;  // the setting detail_distance
    std::vector<std::pair<Entity, const MeshRenderer*>> asked_;
    std::vector<Field::Candidate> candidates_;

    struct Record {  // one entity
        Entity entity;
        const MeshRenderer* mesh = nullptr;
        const AssetId* model_id = nullptr;  // null: mesh->model
        Pose pose = {};
        const GpuModel* model = nullptr;
        const ModelData* data = nullptr;
        std::span<const Mat4> nodes = {};
        int top_node = -1;  // only what is below; -1: all
        std::uint32_t first_item = 0, items = 0;
        std::uint32_t first_material = 0;
        std::uint32_t first_joint = kNoSkin;
        bool complete = true;  // everything of it is loaded
        int still = 0;
        // One of several models of the entity: metres from the camera where it is drawn. 0: no limit.
        float level_start = 0, level_end = 0;
        std::uint32_t first_of_entity = 0;  // record; those of an entity follow each other
        // Between place_records and place_items:
        bool known = false;
        std::uint32_t past_item = 0;
        Mat4 world = {};
        Vec3 tint = {};
        std::uint32_t joint_matrices = 0;  // first, in joint_matrices_
    };
    struct Past {
        std::uint32_t generation = 0;
        std::uint64_t frame = 0;
        const GpuModel* model = nullptr;
        std::uint32_t first_item = 0, items = 0;
        std::uint32_t first_joint = kNoSkin;
        int still = 0;  // pictures without moving
    };
    void collect(const Registry& registry, float alpha, Vec3 camera);
    void choose_models(const Registry& registry, float alpha, Vec3 camera);
    void place_items(const ExtractView& view, const Frustum& frustum, const RenderSettings3D& settings,
                     std::size_t begin, std::size_t end);
    void make_cover(const Registry& registry, const ExtractView& view);
    void add_decals(const Registry& registry, const ExtractView& view);
    bool has_all_models(std::size_t first_record) const;
    void place(const Registry& registry, const ExtractView& view, const RenderSettings3D& settings);
    void find_lights(const Registry& registry, const ExtractView& view, const RenderSettings3D& settings);
    void make_local_shadows(const RenderSettings3D& settings);
    void make_lists(Vec3 camera);

    Resources& resources_;
    AssetManager& assets_;
    JobSystem& jobs_;
    SceneRenderer3D::NodeMatrices node_matrices_;
    float alpha_ = 1;
    Scene scene_;
    WeatherState weather_;
    std::vector<Record> records_;
    std::vector<const GpuMaterial*> materials_;
    std::vector<Past> past_;  // by entity index; of all models of an entity together
    std::vector<Mat4> joint_matrices_;
    std::vector<std::uint8_t> moved_;  // by record
    std::vector<Mat4> past_worlds_;
    std::vector<std::uint8_t> past_lods_;
    std::vector<Vec4> past_rows_;
    struct DrawnMap {
        int x, y, size;  // y = -1 - n: cascade n
        std::uint64_t contents;
        bool operator==(const DrawnMap&) const = default;
    };
    std::vector<DrawnMap> drawn_maps_;  // what the textures hold since the last picture
    struct StillMap {
        std::uint64_t seen = 0;  // still_contents of the last picture
        std::uint64_t drawn = 0;  // in the second texture
        int same = 0;  // pictures in a row with the same `seen`
    };
    std::array<StillMap, kMaxCascades> still_maps_{};
    std::uint64_t frame_ = 1;
    struct ShadowWish {
        std::size_t light;
        float importance;
        float half_angle;  // degrees; 0: point light
    };
    std::vector<ShadowWish> wishes_;
};

}  // namespace maze::scene

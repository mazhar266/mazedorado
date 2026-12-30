#pragma once
// Draws a 3D scene: everything with a MeshRenderer, with the lights and the Environment of the registry.
//
//   auto renderer = SceneRenderer3D::create(device, assets, jobs, {});
//   ...every frame, between Renderer2D::begin_frame and present:
//   renderer->draw(registry, *active_camera_view_3d(registry, size, alpha), alpha, renderer_2d);
//
// Main thread only. How a frame is made is written in docs/architecture.md, "render3d".
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "maze/core/json.hpp"
#include "maze/core/math3d.hpp"
#include "maze/core/result.hpp"
#include "maze/ecs/entity.hpp"
#include "maze/gpu/types.hpp"

namespace maze {

class AssetManager;
class JobSystem;
class Registry;
class Renderer2D;
struct WindField;
namespace gpu {
class CommandList;
class Device;
}  // namespace gpu

enum class Quality3D { Low, Medium, High, Ultra };
enum class AntiAliasing3D {
    None,
    Fast,     // smooths the edges of the finished picture; sharp, no traces behind moving things
    Temporal  // collects several frames: the best picture, also calms fine patterns
};

// How a picture that is drawn smaller than the target (render_scale below 1) gets its size.
enum class Upscaling3D {
    Simple,   // stretched and sharpened a little
    Temporal  // from several frames, which gives back most details. Only with AntiAliasing3D::Temporal
};

// The defaults are those of Quality3D::High. Effects that a scene must ask for in its Environment or Camera3D cost
// nothing in other scenes, whatever is set here.
struct RenderSettings3D {
    bool vsync = true;                // for the owner of the swap chain; not used here
    float render_scale = 1.0f;        // size of the 3D picture relative to the target, 0.25 to 2
    AntiAliasing3D anti_aliasing = AntiAliasing3D::Temporal;
    Upscaling3D upscaling = Upscaling3D::Simple;
    float sharpness = 1.0f;  // 0 to 2; 1: gives back what anti-aliasing and scaling take, 0: nothing is sharpened
    int shadow_size = 2048;  // of the sun, pixels per cascade; 0: no shadows of the sun
    int shadow_cascades = 4;  // 1 to 4
    float shadow_distance = 100.0f;  // metres; nothing further away gets a shadow of the sun
    int local_shadow_size = 4096;  // of all point and spot lights together; 0: they have no shadows
    int shadow_filter = 2;  // 0: hard edges, 1: 3 x 3 pixels, 2: 5 x 5
    bool ambient_occlusion = true;
    float ambient_occlusion_radius = 0.8f;  // metres
    float bloom = 0.04f;  // part of the light that spreads around bright places; 0: none
    int volumetric_fog = 2;  // 0 to 3: how fine; 0: the fog is a formula without shadows. Environment.fog_light
    float volumetric_fog_distance = 100.0f;  // metres; the formula goes on behind that
    // 0 to 2. 0: a ground has two layers at a place, and nothing has a parallax. 1: a rougher parallax.
    int material_detail = 2;
    // 0.1 to 1: how much of the size of large pictures is used, in steps of a half. 0.5 needs a quarter of the memory.
    float texture_detail = 1.0f;
    // Shadows of plants near the camera move in the wind, so their maps are drawn in every picture.
    bool wind_shadows = true;
    // Keeps the shadows of things that stand still in a second set of maps, so that only what moves is drawn in every
    // picture. They are made again when the camera has gone so many metres. 0: off.
    float still_shadows = 0.0f;
    int reflections = 2;  // 0 to 3: how fine; 0: only the sky is mirrored. Environment.reflections
    bool contact_shadows = true;  // Environment.contact_shadows
    bool bounce_light = true;  // Environment.bounce_light
    int depth_of_field = 2;  // 0 to 3: how round; 0: everything is sharp. Camera3D.focus_distance
    bool motion_blur = true;  // Camera3D.motion_blur
    // Objects that stand still are kept on the graphics card, which decides by itself what is seen. For scenes with many
    // thousands of objects. The picture is the same.
    bool gpu_culling = false;
    int anisotropy = 8;  // 1 to 16; sharpness of textures seen from the side
    float lod_pixels = 1.0f;  // a simpler mesh is used when its error is smaller than this
    float min_pixels = 1.0f;  // things that look smaller than this are not drawn; 0: all are
    float detail_distance = 1.0f;  // 0.1 to 4: multiplies draw_distance, fade_distance and lod_distances
    int max_particles = 50000;  // in one picture; the closest emitters come first
    int max_lights = 1024;  // point and spot lights in one picture; the least important ones are left out

    static RenderSettings3D preset(Quality3D quality);
    bool operator==(const RenderSettings3D&) const = default;
};
// For project.json: "quality" ("low", "medium", "high", "ultra") gives the start values, every other field of the structure
// replaces one. Unknown keys and values that are out of range are errors.
Result<RenderSettings3D> parse_render_settings_3d(const Json& json);

struct RenderStats3D {
    int draw_calls = 0;  // of all passes, shadows included
    int objects = 0;  // mesh parts in the picture
    int culled = 0;  // mesh parts outside of the picture
    int lights = 0;
    int shadow_maps = 0;
    int shadow_maps_drawn = 0;  // the others did not change since the last picture
    int particles = 0;
    int passes = 0;  // of the graphics card, see SceneRenderer3D::passes
    std::uint64_t picture_memory = 0;  // bytes of all pictures between the passes and of those kept for the next frame
    std::uint64_t texture_memory = 0;  // bytes of the pictures of materials, skies and particles, for the whole device
    std::uint64_t mesh_memory = 0;  // bytes of the models
    int gpu_objects = 0;  // of gpu_culling; not in `objects`, `culled` and `triangles`, which only the card knows
    std::uint64_t triangles = 0;  // of all passes
    double gpu_ms = 0.0;  // some frames old; 0 unless gpu::Device::set_timing is on
};

// Where to draw when there is no Renderer2D.
struct SceneTarget3D {
    gpu::CommandList& commands;
    gpu::Texture
        texture;  // color target. 8 bit formats without sRGB get encoded colours, formats with sRGB linear ones
    Rect area;  // pixels; the rest is left as it is. Empty: everything
};

class SceneRenderer3D {
public:
    // Matrices of all nodes of an entity's model relative to the entity, between the last two steps: that is
    // AnimationSystem3D::node_matrices. An empty result means the pose of the file. The result must stay valid during
    // the call of draw.
    using NodeMatrices = std::function<std::span<const Mat4>(Entity e, float alpha)>;

    // Device, assets and jobs must live longer.
    static Result<std::unique_ptr<SceneRenderer3D>> create(gpu::Device& device, AssetManager& assets, JobSystem& jobs,
                                                           NodeMatrices node_matrices,
                                                           const RenderSettings3D& settings = {});
    ~SceneRenderer3D();
    SceneRenderer3D(const SceneRenderer3D&) = delete;
    SceneRenderer3D& operator=(const SceneRenderer3D&) = delete;

    void set_settings(const RenderSettings3D& settings);  // from the next draw on
    const RenderSettings3D& settings() const;

    // Moves the particles, the wind and the water. In every step of the game, after everything else has moved; not
    // while it is paused.
    void step(const Registry& registry, float dt);
    // The wind after the last step, for other things that move in it. See wind.hpp.
    const WindField& wind() const;
    double seconds() const;  // of all steps since the last reset; for water_at in water.hpp

    // Into the current target of `target`, which must come from create_gpu_renderer_2d. Covers the virtual screen.
    void draw(const Registry& registry, const View3D& view, float alpha, Renderer2D& target);
    // The same, between begin_frame and end_frame of the device.
    void draw(const Registry& registry, const View3D& view, float alpha, const SceneTarget3D& target);

    // On top of everything in the next draw, one pixel wide.
    void debug_line(Vec3 from, Vec3 to, Color color);
    // After a jump of the camera: nothing of the last frames is mixed in.
    void reset_history();
    // For a new scene: the same, and all particles are gone.
    void reset();
    // Takes the models of all visible things to the graphics card now. For the start of a scene, outside of a frame:
    // the data goes in small pieces then. Without it, all of it waits in memory during the first picture.
    void upload_models(const Registry& registry);

    const RenderStats3D& stats() const;
    // Names of the passes of the last picture, in their order. The benchmark measures them under these names.
    const std::vector<std::string>& passes() const;

    // For tests: the lit picture before tone mapping (RGBA16Float, linear, exposure included), after the last draw.
    // Empty unless `keep_lit_picture` was set before that draw.
    void keep_lit_picture(bool keep);
    gpu::Texture lit_picture() const;

private:
    struct Impl;
    explicit SceneRenderer3D(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

#include "maze/render3d/scene_renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <format>
#include <map>
#include <numeric>
#include <utility>

#include "maze/core/log.hpp"
#include "maze/gpu/device.hpp"
#include "maze/render3d/gpu_renderer_2d.hpp"
#include "render_graph.hpp"
#include "scene_clouds.hpp"
#include "scene_extract.hpp"
#include "scene_finish.hpp"
#include "scene_fog.hpp"
#include "scene_lens.hpp"
#include "scene_levels.hpp"
#include "scene_near.hpp"
#include "scene_reflections.hpp"
#include "scene_water.hpp"
#include "shaders/light_grid.hpp"
#include "shaders/lines.hpp"
#include "shaders/occlusion.hpp"
#include "shaders/particles.hpp"
#include "shaders/post.hpp"
#include "shaders/scene.hpp"
#include "shaders/sky_light.hpp"

namespace maze {

using namespace scene;
using gpu::BindGroupEntry;
using gpu::BindingType;
using gpu::Format;
using gpu::State;
using gpu::TextureUsage;

namespace {

constexpr Format kPicture = Format::RGBA16Float;
constexpr Format kDepth = Format::Depth32Float;
constexpr Format kMotion = Format::RG16Float;
constexpr Format kSurface = Format::RGBA16Float;  // see `Lit` in scene.slang
constexpr Format kBloom = Format::RG11B10Float;
constexpr int kSpecularSize = 128;
constexpr int kSpecularLevels = 6;
constexpr int kDiffuseSize = 16;
constexpr int kTableSize = 64;
constexpr int kBloomSteps = 6;

float halton(std::uint32_t index, std::uint32_t base) {
    float result = 0, part = 1;
    for (; index > 0; index /= base) {
        part /= static_cast<float>(base);
        result += part * static_cast<float>(index % base);
    }
    return result;
}

Vec4 size4(int width, int height) {
    const auto w = static_cast<float>(width), h = static_cast<float>(height);
    return {w, h, 1.0f / w, 1.0f / h};
}
Vec4 with_w(Vec3 v, float w) { return {v.x, v.y, v.z, w}; }

// LitSurface: the lit picture together with kSurface, for passes that work on the finished picture.
enum class GeometryPass { Shadow, Depth, Motion, Lit, LitSurface };

}  // namespace

void scene::report(const char* what, const std::string& error) {
    static std::vector<std::string> said;
    const std::string message = std::format("3D renderer, {}: {}", what, error);
    if (std::ranges::find(said, message) != said.end()) return;
    log::error("{}", message);
    if (said.size() < 100) said.push_back(message);
}

struct SceneRenderer3D::Impl {
    Impl(gpu::Device& d, AssetManager& assets, JobSystem& j, NodeMatrices node_matrices, const RenderSettings3D& s)
        : device(d), resources(d, assets), assets(assets), jobs(j),
          extractor(d, resources, assets, j, std::move(node_matrices)), fog(d), levels(d), near_light(d, levels),
          reflections(d, levels), camera(d), clouds(d, levels), water(d), settings(s) {}
    ~Impl();
    Result<void> init();
    Result<void> draw(const Registry& registry, const View3D& view, float alpha, const SceneTarget3D& target);

    gpu::Device& device;
    Resources resources;
    AssetManager& assets;
    JobSystem& jobs;
    Extractor extractor;
    Particles particles;
    VolumetricFog fog;
    PictureLevels levels;
    NearLight near_light;
    Reflections reflections;
    CameraEffects camera;
    CloudShapes clouds;
    WaterDrawing water;
    RenderSettings3D settings;
    RenderGraphPool pool;
    RenderStats3D stats;
    std::vector<std::string> passes;

    gpu::PipelineLayout scene_layout, grid_layout, sky_layout, occlusion_layout, post_layout, line_layout,
        particle_layout;
    std::map<std::uint32_t, gpu::Pipeline> geometry;  // by pass and variant
    std::map<std::pair<int, Format>, gpu::Pipeline> post;
    std::map<Format, gpu::Pipeline> lines_pipeline;
    gpu::Pipeline particle_pipeline, sky_pipeline, sky_surface_pipeline, grid_pipeline, specular_pipeline,
        diffuse_pipeline, table_pipeline, occlusion_pipeline, smooth_pipeline;
    std::array<gpu::Sampler, 4> material_samplers;
    int samplers_anisotropy = 0;
    gpu::Sampler shadow_sampler, smooth_sampler, sky_sampler, cloud_sampler;

    gpu::Buffer clusters;
    gpu::Texture specular_cube, diffuse_cube, table;
    gpu::Texture no_sun_shadow, no_local_shadow, no_fog;
    // These keep their contents from picture to picture; only what changes is drawn again.
    gpu::Texture sun_map, local_map, cover_map;
    gpu::Texture still_map;  // of the sun, with only what stands still: the setting still_shadows
    bool cover_map_new = true;
    int sun_map_size = 0, sun_map_layers = 0, local_map_size = 0;
    bool sun_map_new = true, local_map_new = true, still_map_new = true;
    gpu::Pipeline clear_pipeline;  // for one tile of local_map

    // Whether some part of the view had more lights than fit is only known on the graphics card. Asked now and then.
    gpu::Buffer overflow_copy;
    std::uint64_t overflow_frame = 0;  // of the device, in which the copy is made; 0: none
    bool said_overflow = false, said_no_shadow = false, said_left_out = false, said_particles = false;
    void tell_limits();
    bool scene_start = true;  // the next frame may take longer
    bool prepared = false;  // table and the empty shadow maps
    std::optional<SkyConstants> sky_drawn;
    std::uint32_t sky_frame = 0;
    Vec3 cloud_way;  // metres that the wind has carried the clouds
    gpu::Texture sky_drawn_texture;

    std::array<gpu::Texture, 2> history;
    // Only for temporal upscaling: what was uncovered since the last picture has nothing in the history.
    std::array<gpu::Texture, 2> depths;
    int depths_width = 0, depths_height = 0;
    bool depths_valid = false;
    int history_width = 0, history_height = 0;
    bool history_valid = false;
    bool last_view_valid = false;  // previous_view_projection is that of the picture before this one
    Vec3 last_position, last_forward;
    Float2 jitter;  // of this picture, in its pixels: what is at x is drawn at x + jitter
    float seconds = 0;  // of the game, since the last picture
    float history_exposure = 1;
    Mat4 previous_view_projection;
    std::uint32_t frame_number = 0;

    struct Line {
        Vec3 position;
        Vec4 color;
    };
    std::vector<Line> lines;
    bool keep_lit = false;
    gpu::Texture lit;
    int lit_width = 0, lit_height = 0;

    // --- this frame
    Scene* scene = nullptr;
    const Particles::Drawing* particle_drawing = nullptr;
    FrameConstants frame;
    std::uint32_t near_flags = 0;  // NearFlags of this frame
    gpu::BufferBinding frame_binding, objects_binding, skins_binding, lights_binding, views_binding, sky_binding,
        weather_binding, finish_binding, exposure_binding;
    gpu::TransientData instances;
    std::vector<BindGroupEntry> geometry_entries;  // of geometry_group, for decals, which add the depth
    gpu::BindGroup geometry_group, field_group;  // the second with the objects of the field
    gpu::Texture sky_texture;

    enum class Family { Plain, Rich, Ground, Decal, Wet, Leaves };  // of fragment shaders, see scene.slang
    struct Variant {
        gpu::Cull cull = gpu::Cull::Back;
        bool skinned = false, mask = false, blend = false;
        bool wind = false;
        Family family = Family::Plain;
    };
    Variant variant_of(const GpuMaterial& material, bool mirrored, bool skinned, bool partly, bool wet) const;
    Result<gpu::Pipeline> geometry_pipeline(GeometryPass pass, Variant variant);
    void make_surface_pipelines();
    bool surface_pipelines = false;
    void make_common_pipelines();  // so that no frame has to wait for the driver when something new appears
    Result<gpu::Pipeline> post_pipeline(const gpu::ShaderCode& fragment, int id, Format format);
    Result<void> make_samplers();
    Result<void> resize_history(int width, int height);
    Result<void> resize_depths(int width, int height);
    Result<gpu::Texture> make_target(Format format, int width, int height, const char* name,
                                     TextureUsage more = TextureUsage::None);
    void release_pictures();
    Result<void> prepare_shadow_maps();
    template <class T> Result<gpu::BufferBinding> upload(std::span<const T> data);
    Result<void> prepare_frame(const Registry& registry, const ExtractView& view, float alpha,
                               const Environment& environment, bool temporal);
    void draw_list(PassContext& pass, GeometryPass kind, std::span<const Batch> list, const Mat4& view_projection,
                   gpu::BindGroup light_group);
    void fullscreen(PassContext& pass, const gpu::ShaderCode& fragment, int id, const PostPush& push,
                    gpu::Texture target, Format view_format, Rect area, gpu::Load load, gpu::Texture picture,
                    gpu::Texture second = {}, gpu::Texture motion = {}, gpu::Texture depth = {},
                    gpu::Texture last_depth = {});
    CullView picture_cull;
    void draw_decals(PassContext& pass, GeometryPass kind, gpu::BindGroup light_group, gpu::Texture depth);
    void cull_field(gpu::CommandList& commands, const CullView& view, Field::Target target);
    enum class Part { All, NoLeaves, Solid, Holes };
    void draw_field(PassContext& pass, GeometryPass kind, Field::Target target, const Mat4& view_projection,
                    gpu::BindGroup light_group, Part part = Part::All);
    CullView shadow_cull(const ShadowMap& map, float texel) const;
    void draw_depth(PassContext& pass, GeometryPass kind, const DrawList& list, Field::Target target,
                    const Mat4& view_projection);
    void draw_shadow_map(PassContext& pass, const ShadowMap& map);
    // Things and particles, together from back to front.
    void draw_transparent(PassContext& pass, gpu::BindGroup light_group, gpu::Texture depth, gpu::Texture sun_shadows,
                          gpu::Texture fog_volume);
    void draw_lines(PassContext& pass, gpu::Texture target, Format format, Rect area, const Mat4& view_projection);
};

namespace {
gpu::Binding binding(BindingType type, std::uint32_t slot, std::uint32_t count = 1) {
    return {.type = type, .slot = slot, .count = count};
}
}  // namespace

// --- objects that stay ---------------------------------------------------------------

SceneRenderer3D::Impl::~Impl() {
    release_pictures();
    pool.clear(device);
    for (const auto& [key, p] : geometry)
        device.destroy(p);
    for (const auto& [key, p] : post)
        device.destroy(p);
    for (const auto& [key, p] : lines_pipeline)
        device.destroy(p);
    for (const gpu::Pipeline p :
         {clear_pipeline, particle_pipeline, sky_pipeline, sky_surface_pipeline, grid_pipeline, specular_pipeline,
          diffuse_pipeline, table_pipeline, occlusion_pipeline, smooth_pipeline}) {
        if (p) device.destroy(p);
    }
    for (const gpu::Sampler s : material_samplers)
        if (s) device.destroy(s);
    for (const gpu::Sampler s : {shadow_sampler, smooth_sampler, sky_sampler, cloud_sampler})
        if (s) device.destroy(s);
    if (clusters) device.destroy(clusters);
    if (overflow_copy) device.destroy(overflow_copy);
    for (const gpu::Texture t : {specular_cube, diffuse_cube, table, no_sun_shadow, no_local_shadow, no_fog, sun_map,
                                 local_map, cover_map, still_map})
        if (t) device.destroy(t);
}

void SceneRenderer3D::Impl::release_pictures() {
    for (gpu::Texture* t : {&history[0], &history[1], &depths[0], &depths[1], &lit}) {
        if (*t) device.destroy(*t);
        *t = {};
    }
    history_width = history_height = depths_width = depths_height = lit_width = lit_height = 0;
    history_valid = depths_valid = false;
}

Result<gpu::Texture> SceneRenderer3D::Impl::make_target(Format format, int width, int height, const char* name,
                                                        TextureUsage more) {
    return device.create_texture({.format = format,
                                  .width = width,
                                  .height = height,
                                  .usage = TextureUsage::ColorTarget | TextureUsage::ShaderRead | more,
                                  .name = name});
}

Result<void> SceneRenderer3D::Impl::init() {
    using B = BindingType;
    const auto layout = [&](gpu::PipelineLayout& target, gpu::PipelineLayoutDesc desc) -> Result<void> {
        Result<gpu::PipelineLayout> made = device.create_pipeline_layout(desc);
        if (!made) return Error{made.error()};
        target = made.value();
        return {};
    };
    const gpu::BindGroupLayout geometry_group_layout{
        {binding(B::ConstantBuffer, 0), binding(B::ConstantBuffer, 1), binding(B::StructuredBuffer, 0),
         binding(B::StructuredBuffer, 1), binding(B::Texture, 2), binding(B::Texture, 3), binding(B::Sampler, 0, 4)}};
    const gpu::BindGroupLayout material = material_layout();
    const gpu::BindGroupLayout light{
        {binding(B::StructuredBuffer, 0), binding(B::StructuredBuffer, 1), binding(B::StructuredBuffer, 2),
         binding(B::Texture, 3), binding(B::Texture, 4), binding(B::Texture, 5), binding(B::Texture, 6),
         binding(B::Texture, 7), binding(B::Texture, 8), binding(B::Texture, 9), binding(B::Texture, 10),
         binding(B::Texture, 11), binding(B::Texture, 12), binding(B::ConstantBuffer, 0), binding(B::Sampler, 0),
         binding(B::Sampler, 1), binding(B::Sampler, 2), binding(B::Sampler, 3)}};
    if (Result<void> r = layout(
            scene_layout,
            {.push_constants = sizeof(Mat4), .groups = {geometry_group_layout, material, light}, .name = "scene"});
        !r)
        return r;
    if (Result<void> r =
            layout(grid_layout, {.groups = {{{binding(B::ConstantBuffer, 0), binding(B::StructuredBuffer, 0),
                                              binding(B::StorageBuffer, 0)}}},
                                 .name = "light grid"});
        !r)
        return r;
    if (Result<void> r = fog.init(light); !r) return r;
    if (Result<void> r = water.init(light); !r) return r;
    if (Result<void> r = layout(sky_layout, {.push_constants = sizeof(SkyLevelPush),
                                             .groups = {{{binding(B::ConstantBuffer, 0), binding(B::Texture, 0),
                                                          binding(B::Sampler, 0), binding(B::StorageTexture, 0)}},
                                                        {{binding(B::StorageTexture, 0)}}},
                                             .name = "light of the sky"});
        !r)
        return r;
    if (Result<void> r =
            layout(occlusion_layout,
                   {.push_constants = sizeof(OcclusionPush),
                    .groups = {{{binding(B::ConstantBuffer, 0), binding(B::Texture, 0), binding(B::Texture, 1),
                                 binding(B::StorageTexture, 0), binding(B::StorageTexture, 1)}}},
                    .name = "occlusion"});
        !r)
        return r;
    if (Result<void> r =
            layout(post_layout, {.push_constants = sizeof(PostPush),
                                 .groups = {{{binding(B::ConstantBuffer, 0), binding(B::ConstantBuffer, 1)}},
                                            {{binding(B::Texture, 0), binding(B::Texture, 1), binding(B::Texture, 2),
                                              binding(B::Texture, 3), binding(B::StructuredBuffer, 4),
                                              binding(B::Texture, 5), binding(B::Sampler, 0)}}},
                                 .name = "post"});
        !r)
        return r;
    if (Result<void> r = layout(line_layout, {.push_constants = sizeof(Mat4), .groups = {}, .name = "lines"}); !r)
        return r;
    if (Result<void> r = resources.init(scene_layout); !r) return r;
    if (Result<void> r = extractor.field().init(); !r) return r;

    if (Result<void> r = layout(particle_layout,
                                {.push_constants = sizeof(ParticlePush),
                                 .groups = {{{binding(B::ConstantBuffer, 0), binding(B::StructuredBuffer, 0),
                                              binding(B::Texture, 1), binding(B::Texture, 2), binding(B::Texture, 3),
                                              binding(B::Texture, 4), binding(B::Sampler, 0), binding(B::Sampler, 1)}},
                                            {{binding(B::Texture, 0)}}},
                                 .name = "particles"});
        !r)
        return r;
    Result<gpu::Pipeline> particle = device.create_graphics_pipeline(
        {.layout = particle_layout,
         .shaders = {shaders::particles::particleVertex, shaders::particles::particleFragment},
         .cull = gpu::Cull::None,
         .colors = {{.format = kPicture, .blend = gpu::Blend::Premultiplied}},
         .depth = {.format = kDepth, .write = false},
         .name = "particles"});
    if (!particle) return Error{particle.error()};
    particle_pipeline = particle.value();

    const auto compute = [&](gpu::Pipeline& target, gpu::PipelineLayout l,
                             const gpu::ShaderCode& code) -> Result<void> {
        Result<gpu::Pipeline> made = device.create_compute_pipeline({.layout = l, .shader = code, .name = code.entry});
        if (!made) return Error{made.error()};
        target = made.value();
        return {};
    };
    for (const auto& [target, l, code] : {std::tuple{&grid_pipeline, grid_layout, &shaders::light_grid::cullLights},
                                          {&specular_pipeline, sky_layout, &shaders::sky_light::specularMain},
                                          {&diffuse_pipeline, sky_layout, &shaders::sky_light::diffuseMain},
                                          {&table_pipeline, sky_layout, &shaders::sky_light::tableMain},
                                          {&occlusion_pipeline, occlusion_layout, &shaders::occlusion::occlusionMain},
                                          {&smooth_pipeline, occlusion_layout, &shaders::occlusion::smoothMain}}) {
        if (Result<void> r = compute(*target, l, *code); !r) return r;
    }
    for (const bool surface : {false, true}) {
        gpu::GraphicsPipelineDesc desc{.layout = scene_layout,
                                       .shaders = {shaders::scene::skyVertex, surface
                                                                                  ? shaders::scene::skySurfaceFragment
                                                                                  : shaders::scene::skyFragment},
                                       .cull = gpu::Cull::None,
                                       .colors = {{.format = kPicture}},
                                       .depth = {.format = kDepth, .write = false},
                                       .name = "sky"};
        if (surface) desc.colors.push_back({.format = kSurface});
        Result<gpu::Pipeline> sky = device.create_graphics_pipeline(desc);
        if (!sky) return Error{sky.error()};
        (surface ? sky_surface_pipeline : sky_pipeline) = sky.value();
    }

    const auto sampler = [&](gpu::Sampler& target, const gpu::SamplerDesc& desc) -> Result<void> {
        Result<gpu::Sampler> made = device.create_sampler(desc);
        if (!made) return Error{made.error()};
        target = made.value();
        return {};
    };
    const auto clamp = gpu::AddressMode::ClampToEdge;
    if (Result<void> r = sampler(shadow_sampler, {.address_u = clamp,
                                                  .address_v = clamp,
                                                  .address_w = clamp,
                                                  .compare = gpu::Compare::GreaterEqual,
                                                  .name = "shadows"});
        !r)
        return r;
    if (Result<void> r =
            sampler(smooth_sampler, {.address_u = clamp, .address_v = clamp, .address_w = clamp, .name = "smooth"});
        !r)
        return r;
    if (Result<void> r = sampler(sky_sampler, {.address_v = clamp, .name = "sky"}); !r) return r;
    if (Result<void> r = sampler(cloud_sampler, {.name = "clouds"}); !r) return r;
    if (Result<void> r = levels.init(smooth_sampler); !r) return r;
    if (Result<void> r = near_light.init(smooth_sampler); !r) return r;
    if (Result<void> r = reflections.init(smooth_sampler, kPicture); !r) return r;
    if (Result<void> r = camera.init(smooth_sampler); !r) return r;

    const std::vector<std::uint32_t> empty(std::size_t{kClustersX} * kClustersY * kClustersZ * (kClusterLights + 1) +
                                           1);
    Result<gpu::Buffer> buffer =
        device.create_buffer({.size = empty.size() * sizeof(std::uint32_t),
                              .usage = gpu::BufferUsage::ShaderRead | gpu::BufferUsage::ShaderWrite,
                              .name = "light grid"},
                             std::as_bytes(std::span(empty)));
    if (!buffer) return Error{buffer.error()};
    Result<gpu::Buffer> copy = device.create_buffer(
        {.size = sizeof(std::uint32_t), .memory = gpu::Memory::Readback, .name = "light grid check"});
    if (!copy) return Error{copy.error()};
    overflow_copy = copy.value();
    Result<gpu::Pipeline> clear =
        device.create_graphics_pipeline({.layout = scene_layout,
                                         .shaders = {shaders::scene::clearVertex},
                                         .cull = gpu::Cull::None,
                                         .depth = {.format = kDepth, .compare = gpu::Compare::Always},
                                         .name = "clear shadow"});
    if (!clear) return Error{clear.error()};
    clear_pipeline = clear.value();
    clusters = buffer.value();

    const auto texture = [&](gpu::Texture& target, const gpu::TextureDesc& desc) -> Result<void> {
        Result<gpu::Texture> made = device.create_texture(desc);
        if (!made) return Error{made.error()};
        target = made.value();
        return {};
    };
    const TextureUsage written = TextureUsage::ShaderRead | TextureUsage::ShaderWrite;
    const auto cube = [&](int size, int mips, const char* name) {
        return gpu::TextureDesc{.type = gpu::TextureType::Cube,
                                .format = kPicture,
                                .width = size,
                                .height = size,
                                .layers = 6,
                                .mips = mips,
                                .usage = written,
                                .name = name};
    };
    if (Result<void> r = texture(specular_cube, cube(kSpecularSize, kSpecularLevels, "reflected sky")); !r) return r;
    if (Result<void> r = texture(diffuse_cube, cube(kDiffuseSize, 1, "diffuse sky")); !r) return r;
    if (Result<void> r = texture(table, {.format = Format::RG16Float,
                                         .width = kTableSize,
                                         .height = kTableSize,
                                         .usage = written,
                                         .name = "reflection table"});
        !r)
        return r;
    constexpr std::array<std::uint16_t, 4> kNoFog{0, 0, 0, 0x3C00};  // no light, and everything arrives
    const std::array<std::span<const std::byte>, 1> no_fog_data{std::as_bytes(std::span(kNoFog))};
    Result<gpu::Texture> empty_fog = device.create_texture(
        {.type = gpu::TextureType::Texture3D, .format = Format::RGBA16Float, .name = "no fog"}, no_fog_data);
    if (!empty_fog) return Error{empty_fog.error()};
    no_fog = empty_fog.value();
    const TextureUsage depth = TextureUsage::ShaderRead | TextureUsage::DepthTarget;
    if (Result<void> r = texture(no_sun_shadow, {.format = kDepth, .layers = 2, .usage = depth, .name = "no shadow"});
        !r)
        return r;
    return texture(no_local_shadow, {.format = kDepth, .usage = depth, .name = "no shadow"});
}

Result<void> SceneRenderer3D::Impl::make_samplers() {
    if (samplers_anisotropy == settings.anisotropy) return {};
    for (std::size_t i = 0; i < 4; ++i) {
        const gpu::Filter filter = (i & 1) != 0 ? gpu::Filter::Nearest : gpu::Filter::Linear;
        const gpu::AddressMode mode = (i & 2) != 0 ? gpu::AddressMode::ClampToEdge : gpu::AddressMode::Repeat;
        Result<gpu::Sampler> made = device.create_sampler({.min = filter,
                                                           .mag = filter,
                                                           .address_u = mode,
                                                           .address_v = mode,
                                                           .anisotropy = (i & 1) != 0 ? 1 : settings.anisotropy,
                                                           .name = "material"});
        if (!made) return Error{made.error()};
        if (material_samplers[i]) device.destroy(material_samplers[i]);
        material_samplers[i] = made.value();
    }
    samplers_anisotropy = settings.anisotropy;
    return {};
}

Result<void> SceneRenderer3D::Impl::prepare_shadow_maps() {
    const int layers = std::max(2, settings.shadow_cascades);  // at least two, so that it is an array on every system
    const auto make = [&](gpu::Texture& map, int size, int count, const char* name) -> Result<void> {
        if (map) device.destroy(map);
        map = {};
        extractor.forget_shadows();
        if (size == 0) return {};
        Result<gpu::Texture> made =
            device.create_texture({.format = kDepth,
                                   .width = size,
                                   .height = size,
                                   .layers = count,
                                   .usage = TextureUsage::ShaderRead | TextureUsage::DepthTarget,
                                   .name = name});
        if (!made) return Error{made.error()};
        map = made.value();
        return {};
    };
    if (sun_map_size != settings.shadow_size || (sun_map && sun_map_layers != layers)) {
        sun_map_size = 0;
        if (Result<void> r = make(sun_map, settings.shadow_size, layers, "shadows of the sun"); !r) return r;
        sun_map_size = settings.shadow_size;
        sun_map_layers = layers;
        sun_map_new = true;
        if (still_map) device.destroy(still_map);
        still_map = {};
    }
    if (static_cast<bool>(still_map) != (settings.still_shadows > 0.0f && settings.shadow_size > 0)) {
        const int size = settings.still_shadows > 0.0f ? settings.shadow_size : 0;
        if (Result<void> r = make(still_map, size, layers, "shadows of still things"); !r) return r;
        still_map_new = true;
    }
    if (local_map_size != settings.local_shadow_size) {
        local_map_size = 0;
        if (Result<void> r = make(local_map, settings.local_shadow_size, 1, "shadows of lights"); !r) return r;
        local_map_size = settings.local_shadow_size;
        local_map_new = true;
    }
    return {};
}

// Each of them once: a game that reaches a limit reaches it in every picture.
void SceneRenderer3D::Impl::tell_limits() {
    const auto tell = [](bool& said, const std::string& message) {
        if (!std::exchange(said, true)) log::warn("3D renderer: {}", message);
    };
    if (scene->lights_left_out > 0) {
        tell(said_left_out, std::format("{} lights are left out, because one picture has at most {} (max_lights)",
                                        scene->lights_left_out, settings.max_lights));
    }
    if (scene->lights_without_shadow > 0) {
        tell(said_no_shadow, std::format("{} lights cast no shadow, because there is no room for more shadow maps "
                                         "(local_shadow_size). A point light needs six",
                                         scene->lights_without_shadow));
    }
    if (particle_drawing->left_out > 0) {
        tell(said_particles,
             std::format("{} particles are left out, because one picture has at most {} (max_particles)",
                         particle_drawing->left_out, settings.max_particles));
    }
    if (overflow_frame != 0 && device.frame_finished(overflow_frame)) {
        std::uint32_t most = 0;
        std::memcpy(&most, device.mapped(overflow_copy).data(), sizeof(most));
        if (most > 0) {
            tell(said_overflow, std::format("{} lights reach the same place, but only the {} most important ones are "
                                            "used there. Give them a shorter range",
                                            most, kClusterLights));
        }
        overflow_frame = 0;
    }
}

Result<void> SceneRenderer3D::Impl::resize_history(int width, int height) {
    if (history[0] && history_width == width && history_height == height) return {};
    for (gpu::Texture& t : history) {
        if (t) device.destroy(t);
        t = {};
    }
    history_valid = false;
    for (gpu::Texture& t : history) {
        Result<gpu::Texture> made = make_target(kPicture, width, height, "history");
        if (!made) return Error{made.error()};
        t = made.value();
    }
    history_width = width;
    history_height = height;
    return {};
}

// Without a size they are given back.
Result<void> SceneRenderer3D::Impl::resize_depths(int width, int height) {
    if (depths_width == width && depths_height == height) return {};
    for (gpu::Texture& t : depths) {
        if (t) device.destroy(t);
        t = {};
    }
    depths_valid = false;
    depths_width = depths_height = 0;
    if (width == 0) return {};
    for (gpu::Texture& t : depths) {
        Result<gpu::Texture> made =
            device.create_texture({.format = kDepth,
                                   .width = width,
                                   .height = height,
                                   .usage = TextureUsage::DepthTarget | TextureUsage::ShaderRead,
                                   .name = "depth"});
        if (!made) return Error{made.error()};
        t = made.value();
    }
    depths_width = width;
    depths_height = height;
    return {};
}

// --- pipelines -----------------------------------------------------------------------

// `partly`: it dissolves. `wet`: this thing alone.
SceneRenderer3D::Impl::Variant SceneRenderer3D::Impl::variant_of(const GpuMaterial& material, bool mirrored,
                                                                 bool skinned, bool partly, bool wet) const {
    const bool mask = material.mask || partly;
    return {.cull = material.double_sided ? gpu::Cull::None
                    : mirrored            ? gpu::Cull::Front
                                          : gpu::Cull::Back,
            .skinned = skinned,
            .mask = mask,
            .blend = material.blend,
            .wind = material.wind && !skinned,
            .family = material.ground                              ? Family::Ground
                      : material.leaves && mask && !material.blend ? Family::Leaves
                      : material.rich                              ? Family::Rich
                      : wet || scene->wet                          ? Family::Wet
                                                                   : Family::Plain};
}

void SceneRenderer3D::Impl::make_common_pipelines() {
    const bool motion = settings.anti_aliasing == AntiAliasing3D::Temporal;
    for (const GeometryPass pass :
         {GeometryPass::Shadow, motion ? GeometryPass::Motion : GeometryPass::Depth, GeometryPass::Lit}) {
        for (const gpu::Cull cull : {gpu::Cull::Back, gpu::Cull::None, gpu::Cull::Front}) {
            for (const bool skinned : {false, true}) {
                for (const bool mask : {false, true})
                    check(geometry_pipeline(pass, {.cull = cull, .skinned = skinned, .mask = mask}), "pipeline");
                if (pass == GeometryPass::Lit)
                    check(geometry_pipeline(pass, {.cull = cull, .skinned = skinned, .blend = true}), "pipeline");
            }
        }
    }
}

// The same for scenes that need kSurface.
void SceneRenderer3D::Impl::make_surface_pipelines() {
    if (std::exchange(surface_pipelines, true)) return;
    for (const gpu::Cull cull : {gpu::Cull::Back, gpu::Cull::None, gpu::Cull::Front}) {
        for (const bool skinned : {false, true})
            for (const bool mask : {false, true})
                check(geometry_pipeline(GeometryPass::LitSurface, {.cull = cull, .skinned = skinned, .mask = mask}),
                      "pipeline");
    }
}

Result<gpu::Pipeline> SceneRenderer3D::Impl::geometry_pipeline(GeometryPass pass, Variant variant) {
    const auto [cull, skinned, mask, wants_blend, wind, wanted_family] = variant;
    const bool blend = wants_blend && pass == GeometryPass::Lit;
    const bool lit_picture = pass == GeometryPass::Lit || pass == GeometryPass::LitSurface;
    const Family family = lit_picture ? wanted_family : Family::Plain;
    const std::uint32_t key = static_cast<std::uint32_t>(pass) | static_cast<std::uint32_t>(cull) << 4 |
                              (skinned ? 1u : 0u) << 8 | (mask ? 1u : 0u) << 9 | (blend ? 1u : 0u) << 10 |
                              (wind ? 1u : 0u) << 11 | static_cast<std::uint32_t>(family) << 12;
    if (const auto known = geometry.find(key); known != geometry.end()) return known->second;

    namespace code = shaders::scene;
    gpu::GraphicsPipelineDesc desc;
    desc.layout = scene_layout;
    desc.cull = cull;
    desc.depth.format = kDepth;
    const auto vertex = [&](const gpu::ShaderCode& plain, const gpu::ShaderCode& with_skin,
                            const gpu::ShaderCode& in_wind) {
        return skinned ? with_skin : wind ? in_wind : plain;
    };
    const auto depth_vertex = [&] {
        return mask ? vertex(code::depthMaskVertex, code::depthMaskSkinnedVertex, code::depthMaskWindVertex)
                    : vertex(code::depthVertex, code::depthSkinnedVertex, code::depthWindVertex);
    };
    switch (pass) {
    case GeometryPass::Shadow:
        desc.depth_clamp = true;
        desc.depth.slope_bias = -2.0f;
        desc.shaders = {depth_vertex()};
        if (mask) desc.shaders.push_back(code::shadowMaskFragment);
        break;
    case GeometryPass::Depth:
        desc.shaders = {depth_vertex()};
        if (mask) desc.shaders.push_back(code::depthMaskFragment);
        break;
    case GeometryPass::Motion:
        desc.shaders = {mask ? vertex(code::motionMaskVertex, code::motionMaskSkinnedVertex, code::motionMaskWindVertex)
                             : vertex(code::motionVertex, code::motionSkinnedVertex, code::motionWindVertex),
                        mask ? code::motionMaskFragment : code::motionFragment};
        desc.colors = {{.format = kMotion}};
        break;
    case GeometryPass::Lit:
    case GeometryPass::LitSurface: {
        const bool both = pass == GeometryPass::LitSurface;
        desc.shaders = {vertex(code::litVertex, code::litSkinnedVertex, code::litWindVertex)};
        switch (family) {
        case Family::Plain:
            desc.shaders.push_back(both   ? mask ? code::litMaskSurfaceFragment : code::litSurfaceFragment
                                   : mask ? code::litMaskFragment
                                          : code::litFragment);
            break;
        case Family::Rich:
            desc.shaders.push_back(both   ? mask ? code::richMaskSurfaceFragment : code::richSurfaceFragment
                                   : mask ? code::richMaskFragment
                                          : code::richFragment);
            break;
        case Family::Wet:
            desc.shaders.push_back(both   ? mask ? code::wetMaskSurfaceFragment : code::wetSurfaceFragment
                                   : mask ? code::wetMaskFragment
                                          : code::wetFragment);
            break;
        case Family::Leaves:
            desc.shaders.push_back(both ? code::leavesMaskSurfaceFragment : code::leavesMaskFragment);
            break;
        case Family::Ground: desc.shaders.push_back(both ? code::groundSurfaceFragment : code::groundFragment); break;
        case Family::Decal: desc.shaders = {code::decalVertex, both ? code::decalSurfaceFragment : code::decalFragment};
        }
        const bool decal = family == Family::Decal;
        desc.colors = {{.format = kPicture, .blend = blend || decal ? gpu::Blend::Alpha : gpu::Blend::None}};
        if (both) desc.colors.push_back({.format = kSurface, .blend = decal ? gpu::Blend::Additive : gpu::Blend::None});
        desc.depth.write = false;
        if (decal) desc.depth.compare = gpu::Compare::None;  // the back of the box, wherever the camera is
        break;
    }
    }
    desc.vertex_buffers = {{.stride = sizeof(Vec3)},
                           {.stride = sizeof(VertexRest)},
                           {.stride = sizeof(std::uint32_t), .per_instance = true}};
    // Only what the shader reads, in every pass.
    desc.attributes = {{.location = 0, .format = Format::RGB32Float, .offset = 0, .buffer = 0},
                       {.location = 4, .format = Format::R32Uint, .offset = 0, .buffer = 2}};
    if (lit_picture && family != Family::Decal)
        desc.attributes.push_back({.location = 1, .format = Format::RG32Uint, .offset = 0, .buffer = 1});
    if ((lit_picture && family != Family::Decal) || mask || wind)
        desc.attributes.push_back({.location = 2, .format = Format::R32Uint, .offset = 8, .buffer = 1});
    if ((lit_picture && family != Family::Decal) || mask)
        desc.attributes.push_back({.location = 3, .format = Format::RGBA32Float, .offset = 12, .buffer = 1});
    if (skinned) {
        desc.vertex_buffers.push_back({.stride = sizeof(VertexJoints)});
        desc.attributes.push_back({.location = 5, .format = Format::RGBA32Uint, .offset = 0, .buffer = 3});
    }
    constexpr std::array kNames{"shadow", "depth", "motion", "lit", "lit surface"};
    desc.name = kNames[static_cast<std::size_t>(pass)];
    Result<gpu::Pipeline> made = device.create_graphics_pipeline(desc);
    if (made) geometry.emplace(key, made.value());
    return made;
}

Result<gpu::Pipeline> SceneRenderer3D::Impl::post_pipeline(const gpu::ShaderCode& fragment, int id, Format format) {
    const auto known = post.find({id, format});
    if (known != post.end()) return known->second;
    Result<gpu::Pipeline> made =
        device.create_graphics_pipeline({.layout = post_layout,
                                         .shaders = {shaders::post::fullscreenVertex, fragment},
                                         .cull = gpu::Cull::None,
                                         .colors = {{.format = format}},
                                         .name = fragment.entry});
    if (made) post.emplace(std::pair{id, format}, made.value());
    return made;
}

// --- recording -----------------------------------------------------------------------

template <class T> Result<gpu::BufferBinding> SceneRenderer3D::Impl::upload(std::span<const T> data) {
    // At least one element: a binding cannot be empty.
    const std::uint64_t size = std::max<std::uint64_t>(data.size_bytes(), sizeof(T));
    Result<gpu::TransientData> memory = device.transient(size, std::lcm(std::uint64_t{256}, std::uint64_t{sizeof(T)}));
    if (!memory) return Error{memory.error()};
    if (data.empty()) {
        std::ranges::fill(memory.value().bytes, std::byte{0});
    } else {
        std::memcpy(memory.value().bytes.data(), data.data(), data.size_bytes());
    }
    return gpu::BufferBinding{memory.value().buffer, memory.value().offset, size, sizeof(T)};
}

// Bind group ids of `post`.
enum PostId { kTemporal, kUpscale, kBloomDown, kBloomUp, kShow, kEncode, kSmoothEdges };

void SceneRenderer3D::Impl::fullscreen(PassContext& pass, const gpu::ShaderCode& fragment, int id, const PostPush& push,
                                       gpu::Texture target, Format view_format, Rect area, gpu::Load load,
                                       gpu::Texture picture, gpu::Texture second, gpu::Texture motion,
                                       gpu::Texture depth, gpu::Texture last_depth) {
    const Result<gpu::Pipeline> pipeline = post_pipeline(fragment, id, view_format);
    const gpu::Texture white = resources.white();
    const std::array entries{BindGroupEntry::sampled(0, {.texture = picture}),
                             BindGroupEntry::sampled(1, {.texture = second ? second : white}),
                             BindGroupEntry::sampled(2, {.texture = motion ? motion : white}),
                             BindGroupEntry::sampled(3, {.texture = depth ? depth : white}),
                             BindGroupEntry::structured(4, exposure_binding),
                             BindGroupEntry::sampled(5, {.texture = last_depth ? last_depth : white}),
                             BindGroupEntry::sampling(0, smooth_sampler)};
    const std::array frame_entry{BindGroupEntry::constants(0, frame_binding),
                                 BindGroupEntry::constants(1, finish_binding)};
    const Result<gpu::BindGroup> group = device.transient_bind_group(post_layout, 2, entries);
    const Result<gpu::BindGroup> frame_group = device.transient_bind_group(post_layout, 1, frame_entry);
    if (!check(pipeline, fragment.entry) || !check(group, fragment.entry) || !check(frame_group, fragment.entry))
        return;
    pass.commands.begin_rendering({.colors = {{.view = {.texture = target, .format = view_format}, .load = load}}});
    pass.commands.set_viewport(area);
    pass.commands.set_scissor(area);
    pass.commands.set_pipeline(pipeline.value());
    pass.commands.bind_group(1, frame_group.value());
    pass.commands.bind_group(2, group.value());
    pass.commands.push_constants(push);
    pass.commands.draw({.vertex_count = 3});
    pass.commands.end_rendering();
}

void SceneRenderer3D::Impl::draw_list(PassContext& pass, GeometryPass kind, std::span<const Batch> list,
                                      const Mat4& view_projection, gpu::BindGroup light_group) {
    gpu::CommandList& commands = pass.commands;
    gpu::Pipeline pipeline;
    const GpuModel* model = nullptr;
    const GpuMaterial* material = nullptr;
    bool skinned = false;
    for (const Batch& batch : list) {
        const Item& item = *batch.first;
        // Shadow maps are kept while the camera moves, so nothing dissolves in them.
        const bool partly = (item.flags & kPartly) != 0 && kind != GeometryPass::Shadow;
        const Variant variant = variant_of(*item.material, (item.flags & kMirrored) != 0, item.skin != kNoSkin, partly,
                                           item.wetness > 0.0f);
        const Result<gpu::Pipeline> wanted = geometry_pipeline(kind, variant);
        if (!check(wanted, "pipeline")) continue;
        if (pipeline != wanted.value()) {
            const bool first = !pipeline;
            pipeline = wanted.value();
            commands.set_pipeline(pipeline);
            if (first) {
                commands.push_constants(view_projection);
                commands.bind_group(1, geometry_group);
                if (light_group) commands.bind_group(3, light_group);
            }
            commands.set_vertex_buffer(2, instances.buffer, instances.offset);
            model = nullptr;  // the strides belong to the pipeline
        }
        const bool colors = kind == GeometryPass::Lit || kind == GeometryPass::LitSurface;
        if (material != item.material && (colors || variant.mask || variant.wind || !material)) {
            material = item.material;
            commands.bind_group(2, material->group);
        }
        if (model != item.model || skinned != (item.skin != kNoSkin)) {
            model = item.model;
            skinned = item.skin != kNoSkin;
            commands.set_vertex_buffer(0, model->positions);
            commands.set_vertex_buffer(1, model->rest);
            if (skinned) commands.set_vertex_buffer(3, model->joints);
            commands.set_index_buffer(model->indices);
        }
        const MeshLod& lod = item.part->lods[item.lod];
        commands.draw_indexed({.index_count = lod.index_count,
                               .instance_count = batch.count,
                               .first_index = lod.first_index,
                               .vertex_offset = item.part->vertex_offset,
                               .first_instance = batch.begin});
        ++stats.draw_calls;
        stats.triangles += std::uint64_t{lod.index_count / 3} * batch.count;
    }
}

void SceneRenderer3D::Impl::draw_decals(PassContext& pass, GeometryPass kind, gpu::BindGroup light_group,
                                        gpu::Texture depth) {
    if (scene->decals.batches.empty()) return;
    std::vector<BindGroupEntry> entries = geometry_entries;
    for (BindGroupEntry& e : entries)
        if (e.type == BindingType::Texture && e.slot == 3) e = BindGroupEntry::sampled(3, {.texture = depth});
    const Result<gpu::BindGroup> group = device.transient_bind_group(scene_layout, 1, entries);
    const Result<gpu::Pipeline> pipeline = geometry_pipeline(kind, {.cull = gpu::Cull::Front, .family = Family::Decal});
    if (!check(group, "decals") || !check(pipeline, "decals")) return;
    gpu::CommandList& commands = pass.commands;
    commands.set_pipeline(pipeline.value());
    commands.push_constants(frame.view_projection);
    commands.bind_group(1, group.value());
    commands.bind_group(3, light_group);
    commands.set_vertex_buffer(2, instances.buffer, instances.offset);
    const GpuModel& box = *scene->decals.batches[0].first->model;
    commands.set_vertex_buffer(0, box.positions);
    commands.set_vertex_buffer(1, box.rest);
    commands.set_index_buffer(box.indices);
    for (const Batch& batch : scene->decals.batches) {
        const MeshLod& lod = batch.first->part->lods[0];
        commands.bind_group(2, batch.first->material->group);
        commands.draw_indexed({.index_count = lod.index_count,
                               .instance_count = batch.count,
                               .first_index = lod.first_index,
                               .vertex_offset = batch.first->part->vertex_offset,
                               .first_instance = batch.begin});
        ++stats.draw_calls;
        stats.triangles += std::uint64_t{lod.index_count / 3} * batch.count;
    }
}

void SceneRenderer3D::Impl::cull_field(gpu::CommandList& commands, const CullView& view, Field::Target target) {
    if (extractor.field().size() > 0) check(extractor.field().cull(commands, view, target), "culling");
}

void SceneRenderer3D::Impl::draw_field(PassContext& pass, GeometryPass kind, Field::Target target,
                                       const Mat4& view_projection, gpu::BindGroup light_group, Part part) {
    const Field& field = extractor.field();
    gpu::CommandList& commands = pass.commands;
    gpu::Pipeline pipeline;
    for (const Field::Draw& draw : field.draws()) {
        if (part == Part::NoLeaves && (draw.material->mask || draw.material->wind)) continue;
        const bool partly = draw.partly && kind != GeometryPass::Shadow;
        const bool holes = draw.material->mask || partly;
        if ((part == Part::Solid && holes) || (part == Part::Holes && !holes)) continue;
        const Result<gpu::Pipeline> wanted =
            geometry_pipeline(kind, variant_of(*draw.material, draw.mirrored, false, partly, draw.wet));
        if (!check(wanted, "pipeline")) continue;
        if (pipeline != wanted.value()) {
            const bool first = !pipeline;
            pipeline = wanted.value();
            commands.set_pipeline(pipeline);
            if (first) {
                commands.push_constants(view_projection);
                commands.bind_group(1, field_group);
                if (light_group) commands.bind_group(3, light_group);
            }
        }
        commands.bind_group(2, draw.material->group);
        commands.set_vertex_buffer(0, draw.model->positions);
        commands.set_vertex_buffer(1, draw.model->rest);
        commands.set_index_buffer(draw.model->indices);
        for (std::uint32_t lod = 0; lod < draw.lods; ++lod) {
            // The place in the buffer instead of first_instance: not every card has that in indirect draws.
            commands.set_vertex_buffer(2, field.result(target).visible,
                                       std::uint64_t{draw.first_place + lod * draw.room} * sizeof(std::uint32_t));
            commands.draw_indexed_indirect(
                {.arguments = field.result(target).commands,
                 .offset = std::uint64_t{draw.first_command + lod} * sizeof(gpu::DrawIndexedArguments)});
            ++stats.draw_calls;
        }
    }
}

CullView SceneRenderer3D::Impl::shadow_cull(const ShadowMap& map, float texel) const {
    CullView c;
    c.set_planes(map.frustum);
    c.camera = picture_cull.camera;
    c.flags = kCullShadow;
    c.light = map.center;
    c.range = map.range;
    c.shadow_texel = texel * std::min(settings.lod_pixels, 1.0f);
    return c;
}

// Inside of a render pass; the field is culled already.
void SceneRenderer3D::Impl::draw_shadow_map(PassContext& pass, const ShadowMap& map) {
    draw_depth(pass, GeometryPass::Shadow, map.list, Field::kShadow, map.view_projection);
}

// What has no holes comes first: it hides many leaves, whose pixels are expensive to test. The result is the same.
void SceneRenderer3D::Impl::draw_depth(PassContext& pass, GeometryPass kind, const DrawList& list, Field::Target target,
                                       const Mat4& view_projection) {
    const std::span<const Batch> all = list.batches;
    const bool field = extractor.field().size() > 0;
    draw_list(pass, kind, all.first(list.solid), view_projection, {});
    if (field) draw_field(pass, kind, target, view_projection, {}, Part::Solid);
    draw_list(pass, kind, all.subspan(list.solid), view_projection, {});
    if (field) draw_field(pass, kind, target, view_projection, {}, Part::Holes);
}

void SceneRenderer3D::Impl::draw_transparent(PassContext& pass, gpu::BindGroup light_group, gpu::Texture depth,
                                             gpu::Texture sun_shadows, gpu::Texture fog_volume) {
    const std::span<const Batch> things = scene->transparent.batches;
    const auto draw_things = [&](std::size_t from, std::size_t to) {
        if (to > from)
            draw_list(pass, GeometryPass::Lit, things.subspan(from, to - from), frame.view_projection, light_group);
    };
    if (particle_drawing->batches.empty()) return draw_things(0, things.size());

    const Result<gpu::BufferBinding> data = upload(std::span<const ParticleData>(particle_drawing->data));
    if (!check(data, "particles")) return draw_things(0, things.size());
    const std::array entries{BindGroupEntry::constants(0, frame_binding),
                             BindGroupEntry::structured(0, data.value()),
                             BindGroupEntry::sampled(1, {.texture = depth}),
                             BindGroupEntry::sampled(2, {.texture = sun_shadows, .array = true}),
                             BindGroupEntry::sampled(3, {.texture = diffuse_cube}),
                             BindGroupEntry::sampled(4, {.texture = fog_volume}),
                             BindGroupEntry::sampling(0, shadow_sampler),
                             BindGroupEntry::sampling(1, smooth_sampler)};
    const Result<gpu::BindGroup> group = device.transient_bind_group(particle_layout, 1, entries);
    if (!check(group, "particles")) return draw_things(0, things.size());
    std::size_t done = 0;
    for (const ParticleBatch& batch : particle_drawing->batches) {
        std::size_t next = done;
        while (next < things.size() && things[next].distance >= batch.distance)
            ++next;
        draw_things(done, next);
        done = next;

        gpu::Texture picture = resources.white();
        if (!batch.texture.empty()) {
            const AssetHandle<ImageData> handle = assets.load<ImageData>(batch.texture);
            if (resources.image(handle.share(), picture) != Resources::Upload::Done) {
                if (handle.state() != AssetState::Failed) continue;  // not there yet
                picture = resources.missing_picture();
            }
        }
        const std::array picture_entry{BindGroupEntry::sampled(0, {.texture = picture})};
        const Result<gpu::BindGroup> picture_group = device.transient_bind_group(particle_layout, 2, picture_entry);
        if (!check(picture_group, "particles")) continue;
        pass.commands.set_pipeline(particle_pipeline);
        pass.commands.bind_group(1, group.value());
        pass.commands.bind_group(2, picture_group.value());
        ParticlePush push;
        push.first = batch.first;
        push.flags = (batch.blend == ParticleBlend::Additive ? 1u : 0u) | (batch.lit ? 2u : 0u) |
                     (batch.texture.empty() ? 0u : 4u);
        push.softness = batch.softness;
        push.intensity = batch.intensity;
        pass.commands.push_constants(push);
        pass.commands.draw({.vertex_count = batch.count * 6});
        ++stats.draw_calls;
        stats.triangles += std::uint64_t{batch.count} * 2;
        stats.particles += static_cast<int>(batch.count);
    }
    draw_things(done, things.size());
}

void SceneRenderer3D::Impl::draw_lines(PassContext& pass, gpu::Texture target, Format format, Rect area,
                                       const Mat4& view_projection) {
    if (!lines_pipeline.contains(format)) {
        const Result<gpu::Pipeline> made = device.create_graphics_pipeline(
            {.layout = line_layout,
             .shaders = {shaders::lines::lineVertex, shaders::lines::lineFragment},
             .attributes = {{.location = 0, .format = Format::RGB32Float, .offset = offsetof(Line, position)},
                            {.location = 1, .format = Format::RGBA32Float, .offset = offsetof(Line, color)}},
             .vertex_buffers = {{.stride = sizeof(Line)}},
             .topology = gpu::Topology::Lines,
             .cull = gpu::Cull::None,
             .colors = {{.format = format, .blend = gpu::Blend::Alpha}},
             .name = "lines"});
        if (!check(made, "lines")) return;
        lines_pipeline.emplace(format, made.value());
    }
    const Result<gpu::BufferBinding> vertices = upload(std::span<const Line>(lines));
    if (!check(vertices, "lines")) return;
    pass.commands.begin_rendering(
        {.colors = {{.view = {.texture = target, .format = format}, .load = gpu::Load::Keep}}});
    pass.commands.set_viewport(area);
    pass.commands.set_scissor(area);
    pass.commands.set_pipeline(lines_pipeline.at(format));
    pass.commands.push_constants(view_projection);
    pass.commands.set_vertex_buffer(0, vertices.value().buffer, vertices.value().offset);
    pass.commands.draw({.vertex_count = static_cast<std::uint32_t>(lines.size())});
    pass.commands.end_rendering();
}

Result<void> SceneRenderer3D::Impl::prepare_frame(const Registry& registry, const ExtractView& view, float alpha,
                                                  const Environment& environment, bool temporal) {
    FrameConstants f;
    const float exposure = view.exposure;
    f.steady_view_projection = view.view.view_projection();
    f.previous_steady_view_projection = last_view_valid ? previous_view_projection : f.steady_view_projection;
    f.projection = view.view.projection;
    if (temporal) {
        // Each frame looks at another place inside of the pixels.
        // A picture that gets its size from several needs more places.
        const bool upscaling = settings.upscaling == Upscaling3D::Temporal;
        const float smaller = std::min(settings.render_scale, 1.0f);
        const auto places = upscaling ? static_cast<std::uint32_t>(std::lround(16.0f / (smaller * smaller))) : 8u;
        const std::uint32_t step = frame_number % places + 1;
        const float x = (halton(step, 2) - 0.5f) * 2.0f / static_cast<float>(view.width);
        const float y = (halton(step, 3) - 0.5f) * 2.0f / static_cast<float>(view.height);
        jitter = {halton(step, 2) - 0.5f, 0.5f - halton(step, 3)};
        for (int c = 0; c < 4; ++c) {
            f.projection.at(0, c) += x * f.projection.at(3, c);
            f.projection.at(1, c) += y * f.projection.at(3, c);
        }
    }
    f.view = view.view.view;
    f.view_projection = f.projection * f.view;
    f.inverse_view_projection = inverse(f.view_projection).value_or(Mat4{});
    f.camera = with_w(view.view.position, view.orthographic ? 1.0f : 0.0f);
    f.forward = with_w(view.forward, exposure);
    f.size = size4(view.width, view.height);
    f.fog = with_w(linear(environment.fog_color) * (environment.sky_intensity * exposure), environment.fog_density);
    f.fog_start = environment.fog_start;
    f.ambient = with_w(linear(environment.ambient_color) * (environment.ambient_intensity * exposure),
                       static_cast<float>(kSpecularLevels - 1));
    const float far_end = std::max(scene->light_far, 1.0f);
    const float near_end = std::max(0.3f, far_end * 0.002f);
    f.cluster.x = static_cast<float>(kClustersZ) / std::log2(far_end / near_end);
    f.cluster.y = -std::log2(near_end) * f.cluster.x;
    f.cluster.z = static_cast<float>(view.width) / static_cast<float>(kClustersX);
    f.cluster.w = static_cast<float>(view.height) / static_cast<float>(kClustersY);
    f.light_count = static_cast<std::uint32_t>(scene->lights.size());
    f.directional_count = scene->directional_count;
    f.cascade_count = static_cast<std::uint32_t>(scene->cascades.size());
    f.shadow_filter = static_cast<std::uint32_t>(settings.shadow_filter);
    f.number = frame_number;
    f.mip_bias = std::min(std::log2(settings.render_scale), 0.0f) - (temporal ? 0.5f : 0.0f);
    f.sun_shadow_size = static_cast<float>(std::max(settings.shadow_size, 1));
    f.local_shadow_size = static_cast<float>(std::max(settings.local_shadow_size, 1));
    f.near_light = near_flags;
    std::copy(std::begin(scene->directional), std::end(scene->directional), std::begin(f.directional));
    for (std::size_t i = 0; i < scene->cascades.size(); ++i)
        f.cascades[i] = [&] {
            Mat4 to_texture;
            to_texture.at(0, 0) = 0.5f;
            to_texture.at(0, 3) = 0.5f;
            to_texture.at(1, 1) = -0.5f;
            to_texture.at(1, 3) = 0.5f;
            return to_texture * scene->cascades[i].view_projection;
        }();
    f.cascade_texel = {scene->cascade_texel[0], scene->cascade_texel[1], scene->cascade_texel[2],
                       scene->cascade_texel[3]};
    if (Result<void> r = fog.prepare(registry, view, alpha, environment, settings, f); !r) return r;
    f.quick_fog = fog.active() && settings.volumetric_fog == 1 && temporal ? 1 : 0;
    frame = f;

    const auto put = [](gpu::BufferBinding& target, Result<gpu::BufferBinding> made) -> Result<void> {
        if (!made) return Error{made.error()};
        target = made.value();
        return {};
    };
    if (Result<void> r = put(frame_binding, device.transient_constants(frame)); !r) return r;
    FinishConstants finish = finish_of(environment);
    if (environment.auto_exposure) finish.automatic_exposure = kExposureFactor;
    if (Result<void> r = put(finish_binding, device.transient_constants(finish)); !r) return r;
    constexpr float kNoExposure = 1;
    if (Result<void> r = put(exposure_binding, upload(std::span<const float>(&kNoExposure, 1))); !r) return r;
    if (Result<void> r = put(objects_binding, upload(std::span<const ObjectData>(scene->objects))); !r) return r;
    if (Result<void> r = put(skins_binding, upload(std::span<const Vec4>(scene->skin_rows))); !r) return r;
    if (Result<void> r = put(lights_binding, upload(std::span<const LightData>(scene->lights))); !r) return r;
    if (Result<void> r = put(views_binding, upload(std::span<const ShadowViewData>(scene->shadow_views))); !r) return r;
    Result<gpu::TransientData> memory =
        device.transient(std::max<std::uint64_t>(scene->instances.size(), 1) * sizeof(std::uint32_t), 16);
    if (!memory) return Error{memory.error()};
    instances = memory.value();
    if (!scene->instances.empty())
        std::memcpy(instances.bytes.data(), scene->instances.data(), scene->instances.size() * sizeof(std::uint32_t));

    if (Result<void> r = put(weather_binding, device.transient_constants(scene->weather)); !r) return r;
    std::vector<BindGroupEntry> entries{
        BindGroupEntry::constants(0, frame_binding),
        BindGroupEntry::structured(0, objects_binding),
        BindGroupEntry::structured(1, skins_binding),
        BindGroupEntry::constants(1, weather_binding),
        BindGroupEntry::sampled(2, {.texture = scene->cover.empty() ? no_local_shadow : cover_map}),
        BindGroupEntry::sampled(3, {.texture = resources.white()})};
    for (std::uint32_t i = 0; i < 4; ++i) {
        BindGroupEntry e = BindGroupEntry::sampling(0, material_samplers[i]);
        e.element = i;
        entries.push_back(e);
    }
    Result<gpu::BindGroup> group = device.transient_bind_group(scene_layout, 1, entries);
    if (!group) return Error{group.error()};
    geometry_group = group.value();
    geometry_entries = entries;
    if (extractor.field().size() > 0) {
        entries[1] = BindGroupEntry::structured(0, extractor.field().objects());
        group = device.transient_bind_group(scene_layout, 1, entries);
        if (!group) return Error{group.error()};
        field_group = group.value();
        CullView c;
        c.set_planes(Frustum::from_matrix(view.view.view_projection()));
        c.camera = view.view.position;
        c.pixels = 0.5f * static_cast<float>(view.height) * std::abs(view.view.projection.at(1, 1));
        c.lod_pixels = settings.lod_pixels;
        c.min_pixels = settings.min_pixels;
        c.near_plane = view.near_plane;
        c.flags = view.orthographic ? kCullOrthographic : 0;
        picture_cull = c;
    }
    return {};
}

// --- a frame -------------------------------------------------------------------------

Result<void> SceneRenderer3D::Impl::draw(const Registry& registry, const View3D& view, float alpha,
                                         const SceneTarget3D& target) {
    const gpu::TextureDesc* target_desc = device.describe(target.texture);
    if (!target_desc) return Error{"the target does not exist"};
    const Format target_format = target_desc->format;
    Rect area = target.area;
    if (area.empty()) area = {0, 0, static_cast<float>(target_desc->width), static_cast<float>(target_desc->height)};
    const int out_width = std::max(1, static_cast<int>(std::lround(area.w)));
    const int out_height = std::max(1, static_cast<int>(std::lround(area.h)));
    const int width = std::max(1, static_cast<int>(std::lround(area.w * settings.render_scale)));
    const int height = std::max(1, static_cast<int>(std::lround(area.h * settings.render_scale)));
    const bool temporal = settings.anti_aliasing == AntiAliasing3D::Temporal;
    const bool upscaling = temporal && settings.upscaling == Upscaling3D::Temporal;
    // Everything after temporal anti-aliasing works at this size.
    const int full_width = upscaling ? out_width : width, full_height = upscaling ? out_height : height;
    const float shutter = settings.motion_blur ? view.motion_blur : 0.0f;
    const bool focusing = settings.depth_of_field > 0 && view.focus_distance > 0.0f;

    gpu::CommandList& commands = target.commands;
    ++frame_number;
    resources.begin_frame(frame_number, scene_start);
    const bool scene_was_start = std::exchange(scene_start, false);
    if (Result<void> r = make_samplers(); !r) return r;
    if (Result<void> r = prepare_shadow_maps(); !r) return r;
    ExtractView extract_view = make_view(view, width, height);
    // A cut to another place. Nobody turns by 30 degrees or moves by 4 metres from one picture to the next, and nothing of
    // the last pictures is of use then.
    const bool cut = last_view_valid &&
                     (dot(extract_view.forward, last_forward) < 0.866f || length(view.position - last_position) > 4.0f);
    last_position = view.position;
    last_forward = extract_view.forward;
    if (cut) {
        fog.forget();
        near_light.forget();
        reflections.forget();
        if (upscaling) history_valid = false;
        if (upscaling || shutter > 0.0f) last_view_valid = false;
    }
    scene = &extractor.extract(registry, extract_view, alpha, settings);
    water.collect(registry, extract_view, alpha, extractor.seconds(alpha), settings.reflections);
    if (!cover_map && !scene->cover.empty()) {
        const int size = scene->cover[0].size;
        Result<gpu::Texture> made =
            device.create_texture({.format = kDepth,
                                   .width = size,
                                   .height = size,
                                   .usage = TextureUsage::ShaderRead | TextureUsage::DepthTarget,
                                   .name = "cover from above"});
        if (!made) return Error{made.error()};
        cover_map = made.value();
        cover_map_new = true;
    }
    stats = scene->stats;
    particle_drawing = &particles.collect(registry, view, extract_view.forward, alpha, settings.max_particles, jobs);
    tell_limits();
    const Environment& environment = scene->environment;

    // The sky, and whether its light must be calculated again.
    SkyConstants sky;
    const float intensity = environment.sky_intensity;
    sky.zenith = with_w(linear(environment.sky_color) * intensity, 1);
    sky.horizon = with_w(linear(environment.horizon_color) * intensity, 1);
    sky.ground = with_w(linear(environment.ground_color) * intensity, 1);
    sky.kind = environment.sky == SkyKind::Color ? 0u : 1u;
    sky.turn = to_radians(environment.sky_rotation);
    sky.intensity = intensity;
    sky_texture = resources.white();
    if (environment.sky == SkyKind::Texture && !environment.sky_texture.empty()) {
        const AssetHandle<ImageData> handle = assets.load<ImageData>(environment.sky_texture);
        gpu::Texture picture;
        if (resources.image(handle.share(), picture) == Resources::Upload::Done) {  // the gradient until it is there
            sky_texture = picture;
            sky.kind = 2;
            sky.texels = static_cast<float>(device.describe(picture)->width) / (2.0f * kPi);
        } else if (handle.state() == AssetState::Failed) {
            sky.zenith = {1, 0, 1, 1};
            sky.kind = 0;
        }
    }
    if (environment.clouds > 0.0f) {
        sky.cloud_light = with_w(linear(environment.cloud_color) * intensity, environment.clouds);
        sky.cloud_shade = {environment.cloud_darkness, 1000.0f / std::max(environment.cloud_size, 1.0f), 0, 0};
    }
    bool new_sky = !sky_drawn || !(*sky_drawn == sky) || sky_drawn_texture != sky_texture;
    if (new_sky && sky_drawn && sky_drawn_texture == sky_texture && !scene_was_start) {
        // Clouds that come up slowly change the light in every picture. Every eighth is enough.
        SkyConstants without = sky;
        without.cloud_light = sky_drawn->cloud_light;
        without.cloud_shade = sky_drawn->cloud_shade;
        if (without == *sky_drawn && frame_number - sky_frame < 8) new_sky = false;
    }
    const SkyConstants light_sky = sky;  // the light does not change while they only move
    if (environment.clouds > 0.0f) {
        const float per_metre = 1.0f / std::max(environment.cloud_size, 1.0f);
        sky.cloud_drift = {-cloud_way.x * per_metre, -cloud_way.z * per_metre};
    }

    if (temporal) {
        if (Result<void> r = resize_history(full_width, full_height); !r) return r;
    } else {
        history_valid = false;
    }
    if (Result<void> r = resize_depths(upscaling ? width : 0, upscaling ? height : 0); !r) return r;
    // What the scene asks for and the settings allow.
    const bool reflecting = environment.reflections > 0.0f && settings.reflections > 0;
    // Without its setting, `bounce_light` still gives the better ambient occlusion.
    const bool opening = environment.bounce_light > 0.0f && (settings.bounce_light || settings.ambient_occlusion);
    const bool bouncing = opening && settings.bounce_light;
    const bool contact = environment.contact_shadows > 0.0f && settings.contact_shadows &&
                         scene->directional_count > 0 && scene->directional[0].direction.w > 0.0f;
    near_flags = (settings.ambient_occlusion || opening ? kNearOcclusion : 0u) | (contact ? kNearSun : 0u) |
                 (opening ? kNearOpen : 0u) | (bouncing ? kNearGlow : 0u);
    if (reflecting) make_surface_pipelines();
    if (Result<void> r = prepare_frame(registry, extract_view, alpha, environment, temporal); !r) return r;
    Result<gpu::BufferBinding> sky_constants = device.transient_constants(sky);
    if (!sky_constants) return Error{sky_constants.error()};
    sky_binding = sky_constants.value();
    if (keep_lit && (!lit || lit_width != width || lit_height != height)) {
        if (lit) device.destroy(lit);
        lit = {};
        Result<gpu::Texture> made = make_target(kPicture, width, height, "kept picture", TextureUsage::ShaderWrite);
        if (!made) return Error{made.error()};
        lit = made.value();
        lit_width = width;
        lit_height = height;
    }

    commands.begin_label("3D");

    RenderGraph graph;
    const auto picture = [&](Format format, int w, int h, const char* name) {
        return graph.create({.format = format, .width = w, .height = h, .name = name});
    };
    const GraphTexture screen = graph.import("target", target.texture);
    const GraphTexture table_id = graph.import("reflection table", table, !prepared);
    const GraphTexture specular_id = graph.import("reflected sky", specular_cube, !sky_drawn);
    const GraphTexture diffuse_id = graph.import("diffuse sky", diffuse_cube, !sky_drawn);
    const GraphBuffer clusters_id = graph.import("light grid", clusters, true);

    // Things that are made once.
    GraphTexture sun_id = graph.import("no sun shadow", no_sun_shadow, !prepared);
    GraphTexture local_id = graph.import("no local shadow", no_local_shadow, !prepared);
    if (!prepared) {
        graph.add_pass("reflection table").write(table_id, State::ShaderWriteCompute).run([&](PassContext& pass) {
            const std::array entries{BindGroupEntry::storage(0, gpu::TextureView{.texture = table})};
            const Result<gpu::BindGroup> group = device.transient_bind_group(sky_layout, 2, entries);
            if (!check(group, "reflection table")) return;
            pass.commands.set_pipeline(table_pipeline);
            pass.commands.bind_group(2, group.value());
            pass.commands.push_constants(SkyLevelPush{});
            pass.commands.dispatch({kTableSize / 8, kTableSize / 8, 1});
        });
        graph.add_pass("empty shadows")
            .write(sun_id, State::DepthWrite)
            .write(local_id, State::DepthWrite)
            .run([&](PassContext& pass) {
                for (const gpu::TextureView v : {gpu::TextureView{.texture = no_sun_shadow, .layer = 0},
                                                 gpu::TextureView{.texture = no_sun_shadow, .layer = 1},
                                                 gpu::TextureView{.texture = no_local_shadow}}) {
                    pass.commands.begin_rendering({.depth = {.view = v}});
                    pass.commands.end_rendering();
                }
            });
    }
    if (new_sky) {
        graph.add_pass("light of the sky")
            .write(specular_id, State::ShaderWriteCompute)
            .write(diffuse_id, State::ShaderWriteCompute)
            .run([&](PassContext& pass) {
                const auto make = [&](gpu::Pipeline pipeline, gpu::Texture cube, int mip, int size, float roughness) {
                    const std::array entries{
                        BindGroupEntry::constants(0, sky_binding), BindGroupEntry::sampled(0, {.texture = sky_texture}),
                        BindGroupEntry::sampling(0, sky_sampler),
                        BindGroupEntry::storage(0, gpu::TextureView{.texture = cube, .mip = mip, .array = true})};
                    const Result<gpu::BindGroup> group = device.transient_bind_group(sky_layout, 1, entries);
                    if (!check(group, "light of the sky")) return;
                    pass.commands.set_pipeline(pipeline);
                    pass.commands.bind_group(1, group.value());
                    pass.commands.push_constants(
                        SkyLevelPush{.roughness = roughness, .size = static_cast<std::uint32_t>(size)});
                    const auto groups = static_cast<std::uint32_t>((size + 7) / 8);
                    pass.commands.dispatch({groups, groups, 6});
                };
                for (int mip = 0; mip < kSpecularLevels; ++mip)
                    make(specular_pipeline, specular_cube, mip, kSpecularSize >> mip,
                         static_cast<float>(mip) / static_cast<float>(kSpecularLevels - 1));
                make(diffuse_pipeline, diffuse_cube, 0, kDiffuseSize, 0);
            });
    }

    // Shadow maps, as far as they changed.
    const auto changed = [](const ShadowMap& map) { return !map.unchanged; };
    if (!scene->cascades.empty()) {
        sun_id = graph.import("shadows of the sun", sun_map, sun_map_new);
        if (std::ranges::any_of(scene->cascades, changed)) {
            using Still = ShadowMap::Still;
            const auto draws_still = [](const ShadowMap& map) { return map.still == Still::Draw; };
            const auto keeps_still = [](const ShadowMap& map) { return map.still != Still::Off; };
            if (std::ranges::any_of(scene->cascades, keeps_still)) {
                const GraphTexture still_id = graph.import("shadows of still things", still_map, still_map_new);
                if (std::ranges::any_of(scene->cascades, draws_still)) {
                    graph.add_pass("shadows of still things")
                        .write(still_id, State::DepthWrite)
                        .run([&, draws_still](PassContext& pass) {
                            for (std::size_t i = 0; i < scene->cascades.size(); ++i) {
                                const ShadowMap& map = scene->cascades[i];
                                if (!draws_still(map)) continue;
                                cull_field(pass.commands, shadow_cull(map, scene->cascade_texel[i]), Field::kShadow);
                                pass.commands.begin_rendering(
                                    {.depth = {.view = {.texture = still_map, .layer = static_cast<int>(i)}}});
                                draw_shadow_map(pass, map);
                                pass.commands.end_rendering();
                            }
                        });
                    still_map_new = false;
                }
                graph.add_pass("copy still shadows")
                    .read(still_id, State::CopySource)
                    .write(sun_id, State::CopyDestination)
                    .run([&, keeps_still](PassContext& pass) {
                        for (std::size_t i = 0; i < scene->cascades.size(); ++i) {
                            const gpu::TextureRegion layer{.layer = static_cast<int>(i)};
                            if (keeps_still(scene->cascades[i]))
                                pass.commands.copy_texture(sun_map, layer, still_map, layer);
                        }
                    });
            }
            graph.add_pass("shadows of the sun").write(sun_id, State::DepthWrite).run([&](PassContext& pass) {
                for (std::size_t i = 0; i < scene->cascades.size(); ++i) {
                    const ShadowMap& map = scene->cascades[i];
                    if (map.unchanged) continue;
                    const bool kept = map.still != Still::Off;
                    if (kept && map.moving.batches.empty()) continue;
                    if (!kept) cull_field(pass.commands, shadow_cull(map, scene->cascade_texel[i]), Field::kShadow);
                    pass.commands.begin_rendering({.depth = {.view = {.texture = sun_map, .layer = static_cast<int>(i)},
                                                             .load = kept ? gpu::Load::Keep : gpu::Load::Clear}});
                    if (!kept) draw_shadow_map(pass, map);
                    draw_list(pass, GeometryPass::Shadow, map.moving.batches, map.view_projection, {});
                    pass.commands.end_rendering();
                }
            });
        }
    }
    GraphTexture cover_id;
    if (!scene->cover.empty()) {
        cover_id = graph.import("cover from above", cover_map, cover_map_new);
        if (changed(scene->cover[0])) {
            graph.add_pass("cover from above").write(cover_id, State::DepthWrite).run([&](PassContext& pass) {
                const ShadowMap& map = scene->cover[0];
                cull_field(pass.commands, shadow_cull(map, scene->weather.cover_shape.y), Field::kShadow);
                pass.commands.begin_rendering({.depth = {.view = {.texture = cover_map}}});
                draw_list(pass, GeometryPass::Shadow, map.list.batches, map.view_projection, {});
                if (extractor.field().size() > 0)
                    draw_field(pass, GeometryPass::Shadow, Field::kShadow, map.view_projection, {}, Part::NoLeaves);
                pass.commands.end_rendering();
            });
        }
    }
    if (!scene->local_shadows.empty()) {
        local_id = graph.import("shadows of lights", local_map, local_map_new);
        if (std::ranges::any_of(scene->local_shadows, changed)) {
            graph.add_pass("shadows of lights").write(local_id, State::DepthWrite).run([&](PassContext& pass) {
                gpu::Load load = local_map_new ? gpu::Load::Clear : gpu::Load::Keep;
                for (std::size_t i = 0; i < scene->local_shadows.size(); ++i) {
                    const ShadowMap& map = scene->local_shadows[i];
                    if (map.unchanged) continue;
                    // Fine enough for things that are 1 metre away from the light.
                    cull_field(pass.commands, shadow_cull(map, scene->shadow_views[i].texel), Field::kShadow);
                    pass.commands.begin_rendering({.depth = {.view = {.texture = local_map}, .load = load}});
                    load = gpu::Load::Keep;
                    const Rect tile{static_cast<float>(map.x), static_cast<float>(map.y), static_cast<float>(map.size),
                                    static_cast<float>(map.size)};
                    pass.commands.set_viewport(tile);
                    pass.commands.set_scissor(tile);
                    pass.commands.set_pipeline(clear_pipeline);
                    pass.commands.draw({.vertex_count = 3});
                    draw_shadow_map(pass, map);
                    pass.commands.end_rendering();
                }
            });
        }
    }

    // Depth first, so that each pixel is lit only once.
    const GraphTexture depth_id =
        upscaling ? graph.import("depth", depths[frame_number & 1], true) : picture(kDepth, width, height, "depth");
    GraphTexture motion_id;
    {
        auto pass = graph.add_pass("depth");
        pass.write(depth_id, State::DepthWrite);
        if (temporal || shutter > 0.0f) {
            motion_id = picture(kMotion, width, height, "motion");
            pass.write(motion_id, State::ColorTarget);
        }
        pass.run([&, depth_id, motion_id](PassContext& p) {
            gpu::RenderPass targets{.depth = {.view = p.view(depth_id)}};
            if (motion_id) targets.colors = {{.view = p.view(motion_id), .clear = {0, 0, 0, 0}}};
            cull_field(p.commands, picture_cull, Field::kPicture);
            p.commands.begin_rendering(targets);
            draw_depth(p, motion_id ? GeometryPass::Motion : GeometryPass::Depth, scene->solid_depth, Field::kPicture,
                       frame.view_projection);
            p.commands.end_rendering();
        });
    }

    if (!scene->lights.empty()) {
        graph.add_pass("light grid").write(clusters_id, State::ShaderWriteCompute).run([&](PassContext& pass) {
            const std::array entries{BindGroupEntry::constants(0, frame_binding),
                                     BindGroupEntry::structured(0, lights_binding),
                                     BindGroupEntry::storage(0, gpu::BufferBinding{clusters, 0, 0, 4})};
            const Result<gpu::BindGroup> group = device.transient_bind_group(grid_layout, 1, entries);
            if (!check(group, "light grid")) return;
            pass.commands.set_pipeline(grid_pipeline);
            pass.commands.bind_group(1, group.value());
            pass.commands.dispatch({(kClustersX + 3) / 4, (kClustersY + 3) / 4, (kClustersZ + 3) / 4});
        });
        if (!said_overflow && overflow_frame == 0 && scene->lights.size() > kClusterLights) {
            overflow_frame = device.frame_number();
            graph.add_pass("light grid check").read(clusters_id, State::CopySource).keep().run([&](PassContext& pass) {
                const std::uint64_t place = std::uint64_t{kClustersX} * kClustersY * kClustersZ * (kClusterLights + 1);
                pass.commands.copy_buffer(overflow_copy, 0, clusters, place * 4, 4);
            });
        }
    }

    GraphTexture occlusion_id;
    GraphTexture raw_occlusion_id;  // for `near_light`, which brings it to full size itself
    if (settings.ambient_occlusion && !opening) {
        const int half_width = (width + 1) / 2, half_height = (height + 1) / 2;
        const GraphTexture raw_id = picture(Format::RG16Float, half_width, half_height, "raw occlusion");
        if (contact) {
            raw_occlusion_id = raw_id;
        } else {
            occlusion_id = picture(Format::R8Unorm, width, height, "occlusion");
        }
        const OcclusionPush push{
            .radius = settings.ambient_occlusion_radius, .directions = 2, .steps = 4, .moving = temporal ? 1u : 0u};
        const auto run = [&, push](PassContext& pass, gpu::Pipeline pipeline, gpu::Texture depth, gpu::Texture raw,
                                   gpu::Texture raw_out, gpu::Texture smooth_out, int w, int h) {
            const std::array entries{BindGroupEntry::constants(0, frame_binding),
                                     BindGroupEntry::sampled(0, {.texture = depth}),
                                     BindGroupEntry::sampled(1, {.texture = raw}),
                                     BindGroupEntry::storage(0, gpu::TextureView{.texture = raw_out}),
                                     BindGroupEntry::storage(1, gpu::TextureView{.texture = smooth_out})};
            const Result<gpu::BindGroup> group = device.transient_bind_group(occlusion_layout, 1, entries);
            if (!check(group, "occlusion")) return;
            pass.commands.set_pipeline(pipeline);
            pass.commands.bind_group(1, group.value());
            pass.commands.push_constants(push);
            pass.commands.dispatch(
                {static_cast<std::uint32_t>((w + 7) / 8), static_cast<std::uint32_t>((h + 7) / 8), 1});
        };
        // Both shaders share a layout, so each pass gives the textures that it does not use as well.
        graph.add_pass("occlusion")
            .read(depth_id, State::ShaderReadCompute)
            .write(raw_id, State::ShaderWriteCompute)
            .run([=, this](PassContext& pass) {
                run(pass, occlusion_pipeline, pass.texture(depth_id), resources.white(), pass.texture(raw_id),
                    pass.texture(raw_id), half_width, half_height);
            });
        if (occlusion_id) {
            graph.add_pass("smooth occlusion")
                .read(depth_id, State::ShaderReadCompute)
                .read(raw_id, State::ShaderReadCompute)
                .write(occlusion_id, State::ShaderWriteCompute)
                .run([=, this](PassContext& pass) {
                    run(pass, smooth_pipeline, pass.texture(depth_id), pass.texture(raw_id), pass.texture(occlusion_id),
                        pass.texture(occlusion_id), width, height);
                });
        }
    }
    GraphTexture last_id, glow_id;  // the last picture, before anything is done to its colours
    if (history_valid) last_id = graph.import("last picture", history[1 - (frame_number & 1)]);
    if (opening || contact) {
        const NearLight::Outputs out =
            near_light.add_passes(graph, {.frame = frame_binding,
                                          .depth = depth_id,
                                          .motion = motion_id,
                                          .occlusion = raw_occlusion_id,
                                          .last = bouncing ? last_id : GraphTexture{},
                                          .white = resources.white(),
                                          .width = width,
                                          .height = height,
                                          .open = opening,
                                          .bounce = bouncing ? environment.bounce_light : 0.0f,
                                          .contact = contact ? environment.contact_shadows : 0.0f,
                                          .exposure = extract_view.exposure / std::max(history_exposure, 1e-30f)});
        occlusion_id = out.shade;
        glow_id = out.glow;
    }

    // What everything that is lit needs. Things that are not there in this picture are replaced by empty textures.
    struct LightInputs {
        GraphTexture sun, local, shade, glow, fog, clouds;
    };
    const auto light_group = [&](PassContext& p, gpu::PipelineLayout layout, const LightInputs& in) {
        const auto or_white = [&](GraphTexture t) { return t ? p.texture(t) : resources.white(); };
        const std::array entries{BindGroupEntry::structured(0, lights_binding),
                                 BindGroupEntry::structured(1, {.buffer = clusters, .stride = 4}),
                                 BindGroupEntry::structured(2, views_binding),
                                 BindGroupEntry::sampled(3, {.texture = p.texture(in.sun), .array = true}),
                                 BindGroupEntry::sampled(4, {.texture = p.texture(in.local)}),
                                 BindGroupEntry::sampled(5, {.texture = or_white(in.shade)}),
                                 BindGroupEntry::sampled(6, {.texture = specular_cube}),
                                 BindGroupEntry::sampled(7, {.texture = diffuse_cube}),
                                 BindGroupEntry::sampled(8, {.texture = table}),
                                 BindGroupEntry::sampled(9, {.texture = sky_texture}),
                                 BindGroupEntry::sampled(10, {.texture = or_white(in.glow)}),
                                 BindGroupEntry::sampled(11, {.texture = in.fog ? p.texture(in.fog) : no_fog}),
                                 BindGroupEntry::sampled(12, {.texture = or_white(in.clouds)}),
                                 BindGroupEntry::constants(0, sky_binding),
                                 BindGroupEntry::sampling(0, shadow_sampler),
                                 BindGroupEntry::sampling(1, smooth_sampler),
                                 BindGroupEntry::sampling(2, sky_sampler),
                                 BindGroupEntry::sampling(3, cloud_sampler)};
        return device.transient_bind_group(layout, 3, entries);
    };

    GraphTexture fog_id;
    if (fog.active()) {
        VolumetricFog::Inputs inputs{.frame = frame_binding,
                                     .textures = {sun_id, local_id},
                                     .buffers = {},
                                     .nothing = no_fog,
                                     .light_group = {}};
        if (!scene->lights.empty()) inputs.buffers.push_back(clusters_id);
        const LightInputs in{sun_id, local_id, {}, {}, {}, {}};
        inputs.light_group = [&, in](PassContext& p, gpu::PipelineLayout layout) { return light_group(p, layout, in); };
        fog_id = fog.add_passes(graph, inputs);
    }

    // The lit picture: what is solid, and the sky.
    GraphTexture clouds_id;
    if (environment.clouds > 0.0f) clouds_id = clouds.add_pass(graph);
    const LightInputs light_inputs{sun_id, local_id, occlusion_id, glow_id, fog_id, clouds_id};
    const auto read_light = [&](RenderGraph::PassBuilder& pass) {
        for (const GraphTexture t :
             {sun_id, local_id, cover_id, table_id, specular_id, diffuse_id, occlusion_id, glow_id, fog_id, clouds_id})
            if (t) pass.read(t, State::ShaderReadGraphics);
        if (!scene->lights.empty()) pass.read(clusters_id, State::ShaderReadGraphics);
    };
    const bool transparent = !scene->transparent.batches.empty() || !particle_drawing->batches.empty();
    const bool split = reflecting || water.visible();  // otherwise one pass draws both
    const auto draw_on_top = [&, depth_id, sun_id, fog_id](PassContext& p, gpu::BindGroup group) {
        draw_transparent(p, group, p.texture(depth_id), p.texture(sun_id), fog_id ? p.texture(fog_id) : no_fog);
    };
    const GraphTexture lit_id =
        keep_lit ? graph.import("kept picture", lit, true) : picture(kPicture, width, height, "lit");
    GraphTexture surface_id;
    {
        auto pass = graph.add_pass("scene");
        pass.write(lit_id, State::ColorTarget).read(depth_id, State::DepthRead);
        if (reflecting) {
            surface_id = picture(kSurface, width, height, "surface");
            pass.write(surface_id, State::ColorTarget);
        }
        read_light(pass);
        pass.run([&, lit_id, surface_id, depth_id, light_inputs](PassContext& p) {
            const Result<gpu::BindGroup> group = light_group(p, scene_layout, light_inputs);
            if (!check(group, "scene")) return;
            const GeometryPass kind = surface_id ? GeometryPass::LitSurface : GeometryPass::Lit;
            gpu::RenderPass targets{.colors = {{.view = p.view(lit_id)}},
                                    .depth = {.view = p.view(depth_id), .load = gpu::Load::Keep, .read_only = true}};
            if (surface_id) targets.colors.push_back({.view = p.view(surface_id), .clear = {0, 0, 1, 0}});
            p.commands.begin_rendering(targets);
            draw_list(p, kind, scene->solid.batches, frame.view_projection, group.value());
            if (extractor.field().size() > 0)
                draw_field(p, kind, Field::kPicture, frame.view_projection, group.value());
            draw_decals(p, kind, group.value(), p.texture(depth_id));
            p.commands.set_pipeline(surface_id ? sky_surface_pipeline : sky_pipeline);
            p.commands.push_constants(frame.view_projection);
            p.commands.bind_group(1, geometry_group);
            p.commands.bind_group(3, group.value());
            p.commands.draw({.vertex_count = 3});
            if (transparent && !split) draw_on_top(p, group.value());
            p.commands.end_rendering();
        });
    }
    if (reflecting) {
        reflections.add_passes(graph, {.frame = frame_binding,
                                       .depth = depth_id,
                                       .surface = surface_id,
                                       .lit = lit_id,
                                       .motion = motion_id,
                                       .specular = specular_id,
                                       .cube = specular_cube,
                                       .white = resources.white(),
                                       .width = width,
                                       .height = height,
                                       .quality = settings.reflections,
                                       .strength = environment.reflections,
                                       .history = history_valid});
    }
    if (water.visible()) {
        WaterDrawing::Inputs inputs{.frame = frame_binding,
                                    .weather = weather_binding,
                                    .lit = lit_id,
                                    .depth = depth_id,
                                    .motion = motion_id,
                                    .textures = {sun_id, local_id, specular_id, diffuse_id, table_id},
                                    .buffers = {},
                                    .light_group = {},
                                    .width = width,
                                    .height = height};
        if (fog_id) inputs.textures.push_back(fog_id);
        if (clouds_id) inputs.textures.push_back(clouds_id);
        if (!scene->lights.empty()) inputs.buffers.push_back(clusters_id);
        // What is close to a pixel was found for the ground below, not for the water.
        const LightInputs in{sun_id, local_id, {}, {}, fog_id, clouds_id};
        inputs.light_group = [&, in](PassContext& p, gpu::PipelineLayout layout) { return light_group(p, layout, in); };
        water.add_passes(graph, inputs);
        stats.draw_calls += water.draw_calls();
        stats.triangles += water.triangles();
    }
    if (transparent && split) {
        auto pass = graph.add_pass("transparent");
        pass.write(lit_id, State::ColorTarget).read(depth_id, State::DepthRead);
        read_light(pass);
        pass.run([&, lit_id, depth_id, light_inputs](PassContext& p) {
            const Result<gpu::BindGroup> group = light_group(p, scene_layout, light_inputs);
            if (!check(group, "transparent")) return;
            p.commands.begin_rendering(
                {.colors = {{.view = p.view(lit_id), .load = gpu::Load::Keep}},
                 .depth = {.view = p.view(depth_id), .load = gpu::Load::Keep, .read_only = true}});
            draw_on_top(p, group.value());
            p.commands.end_rendering();
        });
    }
    GraphTexture current = lit_id;

    PostPush base;
    base.size = base.source = size4(width, height);
    if (temporal) {
        const std::size_t now = frame_number & 1;
        const GraphTexture old_id = last_id;
        const GraphTexture new_id = graph.import("this picture", history[now], true);
        PostPush push = base;
        push.size = size4(full_width, full_height);
        push.first = history_valid ? 0 : 1;
        push.history_scale = extract_view.exposure / std::max(history_exposure, 1e-30f);
        push.jitter = jitter;
        const bool knows_depth = upscaling && history_valid && depths_valid;
        GraphTexture last_depth_id;
        if (knows_depth) last_depth_id = graph.import("last depth", depths[1 - now]);
        push.knows_depth = knows_depth ? 1 : 0;
        auto pass = graph.add_pass(upscaling ? "temporal upscaling" : "temporal anti-aliasing");
        pass.read(lit_id, State::ShaderReadGraphics)
            .read(motion_id, State::ShaderReadGraphics)
            .read(depth_id, State::ShaderReadGraphics)
            .write(new_id, State::ColorTarget);
        const bool valid = history_valid;
        if (valid) pass.read(old_id, State::ShaderReadGraphics);
        if (knows_depth) pass.read(last_depth_id, State::ShaderReadGraphics);
        pass.run([=, this](PassContext& p) {
            fullscreen(p, upscaling ? shaders::post::upscaleFragment : shaders::post::temporalFragment,
                       upscaling ? kUpscale : kTemporal, push, p.texture(new_id), kPicture,
                       {0, 0, push.size.x, push.size.y}, gpu::Load::Clear, p.texture(lit_id),
                       valid ? p.texture(old_id) : gpu::Texture{}, p.texture(motion_id), p.texture(depth_id),
                       knows_depth ? p.texture(last_depth_id) : gpu::Texture{});
        });
        current = new_id;
    }

    CameraEffects::Inputs seen{.frame = frame_binding,
                               .picture = current,
                               .depth = depth_id,
                               .motion = motion_id,
                               .white = resources.white(),
                               .width = full_width,
                               .height = full_height};
    if (focusing) {
        const float lens = CameraEffects::lens_radius(view.focus_distance, view.f_stop, frame.projection.at(1, 1));
        current = seen.picture = camera.add_focus(graph, seen, view.focus_distance, lens, settings.depth_of_field);
    }
    if (shutter > 0.0f && last_view_valid)
        current = seen.picture = camera.add_motion_blur(graph, seen, shutter, !extract_view.orthographic);
    GraphBuffer exposure_id;
    if (environment.auto_exposure) {
        exposure_id = camera.add_exposure(graph, seen,
                                          {.low = environment.auto_exposure_min,
                                           .high = environment.auto_exposure_max,
                                           .speed = environment.auto_exposure_speed,
                                           .seconds = seconds});
        exposure_binding = {camera.exposure_buffer(), 0, 0, 4};
    } else {
        camera.forget();
    }

    GraphTexture bloom_id;
    if (settings.bloom > 0.0f) {
        struct Step {
            GraphTexture id;
            int width, height;
        };
        std::vector<Step> down{{current, full_width, full_height}};
        for (int i = 0; i < kBloomSteps; ++i) {
            const Step from = down.back();
            const Step to{{}, std::max(1, from.width / 2), std::max(1, from.height / 2)};
            if (to.width < 2 || to.height < 2) break;
            down.push_back({picture(kBloom, to.width, to.height, "bloom"), to.width, to.height});
            const GraphTexture to_id = down.back().id;
            PostPush push;
            push.size = size4(to.width, to.height);
            push.source = size4(from.width, from.height);
            push.first = i == 0 ? 1 : 0;
            graph.add_pass("bloom down")
                .read(from.id, State::ShaderReadGraphics)
                .write(to_id, State::ColorTarget)
                .run([=, this](PassContext& p) {
                    fullscreen(p, shaders::post::bloomDownFragment, kBloomDown, push, p.texture(to_id), kBloom,
                               {0, 0, push.size.x, push.size.y}, gpu::Load::Clear, p.texture(from.id));
                });
        }
        if (down.size() > 1) bloom_id = down.back().id;
        for (std::size_t i = down.size() - 1; i-- > 1;) {
            const Step same = down[i], smaller = down[i + 1];
            const GraphTexture from_id = bloom_id;
            const GraphTexture to_id = picture(kBloom, same.width, same.height, "bloom");
            PostPush push;
            push.size = size4(same.width, same.height);
            push.source = size4(smaller.width, smaller.height);
            push.strength = 0.7f;  // how wide it is
            graph.add_pass("bloom up")
                .read(from_id, State::ShaderReadGraphics)
                .read(same.id, State::ShaderReadGraphics)
                .write(to_id, State::ColorTarget)
                .run([=, this](PassContext& p) {
                    fullscreen(p, shaders::post::bloomUpFragment, kBloomUp, push, p.texture(to_id), kBloom,
                               {0, 0, push.size.x, push.size.y}, gpu::Load::Clear, p.texture(from_id),
                               p.texture(same.id));
                });
            bloom_id = to_id;
        }
    }

    // To the target.
    PostPush show;
    show.size = size4(out_width, out_height);
    show.source = size4(full_width, full_height);
    show.strength = bloom_id ? settings.bloom : 0.0f;
    show.tone_mapping = environment.tone_mapping == ToneMapping::None   ? 0u
                        : environment.tone_mapping == ToneMapping::Aces ? 1u
                                                                        : 2u;
    show.sharpen = (temporal ? 0.5f : settings.render_scale < 1.0f ? 0.3f : 0.0f) * settings.sharpness;
    show.offset = {area.x, area.y};
    // The shader writes encoded colours, so a target with sRGB conversion is written as if it had none.
    const Format plain = target_format == Format::RGBA8Srgb   ? Format::RGBA8Unorm
                         : target_format == Format::BGRA8Srgb ? Format::BGRA8Unorm
                                                              : target_format;
    if (settings.anti_aliasing == AntiAliasing3D::Fast) {
        const GraphTexture encoded_id = picture(Format::RGBA8Unorm, out_width, out_height, "finished picture");
        auto pass = graph.add_pass("tone mapping");
        pass.read(current, State::ShaderReadGraphics).write(encoded_id, State::ColorTarget);
        if (exposure_id) pass.read(exposure_id, State::ShaderReadGraphics);
        if (bloom_id) pass.read(bloom_id, State::ShaderReadGraphics);
        pass.run([=, this](PassContext& p) {
            fullscreen(p, shaders::post::encodeFragment, kEncode, show, p.texture(encoded_id), Format::RGBA8Unorm,
                       {0, 0, show.size.x, show.size.y}, gpu::Load::Clear, p.texture(current),
                       bloom_id ? p.texture(bloom_id) : gpu::Texture{});
        });
        PostPush edges = show;
        edges.source = show.size;
        graph.add_pass("smooth edges")
            .read(encoded_id, State::ShaderReadGraphics)
            .write(screen, State::ColorTarget)
            .run([=, this](PassContext& p) {
                fullscreen(p, shaders::post::smoothEdgesFragment, kSmoothEdges, edges, p.texture(screen), plain, area,
                           gpu::Load::Keep, p.texture(encoded_id));
            });
    } else {
        auto pass = graph.add_pass("tone mapping");
        pass.read(current, State::ShaderReadGraphics).write(screen, State::ColorTarget);
        if (exposure_id) pass.read(exposure_id, State::ShaderReadGraphics);
        if (bloom_id) pass.read(bloom_id, State::ShaderReadGraphics);
        pass.run([=, this](PassContext& p) {
            fullscreen(p, shaders::post::showFragment, kShow, show, p.texture(screen), plain, area, gpu::Load::Keep,
                       p.texture(current), bloom_id ? p.texture(bloom_id) : gpu::Texture{});
        });
    }
    if (!lines.empty()) {
        graph.add_pass("lines").write(screen, State::ColorTarget).run([=, this](PassContext& p) {
            draw_lines(p, p.texture(screen), plain, area, frame.steady_view_projection);
        });
    }

    Result<void> result = graph.compile();
    if (result) {
        passes = graph.pass_names();
        stats.passes = static_cast<int>(passes.size());
        result = pool.execute(graph, device, commands);
        stats.picture_memory = pool.memory() + fog.memory() + near_light.memory() + reflections.memory();
        for (const gpu::Texture t : {history[0], history[1], depths[0], depths[1]})
            stats.picture_memory += texture_bytes(device, t);
        stats.texture_memory = resources.texture_memory();
        stats.mesh_memory = resources.mesh_memory();
    }
    commands.end_label();
    lines.clear();
    if (!result) return result;
    if (!scene->cascades.empty()) sun_map_new = false;
    if (!scene->local_shadows.empty()) local_map_new = false;
    if (!scene->cover.empty()) cover_map_new = false;

    extractor.feed_field(registry);

    prepared = true;
    if (new_sky) {
        sky_drawn = light_sky;
        sky_drawn_texture = sky_texture;
        sky_frame = frame_number;
    }
    fog.finished(extract_view);
    near_light.finished(opening);
    reflections.finished(reflecting);
    history_valid = temporal;
    depths_valid = upscaling;
    last_view_valid = true;
    seconds = 0;
    history_exposure = extract_view.exposure;
    previous_view_projection = frame.steady_view_projection;
    for (const gpu::Timing& t : device.timings().labels) {
        if (t.name == "3D") stats.gpu_ms = t.gpu_ms;
    }
    return {};
}

// --- the public part -------------------------------------------------------------------

SceneRenderer3D::SceneRenderer3D(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
SceneRenderer3D::~SceneRenderer3D() = default;

Result<std::unique_ptr<SceneRenderer3D>> SceneRenderer3D::create(gpu::Device& device, AssetManager& assets,
                                                                 JobSystem& jobs, NodeMatrices node_matrices,
                                                                 const RenderSettings3D& settings) {
    auto impl = std::make_unique<Impl>(device, assets, jobs, std::move(node_matrices), settings);
    if (const Result<void> r = impl->init(); !r) return Error{"cannot start the 3D renderer: " + r.error()};
    std::unique_ptr<SceneRenderer3D> renderer(new SceneRenderer3D(std::move(impl)));
    renderer->set_settings(settings);
    return renderer;
}

void SceneRenderer3D::set_settings(const RenderSettings3D& wanted) {
    RenderSettings3D s = wanted;
    const int largest = static_cast<int>(impl_->device.capabilities().max_texture_size);
    s.render_scale = std::clamp(s.render_scale, 0.25f, 2.0f);
    const auto map_size = [&](int size) { return size < 256 ? 0 : std::min(size, largest) / 256 * 256; };
    s.shadow_size = map_size(s.shadow_size);
    s.local_shadow_size = map_size(s.local_shadow_size);
    s.shadow_cascades = std::clamp(s.shadow_cascades, 1, static_cast<int>(kMaxCascades));
    s.shadow_filter = std::clamp(s.shadow_filter, 0, 2);
    s.shadow_distance = std::max(s.shadow_distance, 1.0f);
    s.anisotropy = std::clamp(s.anisotropy, 1, 16);
    s.max_lights = std::max(s.max_lights, 0);
    s.max_particles = std::clamp(s.max_particles, 0, 200000);
    s.bloom = std::clamp(s.bloom, 0.0f, 1.0f);
    s.volumetric_fog = std::clamp(s.volumetric_fog, 0, 3);
    s.volumetric_fog_distance = std::max(s.volumetric_fog_distance, 1.0f);
    s.reflections = std::clamp(s.reflections, 0, 3);
    s.material_detail = std::clamp(s.material_detail, 0, 2);
    s.texture_detail = std::clamp(s.texture_detail, 0.1f, 1.0f);
    s.still_shadows = std::clamp(s.still_shadows, 0.0f, 100.0f);
    s.detail_distance = std::clamp(s.detail_distance, 0.1f, 4.0f);
    s.depth_of_field = std::clamp(s.depth_of_field, 0, 3);
    s.sharpness = std::clamp(s.sharpness, 0.0f, 2.0f);
    impl_->settings = s;
    impl_->resources.set_texture_detail(s.texture_detail);
    impl_->make_common_pipelines();
}
const RenderSettings3D& SceneRenderer3D::settings() const { return impl_->settings; }

void SceneRenderer3D::draw(const Registry& registry, const View3D& view, float alpha, const SceneTarget3D& target) {
    if (!check(impl_->draw(registry, view, alpha, target), "drawing"))
        impl_->extractor.forget_shadows();  // some may not have been drawn
}

void SceneRenderer3D::draw(const Registry& registry, const View3D& view, float alpha, Renderer2D& target) {
    const GpuTarget2D t = static_cast<GpuRenderer2D*>(target.native())->begin_foreign();
    draw(registry, view, alpha, SceneTarget3D{.commands = t.commands, .texture = t.texture, .area = t.area});
}

void SceneRenderer3D::step(const Registry& registry, float dt) {
    impl_->particles.step(registry, dt);
    impl_->seconds += dt;
    impl_->extractor.step(registry, dt);
    const WindField& wind = impl_->extractor.wind();
    impl_->fog.step(wind.direction * wind.speed, dt);
    if (const Entity e = registry.view<Environment>().first())
        impl_->cloud_way = impl_->cloud_way + wind.direction * (registry.get<Environment>(e).cloud_speed * dt);
    impl_->water.step(registry, impl_->extractor.wind().time);
}
const WindField& SceneRenderer3D::wind() const { return impl_->extractor.wind(); }
double SceneRenderer3D::seconds() const { return impl_->extractor.wind().time; }

void SceneRenderer3D::debug_line(Vec3 from, Vec3 to, Color color) {
    const Vec4 c{static_cast<float>(color.r) / 255.0f, static_cast<float>(color.g) / 255.0f,
                 static_cast<float>(color.b) / 255.0f, static_cast<float>(color.a) / 255.0f};
    impl_->lines.push_back({from, c});
    impl_->lines.push_back({to, c});
}

void SceneRenderer3D::reset() {
    reset_history();
    impl_->particles.clear();
    impl_->extractor.clear();
    impl_->water.clear();
}

void SceneRenderer3D::upload_models(const Registry& registry) {
    impl_->resources.begin_frame(impl_->frame_number, true);
    const auto upload = [&](AssetId id) {
        if (id.empty()) return;
        if (const std::shared_ptr<const ModelData> model = impl_->assets.load<ModelData>(id).share())
            static_cast<void>(impl_->resources.model(model));  // an error is in the log
    };
    registry.view<MeshRenderer>().each([&](const MeshRenderer& mesh) {
        if (!mesh.visible || mesh.shape != MeshShape::Model) return;
        upload(mesh.model);
        for (const AssetId id : mesh.lod_models)
            upload(id);
    });
}
void SceneRenderer3D::reset_history() {
    impl_->history_valid = false;
    impl_->last_view_valid = false;
    impl_->fog.forget();
    impl_->near_light.forget();
    impl_->reflections.forget();
    impl_->camera.forget();
    impl_->scene_start = true;
    impl_->extractor.forget();
}

const RenderStats3D& SceneRenderer3D::stats() const { return impl_->stats; }
const std::vector<std::string>& SceneRenderer3D::passes() const { return impl_->passes; }
void SceneRenderer3D::keep_lit_picture(bool keep) { impl_->keep_lit = keep; }
gpu::Texture SceneRenderer3D::lit_picture() const { return impl_->lit; }

}  // namespace maze

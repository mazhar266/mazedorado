#pragma once
// The structures of shaders/scene/common.slang and scene.slang. Constant buffers: no member crosses a multiple of 16.
#include <cstdint>
#include <string>

#include "maze/core/math3d.hpp"
#include "maze/core/result.hpp"

namespace maze::scene {

struct Float2 {
    float x = 0, y = 0;
    bool operator==(const Float2&) const = default;
};

inline constexpr std::uint32_t kMaxDirectional = 4;
inline constexpr std::uint32_t kMaxCascades = 4;
inline constexpr std::uint32_t kClustersX = 16, kClustersY = 9, kClustersZ = 24;
inline constexpr std::uint32_t kClusterLights = 64;
inline constexpr std::uint32_t kNoSkin = 0xFFFFFFFFu;

enum ObjectFlags : std::uint32_t { kReceivesShadows = 1, kMirrored = 2, kPartly = 4, kDecal = 8 };
enum MaterialFlags : std::uint32_t {
    kNormalMap = 1,
    kMask = 2,
    kBlend = 4,
    kBaseColorMap = 8,
    kMetallicRoughnessMap = 16,
    kOcclusionMap = 32,
    kEmissiveMap = 64,
    kMissing = 128,
    kHashed = 256,
    kLeaves = 512,
    kDetail = 1024,
    kDetailNormal = 2048,
    kTranslucencyMap = 4096,
    kHeightMap = 8192,
    kStrandsAlongU = 16384,
    kMaskMap = 32768,
    kWeightsFromColor = 65536,
    kOwnOpacity = 131072,
    kOwnColor = 262144,
    kLayer = 1u << 20  // << 3 * layer + 0: picture, 1: normals, 2: packed
};

enum NearFlags : std::uint32_t { kNearOcclusion = 1, kNearSun = 2, kNearOpen = 4, kNearGlow = 8 };

struct DirectionalConstants {
    Vec4 direction, color;
};
struct FrameConstants {
    Mat4 view_projection, inverse_view_projection, steady_view_projection, previous_steady_view_projection, view,
        projection;
    Vec4 camera, forward, size, fog, ambient, cluster;
    std::uint32_t cluster_count[4] = {kClustersX, kClustersY, kClustersZ, kClusterLights};
    float fog_start = 0;
    std::uint32_t light_count = 0, directional_count = 0, cascade_count = 0;
    std::uint32_t shadow_filter = 0, number = 0;
    float mip_bias = 0, sun_shadow_size = 1;
    float local_shadow_size = 1;
    std::uint32_t near_light = 0;  // NearFlags
    std::uint32_t quick_fog = 0;
    float unused = 0;
    DirectionalConstants directional[kMaxDirectional];
    Mat4 cascades[kMaxCascades];
    Vec4 cascade_texel;
    Vec4 fog_shape, fog_cells, fog_sun;
};
static_assert(sizeof(FrameConstants) == 6 * 64 + 6 * 16 + 4 * 16 + 4 * 32 + 4 * 64 + 4 * 16);

struct LightData {
    Vec3 position;
    float range = 0;
    Vec3 color;
    float spot_scale = 0;
    Vec3 direction;
    float spot_offset = 0;
    std::int32_t shadow = -1;
    float cone_cos = 0, cone_sin = 0, unused = 0;
};
static_assert(sizeof(LightData) == 64);

struct ShadowViewData {
    Mat4 world_to_atlas;
    Vec4 area;
    float texel = 0;
    float unused[11] = {};
};
static_assert(sizeof(ShadowViewData) == 128);

struct ObjectData {
    Vec4 world[3], previous[3];
    Vec4 color;
    std::uint32_t skin = kNoSkin, previous_skin = kNoSkin, flags = 0;
    float wetness = 0;
    float fade_end = 0, fade_scale = 0, level_start = 0, level_end = 0;
};
static_assert(sizeof(ObjectData) == 144);

struct LayerConstants {
    Vec4 color;  // w: roughness
    Vec4 shape;  // x, y: scale of the UVs, z: normal_scale
};
struct MaterialConstants {
    Vec4 base_color;
    Vec3 emissive;
    float alpha_cutoff = 0;
    float metallic = 0, roughness = 1, normal_scale = 1, occlusion_strength = 1;
    Vec4 uv_x, uv_y;
    std::uint32_t flags = 0, samplers = 0, uv_sets = 0, kind = 0;
    Vec4 scatter;  // w: how far
    Vec4 sheen;  // w: roughness
    Vec4 detail;  // x, y: scale of the UVs, z: detail_normal_scale, w: translucency
    Vec4 iris;  // x, y: center, z: radius, w: depth
    float iris_rim = 0, pupil = 1, strand_shift = 0, normal_up = 0;
    float clear_coat = 0, clear_coat_roughness = 0, height_scale = 0, porosity = -1;
    float puddles = 0, layer_sharpness = 0, layer_variation = 0;
    std::uint32_t layer_count = 0;
    std::uint32_t wind = 0, wind_data = 0;  // WindKind, WindData
    float wind_strength = 0, wind_height = 1;
    LayerConstants layers[4];
};
static_assert(sizeof(MaterialConstants) == 96 + 4 * 16 + 4 * 16 + 4 * 32);

inline constexpr std::uint32_t kMaxBenders = 16;
struct WindConstants {
    Vec3 direction;
    float speed = 0;
    Vec3 travelled;
    float gusts = 0;
    float turn = 0, time = 0;
    Float2 unused;
};
struct WeatherConstants {
    WindConstants wind, wind_before;
    Vec4 benders[kMaxBenders], benders_before[kMaxBenders];
    float bender_strength[kMaxBenders] = {};
    Mat4 cover;
    Vec4 cover_shape;
    std::uint32_t bender_count = 0;
    float wetness = 0, puddles = 0, rain = 0;
    float noise_shift = -1;
    std::uint32_t detail = 2;
    Float2 unused;
};
static_assert(sizeof(WeatherConstants) == 2 * 48 + 2 * 256 + 64 + 64 + 16 + 32);

struct SkyConstants {
    Vec4 zenith, horizon, ground;
    std::uint32_t kind = 0;
    float turn = 0, intensity = 1, texels = 0;
    Vec4 cloud_light, cloud_shade;
    Float2 cloud_drift, unused;
    bool operator==(const SkyConstants&) const = default;
};

struct SkyLevelPush {
    float roughness = 0;
    std::uint32_t size = 0, unused[2] = {};
};
struct OcclusionPush {
    float radius = 0;
    std::uint32_t directions = 0, steps = 0, moving = 0;
};
struct ParticlePush {
    std::uint32_t first = 0, flags = 0;
    float softness = 0, intensity = 1;
};
struct PostPush {
    Vec4 size = {}, source = {};
    float strength = 0;
    std::uint32_t first = 0, tone_mapping = 0;
    float sharpen = 0;
    Float2 offset = {};
    float history_scale = 1;
    std::uint32_t knows_depth = 0;
    Float2 jitter = {}, unused = {};
};
// The last look of the picture: `Finish` in post.slang.
struct FinishConstants {
    Vec3 lift;
    float contrast = 1;
    Vec3 gamma{1, 1, 1};
    float saturation = 1;
    Vec3 gain{1, 1, 1};
    float vignette = 0;
    Vec4 white[3];
    float grain = 0;
    std::uint32_t active = 0, automatic_exposure = 0;
    float unused = 0;
};
static_assert(sizeof(FinishConstants) == 7 * 16);

// Vertices: positions alone for depth and shadows, the rest in a second buffer.
struct VertexRest {
    std::uint32_t normal = 0, tangent = 0, color = 0;
    float uv[4] = {};
};
static_assert(sizeof(VertexRest) == 28);
struct VertexJoints {
    std::uint32_t packed[4] = {};
};

inline void to_rows(const Mat4& m, Vec4 (&rows)[3]) {
    for (int i = 0; i < 3; ++i)
        rows[i] = m.row(i);
}
float srgb_to_linear(std::uint8_t value);
inline Vec3 linear(Color c) { return {srgb_to_linear(c.r), srgb_to_linear(c.g), srgb_to_linear(c.b)}; }

// What an effect keeps from picture to picture is freed after this many pictures without the effect.
constexpr int kKeepUnused = 30;

// Problems while recording must not stop the frame; each message is written to the log once.
void report(const char* what, const std::string& error);
template <class T> bool check(const Result<T>& result, const char* what) {
    if (!result) report(what, result.error());
    return result.ok();
}

}  // namespace maze::scene

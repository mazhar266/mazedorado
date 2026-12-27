#pragma once
// The structures of shaders/scene/common.slang and scene.slang. Constant buffers: no member crosses a multiple of 16.
#include <cstdint>

#include "maze/core/math3d.hpp"

namespace maze::scene {

struct Float2 {
    float x = 0, y = 0;
};

inline constexpr std::uint32_t kMaxDirectional = 4;
inline constexpr std::uint32_t kMaxCascades = 4;
inline constexpr std::uint32_t kClustersX = 16, kClustersY = 9, kClustersZ = 24;
inline constexpr std::uint32_t kClusterLights = 64;
inline constexpr std::uint32_t kNoSkin = 0xFFFFFFFFu;

enum ObjectFlags : std::uint32_t { kReceivesShadows = 1, kMirrored = 2 };
enum MaterialFlags : std::uint32_t {
    kNormalMap = 1,
    kMask = 2,
    kBlend = 4,
    kBaseColorMap = 8,
    kMetallicRoughnessMap = 16,
    kOcclusionMap = 32,
    kEmissiveMap = 64,
    kMissing = 128
};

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
    float local_shadow_size = 1, has_occlusion = 0;
    Float2 unused;
    DirectionalConstants directional[kMaxDirectional];
    Mat4 cascades[kMaxCascades];
    Vec4 cascade_texel;
};
static_assert(sizeof(FrameConstants) == 6 * 64 + 6 * 16 + 4 * 16 + 4 * 32 + 4 * 64 + 16);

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
    std::uint32_t skin = kNoSkin, previous_skin = kNoSkin, flags = 0, unused = 0;
};
static_assert(sizeof(ObjectData) == 128);

struct MaterialConstants {
    Vec4 base_color;
    Vec3 emissive;
    float alpha_cutoff = 0;
    float metallic = 0, roughness = 1, normal_scale = 1, occlusion_strength = 1;
    Vec4 uv_x, uv_y;
    std::uint32_t flags = 0, samplers = 0, uv_sets = 0, unused = 0;
};
static_assert(sizeof(MaterialConstants) == 96);

struct SkyConstants {
    Vec4 zenith, horizon, ground;
    std::uint32_t kind = 0;
    float turn = 0, intensity = 1, texels = 0;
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
    float history_scale = 1, unused = 0;
};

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

}  // namespace maze::scene

// All geometry: shadow maps, depth and motion before the lighting, and the lit picture.
#include "common.slang"
#include "brdf.slang"
#include "surfaces.slang"
#include "sky.slang"
#include "weather.slang"

struct Push {
    float4x4 view_projection;
};
[[vk::push_constant]] ConstantBuffer<Push> push : register(b0, space0);

// --- space1: the frame ---
ConstantBuffer<Frame> frame : register(b0, space1);
StructuredBuffer<Object> objects : register(t0, space1);
StructuredBuffer<float4> skins : register(t1, space1);
ConstantBuffer<WeatherFrame> weather : register(b1, space1);
Texture2D<float> cover_map : register(t2, space1);  // depth from above: what lies below something stays dry
Texture2D<float> scene_depth : register(t3, space1);  // of the picture; only for decals
// Linear or nearest filter (bit 0), repeat or clamp (bit 1).
SamplerState material_samplers[4] : register(s0, space1);

// --- space2: the material ---
struct Layer {
    float4 color;        // w: roughness
    float4 shape;        // x, y: scale of the UVs, z: of the normals
};
struct Material {
    float4 base_color;
    float3 emissive;     // * exposure is done here, in the shader
    float alpha_cutoff;
    float metallic;
    float roughness;
    float normal_scale;
    float occlusion_strength;
    float4 uv_x;         // u = dot(uv_x.xy, uv) + uv_x.z
    float4 uv_y;
    uint flags;
    uint samplers;       // 2 bits for each texture
    uint uv_sets;        // 1 bit for each texture
    uint kind;           // surfaces.slang; 0: glTF
    float4 scatter;      // colour of the light inside; w: how far it goes
    float4 sheen;        // w: roughness
    float4 detail;       // x, y: scale of the UVs, z: of the normals, w: translucency
    float4 iris;         // center, radius, depth
    float iris_rim;
    float pupil;
    float strand_shift;
    float normal_up;
    float clear_coat;
    float clear_coat_roughness;
    float height_scale;  // metres
    float porosity;      // negative: from the roughness
    float puddles;
    float layer_sharpness;
    float layer_variation;
    uint layer_count;
    uint wind;
    uint wind_data;      // 0: height, 1: alpha of the vertex colour, 2: the colour
    float wind_strength;
    float wind_height;
    Layer layers[4];
};
ConstantBuffer<Material> material : register(b0, space2);
Texture2D<float4> base_color_map : register(t0, space2);
Texture2D<float4> metallic_roughness_map : register(t1, space2);
Texture2D<float4> normal_map : register(t2, space2);
Texture2D<float4> occlusion_map : register(t3, space2);
Texture2D<float4> emissive_map : register(t4, space2);
// For kinds of materials that glTF does not know. A ground has other pictures in the same places, see ground.slang.
Texture2D<float4> detail_normal_map : register(t5, space2);
Texture2D<float4> detail_map : register(t6, space2);
Texture2D<float4> translucency_map : register(t7, space2);
Texture2D<float4> height_map : register(t8, space2);
Texture2D<float4> extra_map_0 : register(t9, space2);
Texture2D<float4> extra_map_1 : register(t10, space2);
Texture2D<float4> extra_map_2 : register(t11, space2);
Texture2D<float4> extra_map_3 : register(t12, space2);
Texture2D<float4> extra_map_4 : register(t13, space2);

#include "light.slang"  // space3
#include "wind.slang"

// --- vertices ---

struct Vertex {
    [[vk::location(0)]] float3 position : ATTR0;
    [[vk::location(1)]] uint2 frame : ATTR1;    // normal; tangent with the sign of the bitangent in the lowest bit
    [[vk::location(2)]] uint color : ATTR2;
    [[vk::location(3)]] float4 uv : ATTR3;      // both sets
    [[vk::location(4)]] uint object : ATTR4;    // changes per instance
};
// Skinned meshes also have ATTR5: 4 joints and 4 weights with 16 bits.

float3 transform_rows(float4 rows[3], float4 v) {
    return float3(dot(rows[0], v), dot(rows[1], v), dot(rows[2], v));
}

struct Skinning {
    float4 rows[3];
};
Skinning blend_joints(uint first, uint4 packed) {
    uint4 joints = uint4(packed.x & 0xFFFF, packed.x >> 16, packed.y & 0xFFFF, packed.y >> 16);
    float4 weights = float4(packed.z & 0xFFFF, packed.z >> 16, packed.w & 0xFFFF, packed.w >> 16) / 65535.0;
    weights /= max(dot(weights, 1.0), 1e-4);
    Skinning s;
    for (uint row = 0; row < 3; ++row) {
        s.rows[row] = skins[first + joints.x * 3 + row] * weights.x + skins[first + joints.y * 3 + row] * weights.y +
                      skins[first + joints.z * 3 + row] * weights.z + skins[first + joints.w * 3 + row] * weights.w;
    }
    return s;
}

// The same operations in every pass, so that the depth of a pixel is always the same number. The engine and the build see
// to it that they are also rounded in the same way: engine/gpu/src/spirv.hpp, cmake/MazeShaders.cmake.
struct Placed {
    precise float3 world;
    precise float4 clip;
};
// Whether another level of detail stands in the place of this one. Then it has no size.
bool is_other_level(Object object) {
    if ((object.flags & kObjectPartly) == 0) return false;
    float away = distance(float3(object.world[0].w, object.world[1].w, object.world[2].w), frame.camera.xyz);
    return (object.level_end > 0.0 && away >= object.level_end) || (object.level_start > 0.0 && away <= object.level_start * 0.9);
}
Placed place_at(Object object, float3 world) {
    Placed p;
    p.world = world;
    p.clip = is_other_level(object) ? float4(0, 0, 0, 0) : mul(push.view_projection, float4(world, 1.0));
    return p;
}
Placed place(Object object, float3 position) {
    return place_at(object, transform_rows(object.world, float4(position, 1.0)));
}

float2 material_uv(float4 uv, uint slot) {
    float2 v = (material.uv_sets >> slot & 1) != 0 ? uv.zw : uv.xy;
    return float2(dot(material.uv_x.xy, v) + material.uv_x.z, dot(material.uv_y.xy, v) + material.uv_y.z);
}
float4 sample_map(Texture2D<float4> map, uint slot, float4 uv) {
    return map.SampleBias(material_samplers[material.samplers >> (slot * 2) & 3], material_uv(uv, slot),
                          frame.mip_bias);
}
float base_alpha(float4 uv, float alpha) {
    alpha *= material.base_color.a;
    if ((material.flags & kMaterialBaseColorMap) != 0) alpha *= sample_map(base_color_map, 0, uv).a;
    return alpha;
}

// Which pixels of a surface with holes are empty. Every pass asks this function, so that they all agree. `moving`: the
// noise changes in each picture; not in shadow maps, which are kept.
bool is_hole(float alpha, float4 uv, float2 pixel, bool moving) {
    if ((material.flags & (kMaterialHashed | kMaterialLeaves)) == 0) return alpha < material.alpha_cutoff;
    // Smaller pictures of a texture are blurred, so fewer pixels are above a limit. This makes up for it.
    if ((material.flags & kMaterialBaseColorMap) != 0) {
        float level = base_color_map.CalculateLevelOfDetail(material_samplers[material.samplers & 3], material_uv(uv, 0));
        alpha *= 1.0 + max(level + frame.mip_bias, 0.0) * 0.25;
    }
    float noise = dither(pixel, moving, weather.noise_shift);
    // Without other pictures to mix with, noise is seen as dots: then there is little of it.
    if (moving && weather.noise_shift < 0.0) noise = lerp(0.5, noise, 0.4);
    // The middle of a strand is solid, so only its edges are noise.
    if ((material.flags & kMaterialHashed) != 0) return saturate((alpha - 0.12) / 0.6) <= noise * 0.96 + 0.02;
    // An edge as wide as a pixel. Without other pictures to mix with, it is where it always was.
    float edge = (alpha - material.alpha_cutoff) / max(fwidth(alpha), 1e-4) + 0.5;
    return edge <= (moving && weather.noise_shift >= 0.0 ? noise : 0.5);
}
// The part of its pixels that an object has: it dissolves at the end of its draw_distance, and over the last tenth of the
// way to another level of detail. Below 0: all but this part, so that both levels together fill every pixel once.
float part_of(Object object, float3 world) {
    if ((object.flags & kObjectPartly) == 0) return 1.0;
    float away = distance(float3(object.world[0].w, object.world[1].w, object.world[2].w), frame.camera.xyz);
    if (object.level_end > 0.0 && away > object.level_end * 0.9)
        return -max(saturate(away / object.level_end * 10.0 - 9.0), 1e-3);
    float part = 1.0;
    if (object.level_start > 0.0) part = saturate(away / object.level_start * 10.0 - 9.0);
    if (object.fade_end > 0.0 && part >= 1.0)
        part = saturate((object.fade_end - distance(world, frame.camera.xyz)) * object.fade_scale);
    return part;
}
bool is_gone(float part, float2 pixel) {
    if (part >= 1.0) return false;
    float noise = dither(pixel.yx + 17.0, true, weather.noise_shift);
    return part >= 0.0 ? part <= noise * 0.98 + 0.01 : -part > noise * 0.98 + 0.01;
}

// --- wind ---

struct Blown {
    precise float3 world;
    float3 axis;      // way and angle by which the surface leans
};
// `rows`: where the object stands, `position`: in its space.
Blown blow(float4 rows[3], float3 position, uint color, Wind wind, float4 benders[kMaxBenders]) {
    Blown b;
    b.world = transform_rows(rows, float4(position, 1.0));
    float4 weights = float4(color & 255, color >> 8 & 255, color >> 16 & 255, color >> 24) / 255.0;
    float size = length(float3(rows[0].y, rows[1].y, rows[2].y));
    Swaying s;
    s.kind = material.wind;
    s.strength = material.wind_strength;
    s.height = material.wind_height * size;
    s.root = float3(rows[0].w, rows[1].w, rows[2].w);
    s.up = saturate(position.y / material.wind_height);
    s.phase = 0.0;
    if (material.wind_data == 0) {
        s.sway = s.flutter = s.up;
    } else if (material.wind_data == 1) {
        s.sway = s.flutter = weights.a;
    } else {
        s.sway = weights.r;
        s.flutter = weights.g;
        s.phase = weights.b * 2.0 * PI;
    }
    if (s.kind == kWindTree) {
        if (material.wind_data == 0) s.flutter = 0.0;
        s.up *= sqrt(s.up);
    } else if (material.wind_data != 0) {
        s.up = s.sway;
    }
    if (s.kind != 0) {
        Bend bend = sway(s, b.world, wind, benders);
        b.world = b.world + bend.shift;
        b.axis = bend.axis;
    } else {
        b.axis = 0.0;
    }
    return b;
}
// Turns a direction by the angle that is the length of `axis`, from up towards the axis.
float3 lean_direction(float3 v, float3 axis) {
    float angle = length(axis);
    if (angle < 1e-4) return v;
    float3 k = cross(float3(0, 1, 0), axis / angle);
    float s = sin(angle), c = cos(angle);
    return v * c + cross(k, v) * s + k * (dot(k, v) * (1.0 - c));
}

// --- shadow maps and depth ---

// Without holes only positions are needed; the "Mask" versions also read what decides about the holes.

struct SolidVertex {
    [[vk::location(0)]] float3 position : ATTR0;
    [[vk::location(4)]] uint object : ATTR4;
};
// For the "Wind" versions without holes. Direct3D refuses a shader that names data it does not get, used or not.
struct WindVertex {
    [[vk::location(0)]] float3 position : ATTR0;
    [[vk::location(2)]] uint color : ATTR2;
    [[vk::location(4)]] uint object : ATTR4;
};
struct MaskVertex {
    [[vk::location(0)]] float3 position : ATTR0;
    [[vk::location(2)]] uint color : ATTR2;
    [[vk::location(3)]] float4 uv : ATTR3;
    [[vk::location(4)]] uint object : ATTR4;
};
float vertex_alpha(uint object, uint color) {
    float own = (material.flags & kMaterialOwnOpacity) != 0 ? 1.0 : float(color >> 24) / 255.0;
    return objects[object].color.a * own;
}

struct Skinned {
    float3 now;
    float3 before;
};
float3 skinned(uint first, float3 position, uint4 joints) {
    return transform_rows(blend_joints(first, joints).rows, float4(position, 1.0));
}
Skinned skinned_twice(uint object, float3 position, uint4 joints) {
    Skinned s;
    s.now = skinned(objects[object].skin, position, joints);
    s.before = skinned(objects[object].previous_skin, position, joints);
    return s;
}

struct DepthVarying {
    float4 position : SV_Position;
    float4 uv : TEXCOORD0;
    float2 alpha : TEXCOORD1;  // y: part of the pixels, see part_of
};
DepthVarying depth_mask_at(MaskVertex v, Placed p) {
    DepthVarying output;
    output.position = p.clip;
    output.uv = v.uv;
    output.alpha = float2(vertex_alpha(v.object, v.color), part_of(objects[v.object], p.world));
    return output;
}
DepthVarying depth_mask(MaskVertex v, float3 position) { return depth_mask_at(v, place(objects[v.object], position)); }
Blown blown_now(uint object, float3 position, uint color) {
    return blow(objects[object].world, position, color, weather.wind, weather.benders);
}
Placed place_blown(uint object, float3 position, uint color) {
    return place_at(objects[object], blown_now(object, position, color).world);
}
[shader("vertex")]
float4 depthVertex(SolidVertex v) : SV_Position { return place(objects[v.object], v.position).clip; }
[shader("vertex")]
float4 depthSkinnedVertex(SolidVertex v, [[vk::location(5)]] uint4 joints : ATTR5) : SV_Position {
    return place(objects[v.object], skinned(objects[v.object].skin, v.position, joints)).clip;
}
[shader("vertex")]
DepthVarying depthMaskVertex(MaskVertex v) { return depth_mask(v, v.position); }
[shader("vertex")]
DepthVarying depthMaskSkinnedVertex(MaskVertex v, [[vk::location(5)]] uint4 joints : ATTR5) {
    return depth_mask(v, skinned(objects[v.object].skin, v.position, joints));
}
[shader("vertex")]
float4 depthWindVertex(WindVertex v) : SV_Position { return place_blown(v.object, v.position, v.color).clip; }
[shader("vertex")]
DepthVarying depthMaskWindVertex(MaskVertex v) {
    return depth_mask_at(v, place_blown(v.object, v.position, v.color));
}

bool is_empty(float4 uv, float2 alpha, float2 pixel, bool moving) {
    if (is_gone(alpha.y, pixel)) return true;
    return (material.flags & (kMaterialMask | kMaterialHashed)) != 0 &&
           is_hole(base_alpha(uv, alpha.x), uv, pixel, moving);
}
// In shadow maps nothing dissolves: they are kept while the camera moves.
[shader("fragment")]
void shadowMaskFragment(DepthVarying v) {
    if (is_hole(base_alpha(v.uv, v.alpha.x), v.uv, v.position.xy, false)) discard;
}
[shader("fragment")]
void depthMaskFragment(DepthVarying v) {
    if (is_empty(v.uv, v.alpha, v.position.xy, true)) discard;
}

// Empties one tile of a shadow map: everything as far away as possible.
[shader("vertex")]
float4 clearVertex(uint vertex : SV_VertexID) : SV_Position { return fullscreen_triangle(vertex, 0.0).position; }

// --- depth and motion ---

struct Motion {
    float3 now : TEXCOORD2;    // x, y, w of the clip position without the shift
    float3 before : TEXCOORD3;
};
struct MotionVarying {
    float4 position : SV_Position;
    Motion motion;
};
struct MotionMaskVarying {
    float4 position : SV_Position;
    Motion motion;
    float4 uv : TEXCOORD0;
    float2 alpha : TEXCOORD1;
};
MotionVarying moved_from(Placed p, float3 old) {
    MotionVarying output;
    output.position = p.clip;
    output.motion.now = mul(frame.steady_view_projection, float4(p.world, 1.0)).xyw;
    output.motion.before = mul(frame.previous_steady_view_projection, float4(old, 1.0)).xyw;
    return output;
}
MotionVarying moved(uint index, float3 position, float3 previous) {
    Object object = objects[index];
    return moved_from(place(object, position), transform_rows(object.previous, float4(previous, 1.0)));
}
MotionMaskVarying with_mask(MotionVarying m, MaskVertex v, float3 world) {
    MotionMaskVarying output;
    output.position = m.position;
    output.motion = m.motion;
    output.uv = v.uv;
    output.alpha = float2(vertex_alpha(v.object, v.color), part_of(objects[v.object], world));
    return output;
}
MotionMaskVarying moved_mask(MaskVertex v, float3 position, float3 previous) {
    return with_mask(moved(v.object, position, previous), v,
                     transform_rows(objects[v.object].world, float4(position, 1.0)));
}
MotionVarying moved_by_wind(Placed p, uint object, float3 position, uint color) {
    Blown before = blow(objects[object].previous, position, color, weather.wind_before, weather.benders_before);
    return moved_from(p, before.world);
}
[shader("vertex")]
MotionVarying motionWindVertex(WindVertex v) {
    return moved_by_wind(place_blown(v.object, v.position, v.color), v.object, v.position, v.color);
}
[shader("vertex")]
MotionMaskVarying motionMaskWindVertex(MaskVertex v) {
    Placed p = place_blown(v.object, v.position, v.color);
    return with_mask(moved_by_wind(p, v.object, v.position, v.color), v, p.world);
}
[shader("vertex")]
MotionVarying motionVertex(SolidVertex v) { return moved(v.object, v.position, v.position); }
[shader("vertex")]
MotionVarying motionSkinnedVertex(SolidVertex v, [[vk::location(5)]] uint4 joints : ATTR5) {
    Skinned s = skinned_twice(v.object, v.position, joints);
    return moved(v.object, s.now, s.before);
}
[shader("vertex")]
MotionMaskVarying motionMaskVertex(MaskVertex v) { return moved_mask(v, v.position, v.position); }
[shader("vertex")]
MotionMaskVarying motionMaskSkinnedVertex(MaskVertex v, [[vk::location(5)]] uint4 joints : ATTR5) {
    Skinned s = skinned_twice(v.object, v.position, joints);
    return moved_mask(v, s.now, s.before);
}
float2 motion_of(Motion v) {  // in parts of the picture, from the last place to this one
    if (v.before.z <= 1e-5) return 0.0;
    float2 d = v.now.xy / v.now.z - v.before.xy / v.before.z;
    return d * float2(0.5, -0.5);
}
[shader("fragment")]
float2 motionFragment(MotionVarying v) : SV_Target { return motion_of(v.motion); }
[shader("fragment")]
float2 motionMaskFragment(MotionMaskVarying v) : SV_Target {
    if (is_empty(v.uv, v.alpha, v.position.xy, true)) discard;
    return motion_of(v.motion);
}

// --- the lit picture ---

struct LitVarying {
    float4 position : SV_Position;
    float3 world : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float4 tangent : TEXCOORD2;
    float4 uv : TEXCOORD3;
    float4 color : TEXCOORD4;
    nointerpolation uint flags : TEXCOORD5;
    float part : TEXCOORD6;                       // see part_of
    nointerpolation float wetness : TEXCOORD7;    // of the object
};

float2 unpack_snorm(uint v) {
    int2 i = int2(int(v << 16) >> 16, int(v) >> 16);
    return max(float2(i) / 32767.0, -1.0);
}
// Turns normals right also for scales that differ per axis: the matrix of cofactors.
float3 turn_normal(float3 n, float3 x, float3 y, float3 z) {
    float3 result = cross(y, z) * n.x + cross(z, x) * n.y + cross(x, y) * n.z;
    return dot(cross(x, y), z) < 0.0 ? -result : result;
}
void turn_frame(float4 rows[3], inout float3 normal, inout float3 tangent) {
    float3 x = float3(rows[0].x, rows[1].x, rows[2].x);
    float3 y = float3(rows[0].y, rows[1].y, rows[2].y);
    float3 z = float3(rows[0].z, rows[1].z, rows[2].z);
    normal = turn_normal(normal, x, y, z);
    tangent = x * tangent.x + y * tangent.y + z * tangent.z;
}
LitVarying lit_at(Vertex v, Object object, Placed p, float3 normal, float3 tangent) {
    LitVarying output;
    output.position = p.clip;
    output.world = p.world;
    output.normal = normalize(normal);
    float handed = (v.frame.y & 1) != 0 ? 1.0 : -1.0;
    if ((object.flags & kObjectMirrored) != 0) handed = -handed;
    output.tangent = float4(tangent, handed);
    output.uv = v.uv;
    float4 own = float4(v.color & 255, v.color >> 8 & 255, v.color >> 16 & 255, v.color >> 24) / 255.0;
    if ((material.flags & kMaterialOwnOpacity) != 0) own.a = 1.0;
    if ((material.flags & kMaterialOwnColor) != 0) own.rgb = 1.0;
    // A ground wants the numbers themselves, and tints each layer instead.
    output.color = (material.flags & kMaterialWeightsFromColor) != 0 ? own : object.color * own;
    output.flags = object.flags;
    output.part = part_of(object, p.world);
    output.wetness = object.wetness;
    return output;
}
LitVarying lit_vertex(Vertex v, float3 position, float3 normal, float3 tangent) {
    Object object = objects[v.object];
    turn_frame(object.world, normal, tangent);
    return lit_at(v, object, place(object, position), normal, tangent);
}
[shader("vertex")]
LitVarying litWindVertex(Vertex v) {
    Object object = objects[v.object];
    float3 normal = decode_octahedral(unpack_snorm(v.frame.x));
    float3 tangent = decode_octahedral(unpack_snorm(v.frame.y));
    turn_frame(object.world, normal, tangent);
    Blown b = blown_now(v.object, v.position, v.color);
    if (material.wind == kWindCloth) {
        // Its folds are finer than one angle can say: the slope between places close to each other.
        static const float kStep = 0.01;
        float3 t = decode_octahedral(unpack_snorm(v.frame.y));
        float3 up = cross(decode_octahedral(unpack_snorm(v.frame.x)), t);
        float3 along = blown_now(v.object, v.position + t * kStep, v.color).world - b.world;
        float3 across = blown_now(v.object, v.position + up * kStep, v.color).world - b.world;
        float3 turned = cross(along, across);
        if (dot(turned, turned) > 1e-14)
            return lit_at(v, object, place_at(object, b.world), dot(turned, normal) < 0.0 ? -turned : turned, along);
    }
    return lit_at(v, object, place_at(object, b.world), lean_direction(normalize(normal), b.axis), lean_direction(tangent, b.axis));
}
[shader("vertex")]
LitVarying litVertex(Vertex v) {
    return lit_vertex(v, v.position, decode_octahedral(unpack_snorm(v.frame.x)),
                      decode_octahedral(unpack_snorm(v.frame.y)));
}
[shader("vertex")]
LitVarying litSkinnedVertex(Vertex v, [[vk::location(5)]] uint4 joints : ATTR5) {
    Skinning s = blend_joints(objects[v.object].skin, joints);
    float3 normal = decode_octahedral(unpack_snorm(v.frame.x));
    float3 tangent = decode_octahedral(unpack_snorm(v.frame.y));
    turn_frame(s.rows, normal, tangent);
    return lit_vertex(v, transform_rows(s.rows, float4(v.position, 1.0)), normal, tangent);
}

struct Lit {
    float4 color : SV_Target0;
    // For passes that work on the finished picture: x, y: normal, octahedral, z: roughness, w: part of the light from the
    // mirrored direction that reaches the camera.
    float4 surface : SV_Target1;
};

#include "ground.slang"

// Three families of shaders, so that a simple material does not pay for the others.
static const int kPlain = 0;   // glTF, dry
static const int kRich = 1;    // everything of surfaces.slang, and wetness
static const int kLayers = 2;  // a ground, and wetness
static const int kWet = 3;     // glTF in the rain: nearly everything in a wet scene, so it does not carry the rest of kRich
static const int kLeaves = 4;  // kRich for plants alone: they fill the picture

// What the pictures say about one pixel.
struct Look {
    float4 base;
    float metallic;
    float roughness;
    float occluded;
    float2 bumps;        // normal in the space of the surface, before it is turned into the world
    float bumps_up;
    bool has_bumps;
    float height;        // of the finest shape, 0 to 1
    float room;          // for puddles, 0 to 1
};

Look look_at_surface(LitVarying v, float4 uv) {
    Look look;
    look.base = material.base_color * v.color;
    if ((material.flags & kMaterialBaseColorMap) != 0) look.base *= sample_map(base_color_map, 0, uv);
    look.metallic = material.metallic;
    look.roughness = material.roughness;
    if ((material.flags & kMaterialMetallicRoughnessMap) != 0) {
        float4 s = sample_map(metallic_roughness_map, 1, uv);
        look.roughness *= s.g;
        look.metallic *= s.b;
    }
    look.has_bumps = (material.flags & kMaterialNormalMap) != 0;
    look.bumps = 0.0;
    look.bumps_up = 1.0;
    if (look.has_bumps) {
        look.bumps = sample_map(normal_map, 2, uv).xy * 2.0 - 1.0;  // compressed ones have no third number
        look.bumps_up = sqrt(saturate(1.0 - dot(look.bumps, look.bumps)));
        look.bumps *= material.normal_scale;
    }
    look.occluded = 1.0;
    if ((material.flags & kMaterialOcclusionMap) != 0)
        look.occluded = 1.0 + material.occlusion_strength * (sample_map(occlusion_map, 3, uv).r - 1.0);
    look.height = 0.5;
    look.room = 1.0;
    return look;
}
Look look_at_ground(LitVarying v, float4 uv, float camera_distance, float2 sink) {
    Ground g = sample_ground(uv, v.color, camera_distance, sink);
    Look look;
    look.base = material.base_color * g.base;
    look.metallic = 0.0;
    look.roughness = g.roughness * material.roughness;
    look.occluded = g.occlusion;
    look.has_bumps = true;
    look.bumps = g.bumps * material.normal_scale;
    look.bumps_up = sqrt(saturate(1.0 - dot(g.bumps, g.bumps)));
    look.height = g.height;
    look.room = g.room;
    return look;
}
// Much finer pictures on top.
void add_detail(inout Look look, float4 uv) {
    float2 place = material_uv(uv, 0) * material.detail.xy;
    if ((material.flags & kMaterialDetail) != 0) {
        // The picture is in linear numbers here: middle grey is 0.2158.
        float3 picture = detail_map.SampleBias(material_samplers[material.samplers >> 12 & 3], place, frame.mip_bias).rgb;
        look.base.rgb = saturate(look.base.rgb * (picture / 0.2158));
    }
    if ((material.flags & kMaterialDetailNormal) != 0) {
        float2 fine = detail_normal_map.SampleBias(material_samplers[material.samplers >> 10 & 3], place, frame.mip_bias).xy * 2.0 - 1.0;
        look.bumps_up *= sqrt(saturate(1.0 - dot(fine, fine)));
        look.bumps += fine * material.detail.z;
        look.has_bumps = true;
    }
}

struct Axes {
    float3 tangent;      // to the right in the picture
    float3 bitangent;    // to its top
    float3 normal;
    bool good;
};
Axes axes_of(LitVarying v, float3 flat_normal, bool front) {
    Axes a;
    a.normal = flat_normal;
    a.tangent = v.tangent.xyz - flat_normal * dot(v.tangent.xyz, flat_normal);
    a.good = dot(a.tangent, a.tangent) > 1e-12;
    a.tangent = a.good ? normalize(a.tangent) : float3(1, 0, 0);
    a.bitangent = cross(flat_normal, a.tangent) * v.tangent.w * (front ? 1.0 : -1.0);
    return a;
}
float3 bump(Axes a, Look look) {
    if (!look.has_bumps || !a.good) return a.normal;
    return normalize(a.tangent * look.bumps.x + a.bitangent * look.bumps.y + a.normal * max(look.bumps_up, 0.01));
}

// A clear bulge with the iris at its bottom. Changes the place in the picture, and gives the normals of both layers.
struct Iris {
    float inside;        // 1 on the iris, 0 on the white
    float shade;         // dark rim
    float2 uv;
    float3 bottom;       // normal of the iris, which is hollow
    float3 top;          // normal of the clear layer
};
Iris iris_at(float2 uv, Axes a, float3 to_camera) {
    Iris i;
    float2 place = (uv - material.iris.xy) / material.iris.z;
    float radius = length(place);
    i.inside = 1.0 - smoothstep(0.92, 1.04, radius);
    float band = smoothstep(0.72, 1.0, radius) * (1.0 - smoothstep(1.0, 1.22, radius));
    i.shade = 1.0 - material.iris_rim * 0.8 * band;
    float3 outside = a.tangent * place.x - a.bitangent * place.y;
    float bulge = min(radius, 1.0);
    i.top = normalize(a.normal + outside * (0.35 * i.inside));
    i.bottom = normalize(a.normal - outside * (0.55 * i.inside));
    if (radius < 1.0) {
        float3 local = float3(dot(to_camera, a.tangent), dot(to_camera, a.bitangent), max(dot(to_camera, a.normal), 0.05));
        float3 ray = refract(-normalize(local), float3(0, 0, 1), 1.0 / 1.336);
        place += float2(ray.x, -ray.y) / max(-ray.z, 0.2) * material.iris.w * (1.0 - bulge * bulge);
        radius = max(length(place), 1e-4);
        // The pupil of the picture ends at about a third of the iris.
        float wanted = pow(min(radius, 1.0), log(0.35) / log(0.35 * material.pupil));
        if (radius < 1.0) place *= wanted / radius;
    }
    i.uv = material.iris.xy + place * material.iris.z;
    return i;
}

// How far the picture moves until the view has gone down by the whole height_scale. `at`: place in the picture.
float2 sink_of(LitVarying v, float2 at, float3 normal, float3 to_camera, float camera_distance) {
    float fade = saturate(1.0 - camera_distance / 18.0);
    float down = dot(to_camera, normal);
    if (fade <= 0.0 || down < 0.05) return 0.0;
    // How far the picture moves for each metre on the surface.
    float2 dx = ddx(at), dy = ddy(at);
    float3 px = ddx(v.world), py = ddy(v.world);
    float det = dx.x * dy.y - dx.y * dy.x;
    if (abs(det) < 1e-14) return 0.0;
    float3 per_u = (px * dy.y - py * dx.y) / det, per_v = (py * dx.x - px * dy.x) / det;
    float3 way = (normal * down - to_camera) / down * (material.height_scale * fade);
    return float2(dot(way, per_u) / max(dot(per_u, per_u), 1e-8), dot(way, per_v) / max(dot(per_v, per_v), 1e-8));
}
// The place in the pictures that is really seen when the surface is not flat: walks along the view into the height.
float4 walk_into(LitVarying v, float4 uv, Axes a, float3 to_camera, float camera_distance) {
    float down = dot(to_camera, a.normal);
    float2 at = material_uv(uv, 8);
    float2 whole = sink_of(v, at, a.normal, to_camera, camera_distance);
    if (all(whole == 0.0)) return uv;
    int steps = int(lerp(20.0, 7.0, down)) / (weather.detail == 1 ? 2 : 1);
    SamplerState s = material_samplers[material.samplers >> 16 & 3];
    float level = height_map.CalculateLevelOfDetail(s, at);
    float last_gap = 0.0, gap = 0.0, t = 0.0;
    float dt = 1.0 / float(steps);
    [loop] for (int i = 0; i <= steps; ++i) {
        t = float(i) * dt;
        last_gap = gap;
        gap = t - (1.0 - height_map.SampleLevel(s, at + whole * t, level).r);
        if (gap >= 0.0) break;
    }
    if (t > 0.0) t -= dt * saturate(gap / max(gap - last_gap, 1e-5));
    float2 moved = whole * t;
    // Back to the coordinates of the mesh, which all pictures start from.
    float2 mesh = float2(material.uv_x.x * moved.x + material.uv_y.x * moved.y, material.uv_x.y * moved.x + material.uv_y.y * moved.y) /
                  float2(max(dot(float2(material.uv_x.x, material.uv_y.x), float2(material.uv_x.x, material.uv_y.x)), 1e-8),
                         max(dot(float2(material.uv_x.y, material.uv_y.y), float2(material.uv_x.y, material.uv_y.y)), 1e-8));
    return uv + mesh.xyxy;
}

// --- wetness ---

// 1 below the open sky, 0 below a roof.
float open_to_sky(float3 world, float3 normal) {
    if (weather.cover_shape.x <= 0.0) return 1.0;
    float texel = weather.cover_shape.y;
    float3 place = mul(weather.cover, float4(world + normal * texel + float3(0, 0.12 + texel, 0), 1.0)).xyz;
    float2 edge = min(place.xy, 1.0 - place.xy);
    if (min(edge.x, edge.y) < 0.01) return 1.0;
    // Drops do not fall in a straight line, so the border is soft and uneven.
    float open = 0.0;
    float2 wander = (float2(value_noise(world.xz * 2.7), value_noise(world.xz * 2.7 + 31.0)) - 0.5) * 0.35 / (texel * weather.cover_shape.w);
    float step_ = 1.3 / weather.cover_shape.w;
    static const float2 kPlaces[4] = { float2(-1, -1), float2(1, -1), float2(-1, 1), float2(1, 1) };
    for (uint i = 0; i < 4; ++i)
        open += cover_map.SampleCmpLevelZero(shadow_sampler, place.xy + wander + kPlaces[i] * step_, place.z) * 0.25;
    return open;
}

// Water fills the pores: they reflect less light, and the surface gets smooth. In low places it stands above it.
// Returns how much of the pixel is standing water.
float make_wet(inout Look look, inout float3 normal, float3 flat_normal, float3 world, float own, uint kind) {
    float open = weather.wetness > 0.0 || weather.puddles > 0.0 ? open_to_sky(world, flat_normal) : 0.0;
    float wet = max(own, weather.wetness * open);
    if (wet <= 0.0) return 0.0;
    float porosity = material.porosity;
    if (porosity < 0.0) {
        porosity = saturate((look.roughness - 0.35) / 0.5);
        // Water runs off from leaves and skin.
        if (kind == kFoliage || kind == kSkin || kind == kEye) porosity *= 0.2;
    }
    porosity *= 1.0 - look.metallic;
    float standing = 0.0, edge = 0.0;
    float level = saturate(flat_normal.y * 12.0 - 11.0);
    float amount = weather.puddles * material.puddles * look.room * open * level;
    if (amount > 0.0) {
        // Large hollows of the ground, and in them the small ones of the picture.
        float hollow = value_noise(world.xz * 0.45) * 0.62 + value_noise(world.xz * 1.3 + 7.0) * 0.38;
        float over = amount * 0.8 - 0.06 - lerp(hollow, look.height, 0.35);
        standing = smoothstep(0.0, 0.06, over);
        edge = smoothstep(-0.07, 0.0, over);
        wet = max(wet, smoothstep(-0.25, 0.0, over));
    }
    look.base.rgb *= lerp(1.0, lerp(0.92, 0.42, porosity), wet);
    // A film of water follows every grain, so what is rough stays rough. Only next to standing water it gets smooth.
    look.roughness = lerp(look.roughness, max(look.roughness * lerp(0.62, 0.78, porosity), 0.18), wet);
    look.roughness = lerp(look.roughness, min(look.roughness, 0.3), edge);
    if (standing > 0.0) {
        look.base.rgb *= 1.0 - 0.45 * standing;
        look.roughness = lerp(look.roughness, 0.05, standing);
        look.occluded = lerp(look.occluded, 1.0, standing);
        float2 rings = rain_rings(world.xz, weather.wind.time, weather.rain);
        normal = normalize(lerp(normal, normalize(float3(-rings.x, 1.0, -rings.y)), standing));
    }
    return standing;
}

// --- all light on a pixel ---

// KHR_lights_punctual: falls with the square of the distance, and to 0 at the range.
float strength_of(Light light, float3 to_light, float distance2) {
    float strength = saturate(1.0 - square(distance2 / square(light.range))) / max(distance2, 1e-4);
    if (light.spot_scale > 0.0) {
        float cone = saturate(-dot(light.direction, to_light) * light.spot_scale + light.spot_offset);
        strength *= cone * cone;
    }
    return strength;
}

float3 sun_and_lamps(LitVarying v, Surface surface, float3 flat_normal, Near near) {
    float3 color = 0.0;
    float3 normal = surface.normal;
    bool shadows = (v.flags & kObjectReceivesShadows) != 0;
    for (uint i = 0; i < frame.directional_count; ++i) {
        float3 to_light = frame.directional[i].direction.xyz;
        float cosine = dot(normal, to_light);
        if (cosine <= 0.0) continue;
        float visible = 1.0;
        if (shadows && frame.directional[i].direction.w > 0.0)
            visible = min(sun_shadow(v.world, flat_normal, to_light), near.sun);
        if (visible > 0.0) color += frame.directional[i].color.rgb * (visible * cosine) * reflect_light(surface, to_light, cosine);
    }
    if (frame.light_count == 0) return color;
    float depth = dot(v.world - frame.camera.xyz, frame.forward.xyz);
    uint cluster = cluster_of(v.position.xy, depth);
    if (cluster == ~0u) return color;
    uint place = cluster * (frame.cluster_count.w + 1);
    uint count = clusters[place];
    for (uint n = 0; n < count; ++n) {
        Light light = lights[clusters[place + 1 + n]];
        float3 to_light = light.position - v.world;
        float distance2 = dot(to_light, to_light);
        if (distance2 >= light.range * light.range) continue;
        float distance = sqrt(distance2);
        to_light /= max(distance, 1e-4);
        float cosine = dot(normal, to_light);
        if (cosine <= 0.0) continue;
        float strength = strength_of(light, to_light, distance2);
        if (strength <= 0.0) continue;
        if (shadows) strength *= local_shadow(light, v.world, flat_normal, to_light, distance);
        if (strength > 0.0) color += light.color * (strength * cosine) * reflect_light(surface, to_light, cosine);
    }
    return color;
}

// The same for surfaces that light also reaches from behind. The shadow is then asked on the side of the light.
float3 sun_and_lamps_rich(LitVarying v, Surface surface, Rich rich, float3 flat_normal, Near near) {
    float3 color = 0.0;
    float limit = rich_limit(rich);
    bool shadows = (v.flags & kObjectReceivesShadows) != 0;
    float inside = rich.kind == kSkin ? 0.012 : rich.kind == kHair ? 0.01 : 0.0;  // metres that light goes through anyway
    for (uint i = 0; i < frame.directional_count; ++i) {
        float3 to_light = frame.directional[i].direction.xyz;
        float cosine = dot(surface.normal, to_light), flat_cosine = dot(flat_normal, to_light);
        if (max(cosine, flat_cosine) <= limit) continue;
        float visible = 1.0;
        if (shadows && frame.directional[i].direction.w > 0.0) {
            bool behind = flat_cosine < 0.0;
            float3 side = behind ? -flat_normal : flat_normal;
            visible = sun_shadow(v.world + to_light * (behind || rich.kind == kHair ? inside : 0.0), side, to_light);
            // Skin gets darker with each millimetre; two looks are enough for a soft end.
            if (behind && rich.kind == kSkin) visible = 0.5 * (visible + sun_shadow(v.world + to_light * 0.004, side, to_light));
            if (!behind) visible = min(visible, near.sun);
        }
        color += frame.directional[i].color.rgb * reflect_rich(rich, surface, to_light, cosine, flat_cosine, visible);
    }
    if (frame.light_count == 0) return color;
    float depth = dot(v.world - frame.camera.xyz, frame.forward.xyz);
    uint cluster = cluster_of(v.position.xy, depth);
    if (cluster == ~0u) return color;
    uint place = cluster * (frame.cluster_count.w + 1);
    uint count = clusters[place];
    for (uint n = 0; n < count; ++n) {
        Light light = lights[clusters[place + 1 + n]];
        float3 to_light = light.position - v.world;
        float distance2 = dot(to_light, to_light);
        if (distance2 >= light.range * light.range) continue;
        float distance = sqrt(distance2);
        to_light /= max(distance, 1e-4);
        float cosine = dot(surface.normal, to_light), flat_cosine = dot(flat_normal, to_light);
        if (max(cosine, flat_cosine) <= limit) continue;
        float strength = strength_of(light, to_light, distance2);
        if (strength <= 0.0) continue;
        float visible = 1.0;
        if (shadows) {
            bool behind = flat_cosine < 0.0;
            visible = local_shadow(light, v.world + to_light * (behind ? inside : 0.0), behind ? -flat_normal : flat_normal, to_light, distance);
        }
        color += light.color * strength * reflect_rich(rich, surface, to_light, cosine, flat_cosine, visible);
    }
    return color;
}

// What reflect_rich needs, from the material and the pixel.
Rich rich_of(LitVarying v, float4 uv, Look look, Axes axes, float3 flat_normal, inout Surface surface, Iris iris, uint kind) {
    Rich r;
    r.kind = kind;
    r.albedo = look.base.rgb;
    r.soft_normal = flat_normal;
    r.spread = 0.0;
    r.through = 0.0;
    r.through_sky = 0.8;
    r.strand = axes.tangent;
    r.second = material.scatter.rgb;
    r.strand_alpha = max(square(look.roughness), 0.03);
    r.behind = 0.0;
    r.sheen = 0.0;
    r.sheen_roughness = clamp(material.sheen.w, 0.2, 1.0);
    r.sheen_missing = 1.0;
    r.coat = material.clear_coat;
    r.coat_alpha = max(square(material.clear_coat_roughness), 0.002);
    r.coat_normal = flat_normal;

    float through = material.detail.w;
    if ((material.flags & kMaterialTranslucencyMap) != 0) through *= sample_map(translucency_map, 7, uv).r;
    if (r.kind == kSkin) {
        // Light goes some millimetres through skin. On a cheek that is nothing, around a finger or the nose it is much.
        float curve = length(fwidth(flat_normal)) / max(length(fwidth(v.world)), 1e-6);  // 1 / metres
        float far = 0.05 + curve * 0.011;
        r.spread = material.scatter.w * sqrt(material.scatter.rgb) * min(far / (1.0 + far), 0.6);
        r.through = material.scatter.rgb * sqrt(max(look.base.rgb, 0.0)) * through;
        // The shadow map knows how thick a body is towards the sun, but nobody knows it towards the sky.
        r.through_sky = (material.flags & kMaterialTranslucencyMap) != 0 ? 0.35 : 0.0;
        surface.specular *= 0.7;  // skin reflects 2.8%
    } else if (r.kind == kEye) {
        r.spread = float3(0.35, 0.2, 0.16);
        r.coat = 1.0;
        r.coat_alpha = 0.0045;
        r.coat_normal = iris.top;
        surface.normal = r.soft_normal = iris.bottom;
        surface.diffuse = look.base.rgb;
        surface.specular = surface.single = surface.multiple = 0.0;
    } else if (r.kind == kHair) {
        r.behind = through;
        r.strand = (material.flags & kMaterialStrandsAlongU) != 0 ? axes.tangent : -axes.bitangent;
        r.strand = normalize(r.strand + flat_normal * (material.strand_shift * 0.35));
    } else {
        // The tint changes the colour and not the strength. A leaf lets about as much light through as it throws back.
        float3 tint = material.scatter.rgb / max(max(material.scatter.r, material.scatter.g), max(material.scatter.b, 1e-3));
        r.through = look.base.rgb * tint * (through * 1.5);
        surface.diffuse *= 1.0 - 0.35 * through;
        if (r.kind == kFoliage) {
            // The shine of single blades that point everywhere, not of a lawn as smooth as its bent normals say.
            float dull = 0.6 - 0.4 * material.normal_up;
            surface.specular *= dull;
            surface.single *= dull;
        }
    }
    if (r.kind == kCloth && any(material.sheen.rgb > 0.0)) {
        r.sheen = material.sheen.rgb;
        float most = max(max(r.sheen.x, r.sheen.y), r.sheen.z);
        r.sheen_missing = 1.0 - most * sheen_from_sky(surface.normal_view, r.sheen_roughness);
    }
    return r;
}

// Light from the sky on what the model of glTF does not have. `below`: the light so far, which a clear layer weakens.
float3 sky_on_rich(Rich r, Surface s, float3 flat_normal, Near near, float occluded, inout float mirrored_part,
                   float3 below, inout float4 target) {
    float3 color = 0.0;
    if (r.kind == kSkin) {
        // Red light also reaches the bottom of small hollows.
        float3 sky_light = diffuse_cube.SampleLevel(smooth_sampler, near.open, 0).rgb;
        float3 lifted = pow(max(occluded, 0.02), 1.0 / (1.0 + 3.0 * r.spread)) - max(occluded, 0.02);
        color += frame.ambient.rgb * s.diffuse * sky_light * lifted;
    }
    if (any(r.through > 0.0))
        color += frame.ambient.rgb * r.through * diffuse_cube.SampleLevel(smooth_sampler, -s.normal, 0).rgb * (occluded * r.through_sky);
    if (any(r.sheen > 0.0))
        color += frame.ambient.rgb * r.sheen * diffuse_cube.SampleLevel(smooth_sampler, s.normal, 0).rgb *
                 (sheen_from_sky(s.normal_view, r.sheen_roughness) * occluded);
    if (r.coat > 0.0) {
        float normal_view = max(dot(r.coat_normal, s.to_camera), 1e-3);
        float roughness = sqrt(r.coat_alpha);
        float2 table = brdf_table.SampleLevel(smooth_sampler, float2(normal_view, roughness), 0);
        float part = r.coat * (0.04 * table.x + table.y);
        float3 mirrored = reflect(-s.to_camera, r.coat_normal);
        float horizon = square(saturate(1.0 + dot(mirrored, flat_normal)));
        float open = saturate(pow(normal_view + occluded, exp2(-16.0 * r.coat_alpha - 1.0)) - 1.0 + occluded) * horizon;
        color -= below * part;
        color += frame.ambient.rgb * specular_cube.SampleLevel(smooth_sampler, mirrored, roughness * frame.ambient.w).rgb * (part * open);
        mirrored_part = mirrored_part * (1.0 - part);
        if (r.coat > 0.5) {
            mirrored_part = part * open;
            target.xyz = float3(encode_octahedral(r.coat_normal), roughness);
        }
    }
    return color;
}

Lit lit<let family : int>(LitVarying v, bool front) {
    const bool rich_family = family == kRich || family == kLeaves;
    const uint kind = family == kLeaves ? kFoliage : family == kRich ? material.kind : 0;
    Lit result;
    result.color = float4(1, 0, 1, 1);
    result.surface = float4(0, 0, 1, 0);
    if ((material.flags & kMaterialMissing) != 0) return result;
    if ((v.flags & kObjectMirrored) != 0) front = !front;  // a mirror turns the triangles round

    // The side that faces the camera.
    float3 flat_normal = normalize(v.normal) * (front ? 1.0 : -1.0);
    float3 to_camera = frame.camera.w > 0.0 ? -frame.forward.xyz : normalize(frame.camera.xyz - v.world);
    Axes axes = axes_of(v, flat_normal, front);
    float4 uv = v.uv;
    Iris iris = {};
    Look look;
    if (family == kLayers) {
        float away = distance(v.world, frame.camera.xyz);
        float2 sink = 0.0;
        if (weather.detail > 0 && material.height_scale > 0.0) sink = sink_of(v, material_uv(uv, 0), flat_normal, to_camera, away);
        look = look_at_ground(v, uv, away, sink);
    } else if (rich_family) {
        if (weather.detail > 0 && (material.flags & kMaterialHeightMap) != 0 && material.height_scale > 0.0 && axes.good)
            uv = walk_into(v, uv, axes, to_camera, distance(v.world, frame.camera.xyz));
        if (kind == kEye) {
            iris = iris_at(material_uv(uv, 0), axes, to_camera);
            look = look_at_surface(v, uv);
            look.base = material.base_color * v.color;
            if ((material.flags & kMaterialBaseColorMap) != 0)
                look.base *= base_color_map.SampleBias(material_samplers[material.samplers & 3], iris.uv, frame.mip_bias);
            look.base.rgb *= iris.shade;
        } else {
            look = look_at_surface(v, uv);
        }
        if ((material.flags & kMaterialHeightMap) != 0)
            look.height = height_map.SampleBias(material_samplers[material.samplers >> 16 & 3], material_uv(uv, 8), frame.mip_bias).r;
        add_detail(look, uv);
    } else {
        look = look_at_surface(v, uv);
    }
    if (family != kLayers) {  // a ground has no holes
        bool holes = (material.flags & (kMaterialMask | kMaterialHashed)) != 0;
        if (holes && is_hole(look.base.a, v.uv, v.position.xy, true)) discard;
        if (is_gone(v.part, v.position.xy)) discard;
    }

    float3 normal = bump(axes, look);
    float standing = 0.0;
    if (family != kPlain) {
        if (kind == kFoliage) normal = normalize(lerp(normal, float3(0, 1, 0), material.normal_up) + flat_normal * 1e-3);
        standing = make_wet(look, normal, flat_normal, v.world, v.wetness, kind);
    }
    bool solid = (material.flags & kMaterialBlend) == 0 || (v.flags & kObjectDecal) != 0;
    Near near = near_surface(v.position.xy, normal, solid);
    // Leaves take less light away from each other than stones do.
    if (kind == kFoliage) near.occlusion = lerp(near.occlusion, 1.0, 0.5 * material.detail.w);
    float occluded = min(look.occluded, near.occlusion);
    float3 emissive = material.emissive * frame.forward.w;
    if ((material.flags & kMaterialEmissiveMap) != 0) emissive *= sample_map(emissive_map, 4, v.uv).rgb;

    // Small bumps that fall between the pixels make a surface rougher instead of making it glitter (Tokuyoshi 2019).
    float3 dx = ddx(normal), dy = ddy(normal);
    float spread = min(0.5 * (dot(dx, dx) + dot(dy, dy)), 0.18);
    float roughness = clamp(look.roughness, 0.045, 1.0);
    float alpha = min(sqrt(square(square(roughness)) + spread), 1.0);

    float normal_view = max(dot(normal, to_camera), 1e-3);
    float2 table = brdf_table.SampleLevel(smooth_sampler, float2(normal_view, sqrt(alpha)), 0);
    Surface surface = make_surface(look.base.rgb, look.metallic, alpha, normal, to_camera, normal_view, table);

    float3 color = emissive;
    float mirrored_part;
    result.surface = float4(encode_octahedral(normal), sqrt(alpha), 0.0);
    if (!rich_family) {
        color += sun_and_lamps(v, surface, flat_normal, near);
        color += light_of_sky(surface, flat_normal, near, occluded, mirrored_part);
    } else {
        Rich rich = rich_of(v, uv, look, axes, flat_normal, surface, iris, kind);
        color += sun_and_lamps_rich(v, surface, rich, flat_normal, near);
        color += light_of_sky(surface, flat_normal, near, occluded, mirrored_part) * rich.sheen_missing;
        color += sky_on_rich(rich, surface, flat_normal, near, occluded, mirrored_part, color, result.surface);
    }

    float4 fog = fog_between(v.world, v.position.xy);
    color = color * fog.a + fog.rgb;
    result.color = float4(min(color, 60000.0), (material.flags & kMaterialBlend) != 0 ? saturate(look.base.a) : 1.0);
    result.surface.w = mirrored_part * fog.a;
    return result;
}

// Each family alone and with the target for passes after it; the second pair for surfaces with holes.
[shader("fragment")]
[earlydepthstencil]
float4 litFragment(LitVarying v, bool front : SV_IsFrontFace) : SV_Target { return lit<kPlain>(v, front).color; }
[shader("fragment")]
float4 litMaskFragment(LitVarying v, bool front : SV_IsFrontFace) : SV_Target { return lit<kPlain>(v, front).color; }
[shader("fragment")]
[earlydepthstencil]
Lit litSurfaceFragment(LitVarying v, bool front : SV_IsFrontFace) { return lit<kPlain>(v, front); }
[shader("fragment")]
Lit litMaskSurfaceFragment(LitVarying v, bool front : SV_IsFrontFace) { return lit<kPlain>(v, front); }
[shader("fragment")]
[earlydepthstencil]
float4 richFragment(LitVarying v, bool front : SV_IsFrontFace) : SV_Target { return lit<kRich>(v, front).color; }
[shader("fragment")]
float4 richMaskFragment(LitVarying v, bool front : SV_IsFrontFace) : SV_Target { return lit<kRich>(v, front).color; }
[shader("fragment")]
[earlydepthstencil]
Lit richSurfaceFragment(LitVarying v, bool front : SV_IsFrontFace) { return lit<kRich>(v, front); }
[shader("fragment")]
Lit richMaskSurfaceFragment(LitVarying v, bool front : SV_IsFrontFace) { return lit<kRich>(v, front); }
[shader("fragment")]
[earlydepthstencil]
float4 wetFragment(LitVarying v, bool front : SV_IsFrontFace) : SV_Target { return lit<kWet>(v, front).color; }
[shader("fragment")]
float4 wetMaskFragment(LitVarying v, bool front : SV_IsFrontFace) : SV_Target { return lit<kWet>(v, front).color; }
[shader("fragment")]
[earlydepthstencil]
Lit wetSurfaceFragment(LitVarying v, bool front : SV_IsFrontFace) { return lit<kWet>(v, front); }
[shader("fragment")]
Lit wetMaskSurfaceFragment(LitVarying v, bool front : SV_IsFrontFace) { return lit<kWet>(v, front); }
[shader("fragment")]
float4 leavesMaskFragment(LitVarying v, bool front : SV_IsFrontFace) : SV_Target { return lit<kLeaves>(v, front).color; }
[shader("fragment")]
Lit leavesMaskSurfaceFragment(LitVarying v, bool front : SV_IsFrontFace) { return lit<kLeaves>(v, front); }
[shader("fragment")]
[earlydepthstencil]
float4 groundFragment(LitVarying v, bool front : SV_IsFrontFace) : SV_Target { return lit<kLayers>(v, front).color; }
[shader("fragment")]
[earlydepthstencil]
Lit groundSurfaceFragment(LitVarying v, bool front : SV_IsFrontFace) { return lit<kLayers>(v, front); }

// --- decals ---

// A picture that is thrown onto the solid things in a box, along its y axis. It gets the same light as they do.
struct DecalVarying {
    float4 position : SV_Position;
    nointerpolation uint object : TEXCOORD0;
};
[shader("vertex")]
DecalVarying decalVertex(SolidVertex v) {
    DecalVarying output;
    output.position = place(objects[v.object], v.position).clip;
    output.object = v.object;
    return output;
}
float3 world_at(int2 pixel) {
    pixel = clamp(pixel, 0, int2(frame.size.xy) - 1);
    float2 uv = (float2(pixel) + 0.5) * frame.size.zw;
    float4 p = mul(frame.inverse_view_projection,
                   float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, max(scene_depth.Load(int3(pixel, 0)), 1e-7), 1.0));
    return p.xyz / p.w;
}
Lit decal(DecalVarying d) {
    Object object = objects[d.object];
    int2 pixel = int2(d.position.xy);
    float3 world = world_at(pixel);
    float3 inside = transform_rows(object.previous, float4(world, 1.0));  // -0.5 to 0.5
    bool outside = any(abs(inside) > 0.5) || scene_depth.Load(int3(pixel, 0)) <= 0.0;
    // The normal of the thing below, from the neighbours that are closest to this pixel.
    float3 left = world - world_at(pixel - int2(1, 0)), right = world_at(pixel + int2(1, 0)) - world;
    float3 above = world - world_at(pixel - int2(0, 1)), below_ = world_at(pixel + int2(0, 1)) - world;
    float3 along = dot(left, left) < dot(right, right) ? left : right;
    float3 down = dot(above, above) < dot(below_, below_) ? above : below_;
    float3 normal = normalize(cross(down, along) + 1e-12);

    LitVarying v;
    v.position = d.position;
    v.world = world;
    v.normal = normal;
    v.tangent = float4(normalize(float3(object.world[0].x, object.world[1].x, object.world[2].x)), 1.0);
    v.uv = float4(inside.xz + 0.5, inside.xz + 0.5);
    v.color = object.color;
    v.flags = object.flags;
    v.part = 1.0;
    v.wetness = object.wetness;
    // Not on what stands across its direction, and softly at both ends of the box.
    float3 up = normalize(float3(object.world[0].y, object.world[1].y, object.world[2].y));
    float shown = smoothstep(object.level_start, object.level_start + 0.25, dot(normal, up)) * saturate(5.0 - 10.0 * abs(inside.y));
    if (object.fade_end > 0.0) shown *= saturate((object.fade_end - distance(world, frame.camera.xyz)) * object.fade_scale);
    if (outside || shown <= 0.0) discard;
    Lit result = lit<kRich>(v, true);
    result.color.a *= shown;
    result.surface = 0.0;  // added to what is there
    return result;
}
[shader("fragment")]
float4 decalFragment(DecalVarying v) : SV_Target { return decal(v).color; }
[shader("fragment")]
Lit decalSurfaceFragment(DecalVarying v) { return decal(v); }

// --- the background ---

[shader("vertex")]
Fullscreen skyVertex(uint vertex : SV_VertexID) { return fullscreen_triangle(vertex, 0.0); }

float4 sky_color(Fullscreen v) {
    float3 direction = frame.forward.xyz;
    float2 clip = float2(v.uv.x * 2.0 - 1.0, 1.0 - v.uv.y * 2.0);
    if (frame.camera.w == 0.0) {
        float4 near_point = mul(frame.inverse_view_projection, float4(clip, 1.0, 1.0));
        direction = normalize(near_point.xyz / near_point.w - frame.camera.xyz);
    }
    // Angle between two pixels.
    float radians = 2.0 * frame.size.w / max(abs(frame.projection[1][1]), 1e-3);
    float3 color = sky_radiance(sky, sky_picture, sky_sampler, direction, radians) * frame.forward.w;
    color = clouds_before(color, direction, radians);
    return float4(min(apply_fog_to_sky(color, direction, v.position.xy), 60000.0), 1.0);
}
[shader("fragment")]
float4 skyFragment(Fullscreen v) : SV_Target { return sky_color(v); }
[shader("fragment")]
Lit skySurfaceFragment(Fullscreen v) {
    Lit result;
    result.color = sky_color(v);
    result.surface = float4(0, 0, 1, 0);
    return result;
}

// All geometry: shadow maps, depth and motion before the lighting, and the lit picture.
#include "common.slang"
#include "brdf.slang"
#include "sky.slang"

struct Push {
    float4x4 view_projection;
};
[[vk::push_constant]] ConstantBuffer<Push> push : register(b0, space0);

// --- space1: the frame ---
ConstantBuffer<Frame> frame : register(b0, space1);
StructuredBuffer<Object> objects : register(t0, space1);
StructuredBuffer<float4> skins : register(t1, space1);
// Linear or nearest filter (bit 0), repeat or clamp (bit 1).
SamplerState material_samplers[4] : register(s0, space1);

// --- space2: the material ---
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
    uint unused;
};
ConstantBuffer<Material> material : register(b0, space2);
Texture2D<float4> base_color_map : register(t0, space2);
Texture2D<float4> metallic_roughness_map : register(t1, space2);
Texture2D<float4> normal_map : register(t2, space2);
Texture2D<float4> occlusion_map : register(t3, space2);
Texture2D<float4> emissive_map : register(t4, space2);

// --- space3: light ---
StructuredBuffer<Light> lights : register(t0, space3);
StructuredBuffer<uint> clusters : register(t1, space3);
StructuredBuffer<ShadowView> shadow_views : register(t2, space3);
Texture2DArray<float> sun_shadows : register(t3, space3);
Texture2D<float> local_shadows : register(t4, space3);
Texture2D<float> occlusion : register(t5, space3);
TextureCube<float4> specular_cube : register(t6, space3);
TextureCube<float4> diffuse_cube : register(t7, space3);
Texture2D<float2> brdf_table : register(t8, space3);
Texture2D<float4> sky_picture : register(t9, space3);
ConstantBuffer<Sky> sky : register(b0, space3);
SamplerComparisonState shadow_sampler : register(s0, space3);
SamplerState smooth_sampler : register(s1, space3);
SamplerState sky_sampler : register(s2, space3);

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

// The same operations in every pass, so that the depth of a pixel is always the same number.
struct Placed {
    precise float3 world;
    precise float4 clip;
};
Placed place(Object object, float3 position) {
    Placed p;
    p.world = transform_rows(object.world, float4(position, 1.0));
    p.clip = mul(push.view_projection, float4(p.world, 1.0));
    return p;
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

// --- shadow maps and depth ---

// Without holes only positions are needed; the "Mask" versions also read what decides about the holes.

struct SolidVertex {
    [[vk::location(0)]] float3 position : ATTR0;
    [[vk::location(4)]] uint object : ATTR4;
};
struct MaskVertex {
    [[vk::location(0)]] float3 position : ATTR0;
    [[vk::location(2)]] uint color : ATTR2;
    [[vk::location(3)]] float4 uv : ATTR3;
    [[vk::location(4)]] uint object : ATTR4;
};
float vertex_alpha(uint object, uint color) { return objects[object].color.a * float(color >> 24) / 255.0; }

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
    float alpha : TEXCOORD1;
};
DepthVarying depth_mask(MaskVertex v, float3 position) {
    DepthVarying output;
    output.position = place(objects[v.object], position).clip;
    output.uv = v.uv;
    output.alpha = vertex_alpha(v.object, v.color);
    return output;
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
[shader("fragment")]
void depthMaskFragment(DepthVarying v) {
    if (base_alpha(v.uv, v.alpha) < material.alpha_cutoff) discard;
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
    float alpha : TEXCOORD1;
};
MotionVarying moved(uint index, float3 position, float3 previous) {
    Object object = objects[index];
    Placed p = place(object, position);
    MotionVarying output;
    output.position = p.clip;
    output.motion.now = mul(frame.steady_view_projection, float4(p.world, 1.0)).xyw;
    float3 old = transform_rows(object.previous, float4(previous, 1.0));
    output.motion.before = mul(frame.previous_steady_view_projection, float4(old, 1.0)).xyw;
    return output;
}
MotionMaskVarying moved_mask(MaskVertex v, float3 position, float3 previous) {
    MotionVarying m = moved(v.object, position, previous);
    MotionMaskVarying output;
    output.position = m.position;
    output.motion = m.motion;
    output.uv = v.uv;
    output.alpha = vertex_alpha(v.object, v.color);
    return output;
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
    if (base_alpha(v.uv, v.alpha) < material.alpha_cutoff) discard;
    return motion_of(v.motion);
}

// --- shadows ---

// Tent filters made of few bilinear comparisons (Castano, "Shadow Mapping Summary"). No noise, so the edges stand
// still. `low` and `high` limit the place, for tiles of an atlas.
struct Tent {
    float4 position;  // u of the samples
    float4 weight;
    int count;
    float sum;
};
Tent tent(float place, float size, uint filter, out float base) {
    float scaled = place * size;
    float cell = floor(scaled + 0.5);
    float s = scaled + 0.5 - cell;
    base = (cell - 0.5) / size;
    Tent t;
    if (filter == 1) {
        t.weight = float4(3.0 - 2.0 * s, 1.0 + 2.0 * s, 0, 0);
        t.position = float4((2.0 - s) / t.weight.x - 1.0, s / t.weight.y + 1.0, 0, 0);
        t.count = 2;
        t.sum = 4.0;
    } else {
        t.weight = float4(4.0 - 3.0 * s, 7.0, 1.0 + 3.0 * s, 0);
        t.position = float4((3.0 - 2.0 * s) / t.weight.x - 2.0, (3.0 + s) / 7.0, s / t.weight.z + 2.0, 0);
        t.count = 3;
        t.sum = 12.0;
    }
    return t;
}
float filter_sun(int layer, float3 place) {
    if (frame.shadow_filter == 0)
        return sun_shadows.SampleCmpLevelZero(shadow_sampler, float3(place.xy, layer), place.z);
    float base_x, base_y;
    Tent x = tent(place.x, frame.sun_shadow_size, frame.shadow_filter, base_x);
    Tent y = tent(place.y, frame.sun_shadow_size, frame.shadow_filter, base_y);
    float light = 0;
    for (int j = 0; j < y.count; ++j) {
        for (int i = 0; i < x.count; ++i) {
            float2 uv = float2(base_x, base_y) + float2(x.position[i], y.position[j]) / frame.sun_shadow_size;
            light += x.weight[i] * y.weight[j] *
                     sun_shadows.SampleCmpLevelZero(shadow_sampler, float3(uv, layer), place.z);
        }
    }
    return light / (x.sum * y.sum);
}
float filter_local(float3 place, float4 area) {
    if (frame.shadow_filter == 0)
        return local_shadows.SampleCmpLevelZero(shadow_sampler, clamp(place.xy, area.xy, area.zw), place.z);
    float base_x, base_y;
    Tent x = tent(place.x, frame.local_shadow_size, frame.shadow_filter, base_x);
    Tent y = tent(place.y, frame.local_shadow_size, frame.shadow_filter, base_y);
    float light = 0;
    for (int j = 0; j < y.count; ++j) {
        for (int i = 0; i < x.count; ++i) {
            float2 uv = float2(base_x, base_y) + float2(x.position[i], y.position[j]) / frame.local_shadow_size;
            light += x.weight[i] * y.weight[j] *
                     local_shadows.SampleCmpLevelZero(shadow_sampler, clamp(uv, area.xy, area.zw), place.z);
        }
    }
    return light / (x.sum * y.sum);
}

// The place that is looked up moves away from the surface, by the size of a shadow pixel and more for light that comes
// in flat. That avoids surfaces that shade themselves; the shadow stays attached to its object.
float3 shadow_offset(float3 normal, float3 to_light, float texel) {
    float cosine = saturate(dot(normal, to_light));
    float sine = sqrt(1.0 - cosine * cosine);
    return normal * (texel * (0.6 + float(frame.shadow_filter) * 0.7) * sine) + to_light * (texel * 0.5);
}

float sun_shadow(float3 world, float3 normal, float3 to_light) {
    float border = 3.0 / frame.sun_shadow_size;
    for (uint i = 0; i < frame.cascade_count; ++i) {
        float3 moved = world + shadow_offset(normal, to_light, frame.cascade_texel[i]);
        float3 place = mul(frame.cascades[i], float4(moved, 1.0)).xyz;
        float2 edge = min(place.xy, 1.0 - place.xy);
        float inside = min(edge.x, edge.y) - border;
        if (inside < 0.0 || place.z < 0.0) continue;
        float light = filter_sun(int(i), place);
        // Near its border, a cascade goes over into the next one, and the last one into light.
        float next_part = 1.0 - saturate(inside * 12.0);
        if (next_part > 0.0) {
            float next = 1.0;
            if (i + 1 < frame.cascade_count) {
                moved = world + shadow_offset(normal, to_light, frame.cascade_texel[i + 1]);
                next = filter_sun(int(i + 1), mul(frame.cascades[i + 1], float4(moved, 1.0)).xyz);
            }
            light = lerp(light, next, next_part);
        }
        return light;
    }
    return 1.0;
}

// Which side of a cube a direction hits: +x, -x, +y, -y, +z, -z.
uint cube_side(float3 d) {
    float3 a = abs(d);
    if (a.x >= a.y && a.x >= a.z) return d.x >= 0.0 ? 0 : 1;
    if (a.y >= a.z) return d.y >= 0.0 ? 2 : 3;
    return d.z >= 0.0 ? 4 : 5;
}

float local_shadow(Light light, float3 world, float3 normal, float3 to_light, float distance) {
    if (light.shadow < 0) return 1.0;
    uint index = uint(light.shadow);
    if (light.spot_scale == 0.0) index += cube_side(world - light.position);
    ShadowView view = shadow_views[index];
    float3 moved = world + shadow_offset(normal, to_light, view.texel * distance);
    float4 place = mul(view.world_to_atlas, float4(moved, 1.0));
    if (place.w <= 0.0) return 1.0;
    return filter_local(place.xyz / place.w, view.area);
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
LitVarying lit_vertex(Vertex v, float3 position, float3 normal, float3 tangent) {
    Object object = objects[v.object];
    Placed p = place(object, position);
    turn_frame(object.world, normal, tangent);
    LitVarying output;
    output.position = p.clip;
    output.world = p.world;
    output.normal = normalize(normal);
    float handed = (v.frame.y & 1) != 0 ? 1.0 : -1.0;
    if ((object.flags & kObjectMirrored) != 0) handed = -handed;
    output.tangent = float4(tangent, handed);
    output.uv = v.uv;
    output.color = object.color * (float4(v.color & 255, v.color >> 8 & 255, v.color >> 16 & 255, v.color >> 24) / 255.0);
    output.flags = object.flags;
    return output;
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

uint cluster_of(float2 pixel, float depth) {
    uint slice = uint(clamp(log2(max(depth, 1e-6)) * frame.cluster.x + frame.cluster.y, 0.0,
                            float(frame.cluster_count.z)));
    if (slice >= frame.cluster_count.z) return ~0u;  // behind all lights
    uint2 tile = min(uint2(pixel / frame.cluster.zw), frame.cluster_count.xy - 1);
    return (slice * frame.cluster_count.y + tile.y) * frame.cluster_count.x + tile.x;
}

float fog_amount(float distance) {
    return frame.fog.w > 0.0 ? 1.0 - exp(-frame.fog.w * max(distance - frame.fog_start, 0.0)) : 0.0;
}

float4 lit(LitVarying v, bool front) {
    if ((material.flags & kMaterialMissing) != 0) return float4(1, 0, 1, 1);
    if ((v.flags & kObjectMirrored) != 0) front = !front;  // a mirror turns the triangles round
    float4 base = material.base_color * v.color;
    if ((material.flags & kMaterialBaseColorMap) != 0) base *= sample_map(base_color_map, 0, v.uv);
    if ((material.flags & kMaterialMask) != 0 && base.a < material.alpha_cutoff) discard;

    float metallic = material.metallic, roughness = material.roughness;
    if ((material.flags & kMaterialMetallicRoughnessMap) != 0) {
        float4 s = sample_map(metallic_roughness_map, 1, v.uv);
        roughness *= s.g;
        metallic *= s.b;
    }
    // The side that faces the camera.
    float3 flat_normal = normalize(v.normal) * (front ? 1.0 : -1.0);
    float3 normal = flat_normal;
    if ((material.flags & kMaterialNormalMap) != 0) {
        float3 t;  // compressed normal maps have no third number, so it is never read
        t.xy = sample_map(normal_map, 2, v.uv).xy * 2.0 - 1.0;
        t.z = sqrt(saturate(1.0 - dot(t.xy, t.xy)));
        t.xy *= material.normal_scale;
        float3 tangent = v.tangent.xyz - flat_normal * dot(v.tangent.xyz, flat_normal);
        if (dot(tangent, tangent) > 1e-12) {
            tangent = normalize(tangent);
            float3 bitangent = cross(flat_normal, tangent) * v.tangent.w * (front ? 1.0 : -1.0);
            normal = normalize(tangent * t.x + bitangent * t.y + flat_normal * max(t.z, 0.01));
        }
    }
    float occluded = 1.0;
    if ((material.flags & kMaterialOcclusionMap) != 0)
        occluded = 1.0 + material.occlusion_strength * (sample_map(occlusion_map, 3, v.uv).r - 1.0);
    if (frame.has_occlusion > 0.0 && (material.flags & kMaterialBlend) == 0)
        occluded = min(occluded, occlusion.Load(int3(int2(v.position.xy), 0)));
    float3 emissive = material.emissive * frame.forward.w;
    if ((material.flags & kMaterialEmissiveMap) != 0) emissive *= sample_map(emissive_map, 4, v.uv).rgb;

    float3 to_camera = frame.camera.w > 0.0 ? -frame.forward.xyz : normalize(frame.camera.xyz - v.world);
    float camera_distance = frame.camera.w > 0.0 ? dot(v.world - frame.camera.xyz, frame.forward.xyz)
                                                 : distance(v.world, frame.camera.xyz);

    // Small bumps that fall between the pixels make a surface rougher instead of making it glitter (Tokuyoshi 2019).
    float3 dx = ddx(normal), dy = ddy(normal);
    float spread = min(0.5 * (dot(dx, dx) + dot(dy, dy)), 0.18);
    roughness = clamp(roughness, 0.045, 1.0);
    float alpha = min(sqrt(square(square(roughness)) + spread), 1.0);

    float normal_view = max(dot(normal, to_camera), 1e-3);
    float2 table = brdf_table.SampleLevel(smooth_sampler, float2(normal_view, sqrt(alpha)), 0);
    Surface surface = make_surface(base.rgb, metallic, alpha, normal, to_camera, normal_view, table);

    float3 color = emissive;
    bool shadows = (v.flags & kObjectReceivesShadows) != 0;
    for (uint i = 0; i < frame.directional_count; ++i) {
        float3 to_light = frame.directional[i].direction.xyz;
        float cosine = dot(normal, to_light);
        if (cosine <= 0.0) continue;
        float visible = 1.0;
        if (shadows && frame.directional[i].direction.w > 0.0) visible = sun_shadow(v.world, flat_normal, to_light);
        if (visible > 0.0) color += frame.directional[i].color.rgb * (visible * cosine) * reflect_light(surface, to_light, cosine);
    }
    if (frame.light_count > 0) {
        float depth = dot(v.world - frame.camera.xyz, frame.forward.xyz);
        uint cluster = cluster_of(v.position.xy, depth);
        if (cluster != ~0u) {
            uint place = cluster * (frame.cluster_count.w + 1);
            uint count = clusters[place];
            for (uint i = 0; i < count; ++i) {
                Light light = lights[clusters[place + 1 + i]];
                float3 to_light = light.position - v.world;
                float distance2 = dot(to_light, to_light);
                if (distance2 >= light.range * light.range) continue;
                float distance = sqrt(distance2);
                to_light /= max(distance, 1e-4);
                float cosine = dot(normal, to_light);
                if (cosine <= 0.0) continue;
                // KHR_lights_punctual: falls with the square of the distance, and to 0 at the range.
                float strength = saturate(1.0 - square(distance2 / square(light.range))) / max(distance2, 1e-4);
                if (light.spot_scale > 0.0) {
                    float cone = saturate(-dot(light.direction, to_light) * light.spot_scale + light.spot_offset);
                    strength *= cone * cone;
                }
                if (strength <= 0.0) continue;
                if (shadows) strength *= local_shadow(light, v.world, flat_normal, to_light, distance);
                if (strength > 0.0) color += light.color * (strength * cosine) * reflect_light(surface, to_light, cosine);
            }
        }
    }

    // Light from the sky.
    float3 mirrored = reflect(-to_camera, normal);
    mirrored = lerp(mirrored, normal, alpha * alpha);  // rough surfaces reflect more from above than a mirror would
    // Reflections that would come from below the real surface.
    float horizon = saturate(1.0 + dot(mirrored, flat_normal));
    float3 specular = specular_cube.SampleLevel(smooth_sampler, mirrored, sqrt(alpha) * frame.ambient.w).rgb;
    float3 diffuse = diffuse_cube.SampleLevel(smooth_sampler, normal, 0).rgb;
    float specular_occluded = saturate(pow(normal_view + occluded, exp2(-16.0 * alpha - 1.0)) - 1.0 + occluded);
    color += frame.ambient.rgb * reflect_sky(surface, diffuse * occluded, specular * (specular_occluded * horizon * horizon));

    color = lerp(color, frame.fog.rgb, fog_amount(camera_distance));
    return float4(min(color, 60000.0), (material.flags & kMaterialBlend) != 0 ? saturate(base.a) : 1.0);
}
[shader("fragment")]
[earlydepthstencil]
float4 litFragment(LitVarying v, bool front : SV_IsFrontFace) : SV_Target { return lit(v, front); }
[shader("fragment")]
float4 litMaskFragment(LitVarying v, bool front : SV_IsFrontFace) : SV_Target { return lit(v, front); }

// --- the background ---

[shader("vertex")]
Fullscreen skyVertex(uint vertex : SV_VertexID) { return fullscreen_triangle(vertex, 0.0); }

[shader("fragment")]
float4 skyFragment(Fullscreen v) : SV_Target {
    float3 direction = frame.forward.xyz;
    float2 clip = float2(v.uv.x * 2.0 - 1.0, 1.0 - v.uv.y * 2.0);
    if (frame.camera.w == 0.0) {
        float4 near_point = mul(frame.inverse_view_projection, float4(clip, 1.0, 1.0));
        direction = normalize(near_point.xyz / near_point.w - frame.camera.xyz);
    }
    // Angle between two pixels.
    float radians = 2.0 * frame.size.w / max(abs(frame.projection[1][1]), 1e-3);
    float3 color = sky_radiance(sky, sky_picture, sky_sampler, direction, radians) * frame.forward.w;
    // The fog lies on the ground and is 30 metres high, so that it covers the horizon and not the sky above.
    color = lerp(color, frame.fog.rgb, fog_amount(30.0 / max(direction.y, 1e-4)));
    return float4(min(color, 60000.0), 1.0);
}

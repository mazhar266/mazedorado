// Light for everything that is drawn into the lit picture: the lights and their shadows, the sky, what surfaces close to
// each other take away and give, and the fog. Include it after `frame`, brdf.slang and sky.slang.

// --- space3 ---
StructuredBuffer<Light> lights : register(t0, space3);
StructuredBuffer<uint> clusters : register(t1, space3);
StructuredBuffer<ShadowView> shadow_views : register(t2, space3);
Texture2DArray<float> sun_shadows : register(t3, space3);
Texture2D<float> local_shadows : register(t4, space3);
// What is close to a pixel, from the depth of the picture; which parts are valid is in frame.near_light. x: occlusion,
// y: 0 in the shadow of something very close to the surface, z, w: direction to the open sky, octahedral, 0 to 1.
Texture2D<float4> near_shade : register(t5, space3);
TextureCube<float4> specular_cube : register(t6, space3);
TextureCube<float4> diffuse_cube : register(t7, space3);
Texture2D<float2> brdf_table : register(t8, space3);
Texture2D<float4> sky_picture : register(t9, space3);
Texture2D<float4> near_glow : register(t10, space3);  // light that comes from the surfaces close to a pixel
Texture3D<float4> fog_volume : register(t11, space3);  // see fog.slang
Texture2D<float4> cloud_shapes : register(t12, space3);
ConstantBuffer<Sky> sky : register(b0, space3);
SamplerComparisonState shadow_sampler : register(s0, space3);
SamplerState smooth_sampler : register(s1, space3);
SamplerState sky_sampler : register(s2, space3);
SamplerState cloud_sampler : register(s3, space3);  // repeats

#include "fog.slang"
#include "clouds.slang"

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

// --- the lists of lights ---

uint cluster_of(float2 pixel, float depth) {
    uint slice = uint(clamp(log2(max(depth, 1e-6)) * frame.cluster.x + frame.cluster.y, 0.0,
                            float(frame.cluster_count.z)));
    if (slice >= frame.cluster_count.z) return ~0u;  // behind all lights
    uint2 tile = min(uint2(pixel / frame.cluster.zw), frame.cluster_count.xy - 1);
    return (slice * frame.cluster_count.y + tile.y) * frame.cluster_count.x + tile.x;
}

// --- close to a surface ---

struct Near {
    float occlusion;  // 1: nothing close
    float sun;        // 0: something very close stands before the sun
    float3 open;      // direction to the open sky, on average
    float3 glow;      // mean radiance from surfaces close by, already weakened by how much of the view they fill
};
// `solid` false: a surface that is not in the depth picture, such as glass.
Near near_surface(float2 pixel, float3 normal, bool solid) {
    Near near;
    near.occlusion = near.sun = 1.0;
    near.open = normal;
    near.glow = 0.0;
    if (!solid || frame.near_light == 0) return near;
    int3 at = int3(int2(pixel), 0);
    float4 shade = near_shade.Load(at);
    if ((frame.near_light & kNearOcclusion) != 0) near.occlusion = shade.x;
    if ((frame.near_light & kNearSun) != 0) near.sun = shade.y;
    if ((frame.near_light & kNearOpen) != 0) near.open = decode_octahedral(shade.zw * 2.0 - 1.0);
    if ((frame.near_light & kNearGlow) != 0) near.glow = near_glow.Load(at).rgb;
    return near;
}

// Light from the sky. `occluded`: 1 is open. `mirrored_part`: how much of the light from the mirrored direction is in the
// result, for screen space reflections, which replace the sky there.
float3 light_of_sky(Surface surface, float3 flat_normal, Near near, float occluded, out float mirrored_part) {
    float alpha = surface.alpha;
    float3 mirrored = reflect(-surface.to_camera, surface.normal);
    mirrored = lerp(mirrored, surface.normal, alpha * alpha);  // rough ones reflect more from above than a mirror would
    // Reflections that would come from below the real surface.
    float horizon = saturate(1.0 + dot(mirrored, flat_normal));
    float3 specular = specular_cube.SampleLevel(smooth_sampler, mirrored, sqrt(alpha) * frame.ambient.w).rgb;
    float3 diffuse = diffuse_cube.SampleLevel(smooth_sampler, near.open, 0).rgb;
    float specular_occluded = saturate(pow(surface.normal_view + occluded, exp2(-16.0 * alpha - 1.0)) - 1.0 + occluded);
    float open = specular_occluded * horizon * horizon;
    mirrored_part = luminance(surface.single) * open;
    float3 color = frame.ambient.rgb * reflect_sky(surface, diffuse * occluded, specular * open);
    if ((frame.near_light & kNearGlow) != 0) color += (surface.multiple + surface.diffuse) * near.glow;
    return color;
}

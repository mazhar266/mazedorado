// Fog with light in it. The view is cut into cells like the light grid, but finer. "fogLight" finds how much light each
// cell scatters towards the camera and how much it takes away, and mixes in the last pictures. "fogSum" adds the cells
// up from front to back, so that one sample in fog.slang gives the fog in front of any place.
#include "common.slang"
#include "brdf.slang"
#include "sky.slang"

ConstantBuffer<Frame> frame : register(b0, space1);
struct Settings {
    float4x4 previous_view_projection;  // of the last picture
    float4 previous_camera;      // w: 1 if each picture finds the light of only one half of the cells
    float4 previous_forward;     // w: exposure now / exposure then
    uint4 cells;                 // w: number of boxes
    float4 shift;                // of the samples inside of the cells, -0.5 to 0.5; w: 1 if there is a last picture
    float4 drift;                // how far the wind has carried the clouds in the fog, metres; w: 1 / their size
    float near;                  // depth = near * exp2(slice * range), slice from 0 to 1
    float range;
    float light;                 // how much of the light is seen in the fog
    float noise;                 // 0: even, 1: with holes
};
ConstantBuffer<Settings> settings : register(b1, space1);

struct Box {                     // see FogVolume
    float4 rows[3];              // world to the box, in metres from its middle
    float3 half_size;
    float edge;                  // metres
    float3 color;                // * exposure
    float density;
};
StructuredBuffer<Box> boxes : register(t0, space2);
Texture3D<float4> cells : register(t1, space2);     // fogLight: of the last picture. fogSum: of this one
RWTexture3D<float4> output : register(u0, space2);

#include "light.slang"  // space3

// The point on a ray through the view where the depth is `depth`. `way`: from there on, per metre of depth.
float3 place_in_view(float2 uv, float depth, out float3 way) {
    float4 p = mul(frame.inverse_view_projection, float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 1.0, 1.0));
    float3 near = p.xyz / p.w, from_camera = near - frame.camera.xyz;
    float near_depth = dot(from_camera, frame.forward.xyz);
    if (frame.camera.w > 0.0) {
        way = frame.forward.xyz;
        return near + way * (depth - near_depth);
    }
    way = from_camera / max(near_depth, 1e-6);
    return frame.camera.xyz + way * depth;
}

float hash(int3 p) {
    uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u + uint(p.z) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFF) / 65535.0;
}
float value_noise(float3 p) {
    int3 cell = int3(floor(p));
    float3 f = p - floor(p);
    f = f * f * (3.0 - 2.0 * f);
    float4 low = float4(hash(cell), hash(cell + int3(1, 0, 0)), hash(cell + int3(0, 1, 0)), hash(cell + int3(1, 1, 0)));
    float4 high = float4(hash(cell + int3(0, 0, 1)), hash(cell + int3(1, 0, 1)), hash(cell + int3(0, 1, 1)),
                         hash(cell + int3(1, 1, 1)));
    float4 v = lerp(low, high, f.z);
    return lerp(lerp(v.x, v.y, f.x), lerp(v.z, v.w, f.x), f.y);
}
// Around 1 on average.
float clouds(float3 world) {
    float3 p = (world - settings.drift.xyz) * settings.drift.w;
    p.y *= 2.0;  // flat
    float n = value_noise(p) * 0.6 + value_noise(p * 2.7 + 11.0) * 0.4;
    return max(1.0 + settings.noise * (smoothstep(0.25, 0.75, n) * 2.0 - 1.0), 0.0);
}

// One comparison: what it misses, the mixing of many pictures smooths.
float sun_in_air(float3 world) {
    for (uint i = 0; i < frame.cascade_count; ++i) {
        float3 place = mul(frame.cascades[i], float4(world, 1.0)).xyz;
        float2 edge = min(place.xy, 1.0 - place.xy);
        if (min(edge.x, edge.y) > 0.002 && place.z >= 0.0)
            return sun_shadows.SampleCmpLevelZero(shadow_sampler, float3(place.xy, i), place.z);
    }
    return 1.0;
}
float lamp_in_air(Light light, float3 world) {
    if (light.shadow < 0) return 1.0;
    uint index = uint(light.shadow);
    if (light.spot_scale == 0.0) index += cube_side(world - light.position);
    ShadowView view = shadow_views[index];
    float4 place = mul(view.world_to_atlas, float4(world, 1.0));
    if (place.w <= 0.0) return 1.0;
    place.xyz /= place.w;
    return local_shadows.SampleCmpLevelZero(shadow_sampler, clamp(place.xy, view.area.xy, view.area.zw), place.z);
}

// rgb: light that is added per metre, a: part that is lost per metre.
float4 fog_at(float2 uv, float depth, float cell_size) {
    float3 way;
    float3 world = place_in_view(uv, depth, way);
    float distance = depth * length(way);
    float3 direction = normalize(way);
    float density = 0.0;
    if (frame.fog.w > 0.0) {
        // Fades in over a few metres, so that the start is no wall.
        density = frame.fog.w * fog_density_at(world.y) * saturate((distance - frame.fog_start) * 0.5 + 0.5);
    }
    float3 color = density * frame.fog.rgb;
    for (uint i = 0; i < settings.cells.w; ++i) {
        Box box = boxes[i];
        float3 p = float3(dot(box.rows[0], float4(world, 1.0)), dot(box.rows[1], float4(world, 1.0)),
                          dot(box.rows[2], float4(world, 1.0)));
        float3 inside = saturate((box.half_size - abs(p)) / max(box.edge, 0.01));
        float d = box.density * inside.x * inside.y * inside.z;
        density += d;
        color += d * box.color;
    }
    if (density <= 0.0) return 0.0;
    if (settings.noise > 0.0) {
        float cloud = clouds(world);
        density *= cloud;
        color *= cloud;
    }
    if (settings.light <= 0.0) return float4(color, density);

    float3 light = 0.0;
    float forward = frame.fog_shape.z;
    for (uint n = 0; n < frame.directional_count; ++n) {
        float visible = frame.directional[n].direction.w > 0.0 ? sun_in_air(world) : 1.0;
        light += frame.directional[n].color.rgb *
                 (visible * fog_phase(dot(direction, frame.directional[n].direction.xyz), forward));
    }
    if (frame.light_count > 0) {
        uint cluster = cluster_of(uv * frame.size.xy, depth);
        uint place = cluster * (frame.cluster_count.w + 1);
        uint count = cluster != ~0u ? clusters[place] : 0;
        for (uint k = 0; k < count; ++k) {
            Light lamp = lights[clusters[place + 1 + k]];
            float3 to_light = lamp.position - world;
            float distance2 = dot(to_light, to_light);
            if (distance2 >= lamp.range * lamp.range) continue;
            // Not brighter than on average in a cell, or a lamp would be one glaring cell.
            float strength = saturate(1.0 - square(distance2 / square(lamp.range))) /
                             (distance2 + square(cell_size * 0.5) + 0.01);
            to_light /= max(sqrt(distance2), 1e-4);
            if (lamp.spot_scale > 0.0) {
                float cone = saturate(-dot(lamp.direction, to_light) * lamp.spot_scale + lamp.spot_offset);
                strength *= cone * cone;
            }
            if (strength > 0.0)
                light += lamp.color * (strength * lamp_in_air(lamp, world) * fog_phase(dot(direction, to_light), forward));
        }
    }
    return float4(color + light * (density * settings.light), density);
}

float depth_of(float slice) { return settings.near * exp2(slice * settings.range); }

[shader("compute")]
[numthreads(4, 4, 4)]
void fogLight(uint3 id : SV_DispatchThreadID, uint3 group : SV_GroupID) {
    if (any(id >= settings.cells.xyz)) return;
    float3 size = float3(settings.cells.xyz);
    float3 middle = (float3(id) + 0.5) / size;
    float depth = depth_of(middle.z);
    float3 way;
    float3 world = place_in_view(middle.xy, depth, way);
    float4 before = 0.0;
    bool known = false;
    if (settings.shift.w > 0.0) {
        float4 clip = mul(settings.previous_view_projection, float4(world, 1.0));
        float then = dot(world - settings.previous_camera.xyz, settings.previous_forward.xyz);
        float3 place = float3(float2(clip.x, -clip.y) / clip.w * 0.5 + 0.5,
                              log2(max(then, 1e-4) / settings.near) / settings.range);
        // The first slices reach to the camera, where a small step backwards leaves the grid.
        known = clip.w > 0.0 && all(place.xy >= 0.0) && all(place.xy <= 1.0) && place.z <= 1.0;
        if (known) {
            before = cells.SampleLevel(smooth_sampler, place, 0);
            before.rgb *= settings.previous_forward.w;
        }
    }
    // Whole groups take turns, so that a graphics card really saves the work.
    bool alternate = settings.previous_camera.w > 0.0;
    if (alternate && known && ((group.x + group.y + group.z + frame.number) & 1) != 0) {
        output[id] = before;
        return;
    }
    // Metres: the wider side.
    float3 way_beside;
    float3 beside = place_in_view(middle.xy + float2(1.0 / size.x, 0.0), depth, way_beside);
    float cell_size = max(distance(world, beside), depth_of((float(id.z) + 1.0) / size.z) - depth);

    float4 now = 0.0;
    uint count = known ? 1 : 4;
    for (uint i = 0; i < count; ++i) {
        // Other places in every picture. Alone they cover the cell by themselves.
        float3 shift = frac(settings.shift.xyz + 0.5 + float(i) * float3(0.5, 0.25, 0.75)) - 0.5;
        if (!known && settings.shift.w <= 0.0) shift = float3((float2(i & 1, i >> 1) - 0.5) * 0.5, (float(i) - 1.5) * 0.25);
        float3 p = (float3(id) + 0.5 + shift) / size;
        now += fog_at(p.xy, depth_of(p.z), cell_size);
    }
    now /= float(count);
    output[id] = min(known ? lerp(before, now, alternate ? 0.19 : 0.1) : now, 60000.0);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void fogSum(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= settings.cells.xy)) return;
    float3 way;
    place_in_view((float2(id.xy) + 0.5) / float2(settings.cells.xy), 1.0, way);
    float per_depth = length(way);
    float3 light = 0.0;
    float arrives = 1.0, begin = 0.0;
    for (uint z = 0; z < settings.cells.z; ++z) {
        float end = depth_of((float(z) + 1.0) / float(settings.cells.z));
        float metres = (end - begin) * per_depth;
        begin = end;
        float4 cell = cells.Load(int4(id.xy, z, 0));
        float part = exp(-cell.a * metres);
        // The light of a cell passes through a part of the same cell (Hillaire 2015).
        light += cell.rgb * (arrives * (cell.a > 1e-6 ? (1.0 - part) / cell.a : metres));
        arrives *= part;
        output[uint3(id.xy, z)] = float4(min(light, 60000.0), arrives);
    }
}

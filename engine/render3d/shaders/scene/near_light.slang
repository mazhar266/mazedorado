// What surfaces close to each other do, found in the depth of the picture; the result is `near_shade` and `near_glow` of
// light.slang. "depthsMain" finds how deep things are, "lastMain" moves the last lit picture to where its things are now. "glowMain", at half size, looks along a
// few lines around each pixel: which part of the view is closed, by what, and how much light comes from there. "calmMain"
// mixes it with neighbours and the last pictures. "shadeMain" brings it to full size and adds fine shadows of the sun.
#include "common.slang"

ConstantBuffer<Frame> frame : register(b0, space1);
Texture2D<float> depth_picture : register(t0, space1);
Texture2D<float2> motion : register(t1, space1);
Texture2D<float4> colors : register(t2, space1);    // lastMain: the last picture. glowMain: its levels
Texture2D<float4> glow : register(t3, space1);      // rgb: light, a: open part. shadeMain without it: occlusion.slang's x, y
Texture2D<float4> open : register(t4, space1);      // xyz: direction to the open sky, w: distance of the surface
Texture2D<float4> last_glow : register(t5, space1);
Texture2D<float4> last_open : register(t6, space1);
Texture2D<float4> depths : register(t7, space1);    // x: how deep the thing at this pixel is, metres
RWTexture2D<float4> output : register(u0, space1);
RWTexture2D<float4> second_output : register(u1, space1);
SamplerState smooth_sampler : register(s0, space1);

struct Options {
    float radius;         // metres
    float contact;        // metres: length of the shadows; 0: none
    float strength;       // of the light
    float exposure;       // now / then
    uint directions;
    uint steps;           // to each side
    uint moving;          // 1: other directions in each picture
    uint parts;           // kNear...: what shadeMain has to do
    uint has_history;
    float levels;         // the last one of `colors`
    float2 unused;
};
[[vk::push_constant]] ConstantBuffer<Options> options : register(b0, space0);

#include "depth.slang"

int2 half_size() { return (int2(frame.size.xy) + 1) / 2; }
int2 full_pixel(int2 small) { return min(small * 2, int2(frame.size.xy) - 1); }

// The picture shows only the front of things. What is narrow, such as a blade of grass or a pole, is as deep as it is
// wide; everything else counts as a solid block.
[shader("compute")]
[numthreads(8, 8, 1)]
void depthsMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(half_size()))) return;
    int2 pixel = full_pixel(int2(id.xy));
    float distance = depth_at(pixel);
    float per_pixel = 2.0 / (frame.size.y * abs(frame.projection[1][1])) * (frame.camera.w > 0.0 ? 1.0 : distance);
    float deep = 0.15 + 0.02 * distance;
    static const int2 kWays[4] = { int2(1, 0), int2(0, 1), int2(1, 1), int2(1, -1) };
    static const int kReach[4] = { 1, 2, 4, 7 };
    for (uint i = 0; i < 4; ++i) {
        // Both sides are behind it: then it is narrower than the way between them.
        float width = float(kReach[i]) * 2.0 * per_pixel, behind = max(width * 1.5, 0.004 * distance);
        if (width >= deep) break;
        bool narrow = false;
        for (uint k = 0; k < 4 && !narrow; ++k) {
            int2 way = kWays[k] * kReach[i];
            narrow = depth_at(pixel + way) > distance + behind && depth_at(pixel - way) > distance + behind;
        }
        if (narrow) {
            deep = width;
            break;
        }
    }
    output[id.xy] = float4(deep, 0, 0, 0);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void lastMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(half_size()))) return;
    int2 pixel = full_pixel(int2(id.xy));
    float2 before = (float2(pixel) + 1.0) * frame.size.zw;
    if (options.moving != 0) before -= motion.Load(int3(pixel, 0));
    bool inside = all(before >= 0.0) && all(before <= 1.0);
    // Reflections of the sun would be small lamps.
    float3 color = inside ? colors.SampleLevel(smooth_sampler, before, 0).rgb * options.exposure : 0.0;
    color *= 1.0 / max(1.0, luminance(color) / 8.0);
    output[id.xy] = float4(color, 1.0);
}

// Bits for the part of a half circle between two places, 0 to 1.
uint sectors(float low, float high) {
    uint first = uint(clamp(round(low * 32.0), 0.0, 32.0)), end = uint(clamp(round(high * 32.0), 0.0, 32.0));
    if (end <= first) return 0;
    uint count = end - first;
    return (count >= 32 ? ~0u : ((1u << count) - 1u)) << min(first, 31u);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void glowMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(half_size()))) return;
    int2 pixel = full_pixel(int2(id.xy));
    output[id.xy] = float4(0, 0, 0, 1);
    second_output[id.xy] = float4(0, 1, 0, 60000.0);
    if (depth_picture.Load(int3(pixel, 0)) <= 0.0) return;
    float3 p = point_at(pixel);
    float3 normal = surface_normal(pixel, p);
    float3 to_camera = frame.camera.w > 0.0 ? float3(0, 0, 1) : normalize(-p);
    float distance = -p.z;
    if (dot(normal, to_camera) < 0.0) normal = -normal;
    // The neighbours of a blade of grass say nothing about where it looks.
    float solid = saturate((depths.Load(int3(id.xy, 0)).x / (0.15 + 0.02 * distance) - 0.1) * 2.0);
    normal = normalize(lerp(to_camera * 0.7 + float3(frame.view[0].y, frame.view[1].y, frame.view[2].y) * 0.7, normal, solid));
    p += normal * distance * 0.001 + to_camera * distance * 0.0005;  // depth has limited precision

    float pixels_per_metre = 0.5 * frame.size.y * abs(frame.projection[1][1]) / (frame.camera.w > 0.0 ? 1.0 : distance);
    float reach = min(options.radius * pixels_per_metre, 0.35 * frame.size.y);

    // 16 different directions in each 4x4 block, others in every picture.
    uint2 cell = id.xy & 3;
    uint turn = options.moving != 0 ? frame.number : 0;
    float direction_noise = float(((cell.x ^ cell.y) << 2 | cell.x) & 15) / 16.0 + float(turn % 6) / 6.0;
    float step_noise = frac(float((cell.y - cell.x) & 3) / 4.0 + float(turn % 4) / 4.0 + 0.125);

    float3 light = 0.0, open_way = 0.0;
    float closed = 0.0, whole = 0.0;
    for (uint d = 0; d < options.directions; ++d) {
        float angle = frac((float(d) + direction_noise) / float(options.directions)) * PI;
        float2 along = float2(cos(angle), sin(angle));
        float3 direction = float3(along, 0);
        float3 across = normalize(direction - dot(direction, to_camera) * to_camera);
        float3 axis = cross(across, to_camera);
        float3 flat = normal - axis * dot(normal, axis);  // the normal in the plane of this direction
        float flat_length = length(flat);
        if (flat_length < 1e-3) continue;
        flat /= flat_length;
        float3 side = normalize(cross(axis, flat));  // in the plane and on the surface
        if (dot(side, across) < 0.0) side = -side;
        // The half circle above the surface has 32 sectors with equal shares of the light that a matt surface gets.
        uint mask = 0;
        for (int s = 0; s < int(options.steps) * 2; ++s) {
            float to = (s & 1) != 0 ? -1.0 : 1.0;
            uint n = uint(s) >> 1;
            float t = (float(n) + step_noise) / float(options.steps);
            float far = max(t * t * reach, 1.0 + float(n));
            int2 at = pixel + int2(round(float2(along.x, -along.y) * (far * to)));
            if (any(at < 0) || any(at >= int2(frame.size.xy))) continue;
            float depth = depth_picture.Load(int3(at, 0));
            if (depth <= 0.0) continue;
            float3 front = view_point(at, linear_depth(depth, frame.projection)) - p;
            float away = length(front);
            float fade = saturate(4.0 - 4.0 * away / options.radius);  // only close things count, and none appears at once
            if (fade <= 0.0 || away < 1e-4) continue;
            // Things are not endlessly deep: light passes behind them.
            float3 back = front - to_camera * depths.Load(int3(at / 2, 0)).x;
            float a = dot(front, side) / away, b = dot(back, side) / max(length(back), 1e-4);
            // Below the surface: the last place on that side.
            if (dot(front, flat) <= 0.0) a = a < 0.0 ? -1.0 : 1.0;
            if (dot(back, flat) <= 0.0) b = to < 0.0 ? -1.0 : 1.0;
            uint covered = sectors(min(a, b) * 0.5 + 0.5, max(a, b) * 0.5 + 0.5) & ~mask;
            if (covered == 0) continue;
            mask |= covered;
            float share = float(countbits(covered)) / 32.0 * flat_length * fade;
            closed += share;
            if (options.has_history != 0) {
                float level = clamp(log2(max(far * 0.5 / float(options.steps), 1.0)), 0.0, options.levels);
                light += colors.SampleLevel(smooth_sampler, (float2(at) + 0.5) * frame.size.zw, level).rgb * share;
            }
        }
        whole += flat_length;
        for (uint k = 0; k < 8; ++k) {
            float x = (float(k) + 0.5) / 4.0 - 1.0;
            open_way += (side * x + flat * sqrt(1.0 - x * x)) *
                        (float(4 - countbits(mask >> (k * 4) & 15u)) * flat_length);
        }
    }
    whole = max(whole, 1e-3);
    open_way += normal * 0.01;
    float3 world = open_way.x * frame.view[0].xyz + open_way.y * frame.view[1].xyz + open_way.z * frame.view[2].xyz;
    output[id.xy] = float4(light / whole, saturate(1.0 - closed / whole));
    second_output[id.xy] = float4(normalize(world), distance);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void calmMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(half_size()))) return;
    int2 at = int2(id.xy), limit = half_size() - 1;
    int2 pixel = full_pixel(at);
    float4 middle = open.Load(int3(at, 0));
    output[id.xy] = glow.Load(int3(at, 0));
    second_output[id.xy] = middle;
    if (middle.w >= 60000.0) return;
    float distance = middle.w;
    float2 slope = depth_slope(pixel, distance) * 2.0;
    float4 sum = 0.0, low = 1e9, high = 0.0;
    float3 way = 0.0;
    float weight = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            int2 there = clamp(at + int2(x, y), 0, limit);
            float4 o = open.Load(int3(there, 0)), g = glow.Load(int3(there, 0));
            float expected = distance + dot(float2(there - at), slope);
            float w = saturate(1.0 - abs(o.w - expected) / (0.02 * distance + 0.03)) + 1e-4;
            sum += g * w;
            way += o.xyz * w;
            weight += w;
            low = min(low, g);
            high = max(high, g);
        }
    }
    float4 now = sum / weight;
    way = normalize(way);
    if (options.has_history != 0 && options.moving != 0) {
        float2 before = (float2(pixel) + 0.5) * frame.size.zw - motion.Load(int3(pixel, 0));
        if (all(before >= 0.0) && all(before <= 1.0)) {
            float4 old = last_glow.SampleLevel(smooth_sampler, before, 0);
            float4 old_way = last_open.SampleLevel(smooth_sampler, before, 0);
            old.rgb *= options.exposure;
            // The surface that was there must be this one.
            float same = saturate(2.0 - abs(old_way.w - distance) / (0.05 * distance + 0.1));
            float part = lerp(1.0, 0.1, same);
            old = clamp(old, low, high);
            now = lerp(old, now, part);
            way = normalize(lerp(old_way.xyz, way, part) + 1e-5);
        }
    }
    output[id.xy] = now;
    second_output[id.xy] = float4(way, distance);
}

// How much of the sun arrives past what is close: 0 or 1, soft at the end of the reach.
float contact_shadow(int2 pixel, float3 p, float3 normal) {
    if (frame.directional_count == 0) return 1.0;
    float3 sun = frame.directional[0].direction.xyz;
    float3 direction = float3(dot(frame.view[0].xyz, sun), dot(frame.view[1].xyz, sun), dot(frame.view[2].xyz, sun));
    if (dot(direction, normal) <= 0.0) return 1.0;  // dark anyway
    float distance = -p.z;
    float reach = options.contact * (1.0 + distance * 0.05);  // far away the shadow maps are coarser
    float per_pixel = distance * 2.0 / (frame.size.y * abs(frame.projection[1][1]));  // metres
    if (frame.camera.w > 0.0) per_pixel /= max(distance, 1e-3);
    if (reach < per_pixel * 2.0) return 1.0;
    p += normal * per_pixel * 1.0;
    const uint kSteps = 12;
    float shift = options.moving != 0 ? gradient_noise(float2(pixel) + float(frame.number % 64) * 5.588238) : 0.5;
    float thick = max(reach * 0.5, per_pixel * 4.0);
    for (uint i = 0; i < kSteps; ++i) {
        float t = (float(i) + shift) / float(kSteps);
        float3 q = p + direction * (reach * max(t * t, 0.02));
        if (q.z >= -0.01) break;
        float w = frame.camera.w > 0.0 ? 1.0 : -q.z;
        float2 clip = float2(frame.projection[0][0] * q.x + frame.projection[0][2] * q.z + frame.projection[0][3],
                             frame.projection[1][1] * q.y + frame.projection[1][2] * q.z + frame.projection[1][3]) / w;
        int2 at = int2(floor((clip * float2(0.5, -0.5) + 0.5) * frame.size.xy));
        if (any(at < 0) || any(at >= int2(frame.size.xy))) break;
        if (all(at == pixel)) continue;
        float depth = depth_picture.Load(int3(at, 0));
        if (depth <= 0.0) continue;
        float behind = -q.z - linear_depth(depth, frame.projection);
        if (behind > per_pixel * 0.5 && behind < thick) return saturate((t - 0.6) * 2.5);
    }
    return 1.0;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void shadeMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(frame.size.xy))) return;
    int2 pixel = int2(id.xy);
    float4 shade = float4(1.0, 1.0, 0.5, 0.5);
    float3 light = 0.0;
    float depth = depth_picture.Load(int3(pixel, 0));
    if (depth > 0.0) {
        float distance = linear_depth(depth, frame.projection);
        if ((options.parts & (kNearOcclusion | kNearOpen)) != 0) {
            float2 slope = depth_slope(pixel, distance);
            bool full = (options.parts & kNearOpen) != 0;
            // The occlusion alone has 16 directions in 4 x 4 pixels, so it needs all of them; the other is calm already.
            int count = full ? 3 : 5;
            int2 first = int2(floor((float2(pixel) - (full ? 1.0 : 3.0)) * 0.5)), limit = half_size() - 1;
            float4 sum = 0.0, most = 0.0;
            float3 way = 0.0;
            float weight = 0.0;
            for (int y = 0; y < count; ++y) {
                for (int x = 0; x < count; ++x) {
                    int2 at = first + int2(x, y);
                    int3 there = int3(clamp(at, 0, limit), 0);
                    float4 g = glow.Load(there);
                    float4 o = full ? open.Load(there) : float4(0, 0, 0, g.y);
                    if (!full) g = g.xxxx;
                    float2 away = float2(at * 2) - float2(pixel);
                    float2 near = saturate(1.0 - abs(away) / (full ? 3.0 : 5.0));
                    float same = saturate(1.0 - abs(o.w - distance - dot(away, slope)) / (0.02 * distance + 0.02));
                    float w = near.x * near.y * same + 1e-5;
                    sum += g * w;
                    way += o.xyz * w;
                    weight += w;
                    most = g.a > most.a ? g : most;
                }
            }
            sum /= weight;
            // Something so thin that half the size has missed it: rather as bright as the brightest beside it.
            if (full) sum = lerp(most, sum, saturate(weight * 20.0));
            shade.x = sum.a;
            light = sum.rgb * options.strength;
            if (full) shade.zw = encode_octahedral(normalize(way + 1e-6)) * 0.5 + 0.5;
        }
        if (options.contact > 0.0) {
            float3 p = point_at(pixel);
            shade.y = contact_shadow(pixel, p, surface_normal(pixel, p));
        }
    }
    output[id.xy] = shade;
    if ((options.parts & kNearGlow) != 0) second_output[id.xy] = float4(light, 1.0);
}

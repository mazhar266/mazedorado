// Reflections of what is in the picture on smooth and wet surfaces. They replace the reflected sky, which the lit picture
// already has. "searchMain" looks whether there is such a surface at all, and "decideMain" writes how much all others have
// to do: nothing, or everything. In half of the size (or full): "traceMain" follows one ray per pixel, in a direction that
// the roughness allows, "calmMain" takes the mean with neighbours and with the last pictures. "applyFragment" adds the
// result to the lit picture where something reflects, so that nothing has to be copied.
#include "common.slang"

ConstantBuffer<Frame> frame : register(b0, space1);
Texture2D<float> depth_picture : register(t0, space1);
Texture2D<float4> surfaces : register(t1, space1);   // see `Lit` in scene.slang
Texture2D<float4> colors : register(t2, space1);     // the lit picture, blurred ones in its levels
Texture2D<float4> traced : register(t3, space1);     // rgb, a: how sure
Texture2D<float> distances : register(t4, space1);   // metres to what was found
Texture2D<float4> history : register(t5, space1);
Texture2D<float2> motion : register(t6, space1);
TextureCube<float4> specular_cube : register(t7, space1);
RWTexture2D<float4> output : register(u0, space1);
RWTexture2D<float> distance_output : register(u1, space1);
StructuredBuffer<uint> work : register(t8, space1);  // see below
RWStructuredBuffer<uint> work_output : register(u2, space1);
SamplerState smooth_sampler : register(s0, space1);

struct Options {
    float4 size;      // of the smaller picture, and 1 / size
    uint scale;       // 2: half size, 1: full
    uint steps;
    uint moving;      // 1: other rays in each picture, there is temporal anti-aliasing
    uint has_history;
    float strength;
    float levels;     // the last one of `colors`
    float2 unused;
};
[[vk::push_constant]] ConstantBuffer<Options> options : register(b0, space0);

#include "trace.slang"

static const float kRoughest = 0.6;  // rougher surfaces mirror so little that the sky alone is good enough
bool mirrors(float4 surface) { return surface.w >= 0.002 && surface.z <= kRoughest; }

// Places in `work`, as in scene_reflections.cpp. The first ones are the arguments of indirect calls.
static const uint kWorkSmall = 0;   // groups for the smaller picture
static const uint kWorkDraw = 3;    // the triangle of applyFragment
static const uint kWorkFound = 7;   // a smooth surface in this picture, 1 or 0
static const uint kWorkLast = 8;    // what was decided last
static const uint kWorkBefore = 9;  // and before it: whether `history` belongs to the last picture
static const uint kWorkLevels = 10; // groups for each level of the blurred picture

float3 place_of(int2 pixel, float depth) {
    float2 uv = (float2(pixel) + 0.5) * frame.size.zw;
    float4 p = mul(frame.inverse_view_projection, float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth, 1.0));
    return p.xyz / p.w;
}
float3 to_camera_from(float3 world) {
    return frame.camera.w > 0.0 ? -frame.forward.xyz : normalize(frame.camera.xyz - world);
}
// The pixel of the full picture that one of the smaller picture stands for.
int2 full_pixel(int2 small) {
    if (options.scale == 1) return small;
    static const int2 kPlaces[4] = { int2(0, 0), int2(1, 1), int2(1, 0), int2(0, 1) };
    int2 pixel = small * 2 + (options.moving != 0 ? kPlaces[frame.number & 3] : int2(0, 0));
    return min(pixel, int2(frame.size.xy) - 1);
}

groupshared uint found_here;
[shader("compute")]
[numthreads(8, 8, 1)]
void searchMain(uint3 id : SV_DispatchThreadID, uint index : SV_GroupIndex) {
    if (index == 0) found_here = 0;
    GroupMemoryBarrierWithGroupSync();
    if (all(id.xy < uint2(options.size.xy))) {
        int3 pixel = int3(full_pixel(int2(id.xy)), 0);
        if (mirrors(surfaces.Load(pixel)) && depth_picture.Load(pixel) > 0.0) InterlockedOr(found_here, 1u);
    }
    GroupMemoryBarrierWithGroupSync();
    if (index == 0 && found_here != 0) InterlockedOr(work_output[kWorkFound], 1u);
}

[shader("compute")]
[numthreads(1, 1, 1)]
void decideMain() {
    uint found = work_output[kWorkFound] != 0 ? 1 : 0;
    work_output[kWorkFound] = 0;
    work_output[kWorkBefore] = work_output[kWorkLast];
    work_output[kWorkLast] = found;
    uint2 size = uint2(options.size.xy);
    work_output[kWorkSmall] = (size.x + 7) / 8 * found;
    work_output[kWorkSmall + 1] = (size.y + 7) / 8 * found;
    work_output[kWorkSmall + 2] = found;
    work_output[kWorkDraw] = 3 * found;
    work_output[kWorkDraw + 1] = found;
    work_output[kWorkDraw + 2] = work_output[kWorkDraw + 3] = 0;
    for (uint i = 0; i <= uint(options.levels); ++i) {
        uint2 level = max(size >> i, 1u);
        work_output[kWorkLevels + i * 3] = (level.x + 7) / 8 * found;
        work_output[kWorkLevels + i * 3 + 1] = (level.y + 7) / 8 * found;
        work_output[kWorkLevels + i * 3 + 2] = found;
    }
}

// A direction of the small mirrors in the surface, as they are seen from `v` (Heitz 2018). z is the normal.
float3 visible_facet(float3 v, float alpha, float2 random) {
    float3 stretched = normalize(float3(alpha * v.xy, v.z));
    float across = dot(stretched.xy, stretched.xy);
    float3 x = across > 1e-8 ? float3(-stretched.y, stretched.x, 0.0) / sqrt(across) : float3(1, 0, 0);
    float3 y = cross(stretched, x);
    float r = sqrt(random.x), angle = 2.0 * PI * random.y;
    float2 disk = float2(cos(angle), sin(angle)) * r;
    float s = 0.5 * (1.0 + stretched.z);
    disk.y = (1.0 - s) * sqrt(max(1.0 - disk.x * disk.x, 0.0)) + s * disk.y;
    float3 h = disk.x * x + disk.y * y + sqrt(max(1.0 - dot(disk, disk), 0.0)) * stretched;
    return normalize(float3(alpha * h.xy, max(h.z, 1e-4)));
}

[shader("compute")]
[numthreads(8, 8, 1)]
void traceMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(options.size.xy))) return;
    output[id.xy] = 0.0;
    distance_output[id.xy] = 0.0;
    int2 pixel = full_pixel(int2(id.xy));
    float depth = depth_picture.Load(int3(pixel, 0));
    if (depth <= 0.0) return;
    float4 surface = surfaces.Load(int3(pixel, 0));
    if (!mirrors(surface)) return;
    float3 normal = decode_octahedral(surface.xy);
    float3 world = place_of(pixel, depth);
    float3 v = to_camera_from(world);
    float roughness = surface.z, alpha = roughness * roughness;

    float turn = options.moving != 0 ? float(frame.number % 64) * 5.588238 : 0.0;
    float2 random = float2(gradient_noise(float2(pixel) + turn), gradient_noise(float2(pixel.yx) + 47.0 + turn));
    // Without pictures to mix, only a part of the way that the roughness allows, or the noise would stay.
    random.x *= options.moving != 0 ? 0.8 : 0.25;
    float3 up = abs(normal.z) < 0.99 ? float3(0, 0, 1) : float3(1, 0, 0);
    float3 x = normalize(cross(up, normal)), y = cross(normal, x);
    float3 local = float3(dot(v, x), dot(v, y), max(dot(v, normal), 1e-3));
    float3 h = visible_facet(normalize(local), max(alpha, 1e-4), random);
    float3 facet = x * h.x + y * h.y + normal * h.z;
    float3 direction = reflect(-v, facet);
    if (dot(direction, normal) <= 0.0) direction = reflect(-v, normal);
    if (dot(direction, normal) <= 0.0) return;  // bumps that look away from the camera

    float distance = dot(world - frame.camera.xyz, frame.forward.xyz);
    float3 origin = world + normal * (0.005 + distance * 0.002);
    float reach = 10.0 + distance * 3.0;
    ScreenHit hit = trace_screen(depth_picture, origin, direction, reach, options.steps, 0.15 + 0.02 * distance,
                                 options.moving != 0 ? random.y : 0.5);
    if (hit.confidence <= 0.0) return;
    // The wider the rays spread until there, the blurrier a picture is enough.
    float spread = 2.0 * alpha * hit.distance / max(distance + hit.distance, 0.1);
    float pixels = spread * 0.5 * frame.size.y * abs(frame.projection[1][1]);
    float level = clamp(log2(max(pixels / float(options.scale), 1.0)), 0.0, options.levels);
    float3 color = colors.SampleLevel(smooth_sampler, hit.uv, level).rgb;
    float smooth = 1.0 - saturate((roughness - 0.4) / (kRoughest - 0.4));
    // A rough surface sees a small lamp only with few of its rays, which would be spots. The lights themselves have their
    // highlight there already, so the brightest parts can be left out.
    color /= max(luminance(color) / exp2(lerp(8.0, 0.5, saturate(roughness * 9.0))), 1.0);
    output[id.xy] = float4(color, hit.confidence * smooth);
    distance_output[id.xy] = hit.distance;
}

float3 squeeze(float3 c) { return c / (1.0 + max(c.r, max(c.g, c.b))); }
float3 unsqueeze(float3 c) { return c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-3); }

[shader("compute")]
[numthreads(8, 8, 1)]
void calmMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(options.size.xy))) return;
    int2 at = int2(id.xy), last = int2(options.size.xy) - 1;
    int2 pixel = full_pixel(at);
    float depth = depth_picture.Load(int3(pixel, 0));
    float4 surface = surfaces.Load(int3(pixel, 0));
    if (depth <= 0.0 || !mirrors(surface)) {
        output[id.xy] = 0.0;
        return;
    }
    float3 normal = decode_octahedral(surface.xy);
    float distance = linear_depth(depth, frame.projection);
    // Colours multiplied with how sure they are, so that a miss does not darken.
    float4 sum = 0.0, low = 1e9, high = 0.0;  // of the last two, rgb: only where something was found
    float weight = 0.0, far = 0.0, far_weight = 0.0;
    int wide = surface.z < 0.06 ? 0 : 2;  // a mirror stays sharp
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            int2 there = clamp(at + int2(x, y), 0, last);
            bool close = max(abs(x), abs(y)) <= 1;
            if (!close && wide == 0) continue;
            close = close || surface.z > 0.2;
            float4 c = traced.Load(int3(there, 0));
            c.rgb = squeeze(c.rgb);
            if (close) {
                if (c.a > 0.01) {
                    low.rgb = min(low.rgb, c.rgb);
                    high.rgb = max(high.rgb, c.rgb);
                }
                low.a = min(low.a, c.a);
                high.a = max(high.a, c.a);
            }
            c.rgb *= c.a;
            float w = exp(-0.5 * float(x * x + y * y) / (wide == 0 ? 0.16 : 1.4));
            if (x != 0 || y != 0) {
                int2 other = full_pixel(there);
                float4 s = surfaces.Load(int3(other, 0));
                float d = linear_depth(depth_picture.Load(int3(other, 0)), frame.projection);
                w *= pow(saturate(dot(normal, decode_octahedral(s.xy))), 32.0) *
                     saturate(1.0 - abs(d - distance) / (0.05 * distance + 0.05)) * (s.w >= 0.002 ? 1.0 : 0.0);
            }
            sum += c * w;
            weight += w;
            far += distances.Load(int3(there, 0)) * w * c.a;
            far_weight += w * c.a;
        }
    }
    float4 now = sum / max(weight, 1e-5);
    if (options.has_history != 0 && work[kWorkBefore] != 0) {
        // Smooth surfaces: a picture behind the surface, which stands still as if it were a thing. Rough ones move with
        // the surface.
        float2 uv = (float2(pixel) + 0.5) * frame.size.zw;
        float2 before = uv - motion.Load(int3(pixel, 0));
        if (far_weight > 0.0 && surface.z < 0.3 && frame.camera.w == 0.0) {
            float3 world = place_of(pixel, depth);
            float3 image = world - to_camera_from(world) * (far / far_weight);
            float4 clip = mul(frame.previous_steady_view_projection, float4(image, 1.0));
            float4 steady = mul(frame.steady_view_projection, float4(image, 1.0));
            if (clip.w > 0.01 && steady.w > 0.01)
                before = uv - (steady.xy / steady.w - clip.xy / clip.w) * float2(0.5, -0.5);
        }
        if (all(before >= 0.0) && all(before <= 1.0)) {
            float4 old = history.SampleLevel(smooth_sampler, before, 0);
            float rough = saturate(surface.z * 4.0);
            float4 room = max(high - low, 0.0) * lerp(0.25, 0.5, rough) + 0.01;
            // Colour and sureness on their own: a colour divided by a sureness that does not belong to it would glare.
            old.rgb /= max(old.a, 1e-4);
            if (high.r >= low.r) old.rgb = clamp(old.rgb, low.rgb - room.rgb, high.rgb + room.rgb);
            old.a = clamp(old.a, low.a - room.a, high.a + room.a);
            old.rgb = saturate(old.rgb) * old.a;
            now = lerp(old, now, lerp(0.15, 0.06, rough));
        }
    }
    output[id.xy] = max(now, 0.0);
}

[shader("vertex")]
Fullscreen applyVertex(uint vertex : SV_VertexID) { return fullscreen_triangle(vertex, 0.5); }

// Is added to the lit picture.
[shader("fragment")]
float4 applyFragment(Fullscreen v) : SV_Target {
    int2 pixel = int2(v.position.xy);
    float4 surface = surfaces.Load(int3(pixel, 0));
    if (!mirrors(surface)) discard;
    float depth = depth_picture.Load(int3(pixel, 0));
    if (depth <= 0.0) discard;
    float4 found = 0.0;
    if (options.scale == 1) {
        found = traced.Load(int3(pixel, 0));
    } else {
        // Only from pixels of the same surface.
        float distance = linear_depth(depth, frame.projection);
        float2 place = (float2(pixel) + 0.5) * 0.5 - 0.5;
        int2 first = int2(floor(place)), last = int2(options.size.xy) - 1;
        float2 f = place - floor(place);
        float weight = 0.0;
        for (int i = 0; i < 4; ++i) {
            int2 step = int2(i & 1, i >> 1), at = clamp(first + step, 0, last);
            int2 other = full_pixel(at);
            float d = linear_depth(depth_picture.Load(int3(other, 0)), frame.projection);
            float w = (step.x == 0 ? 1.0 - f.x : f.x) * (step.y == 0 ? 1.0 - f.y : f.y) + 0.01;
            w *= saturate(1.0 - abs(d - distance) / (0.05 * distance + 0.02)) + 1e-3;
            found += traced.Load(int3(at, 0)) * w;
            weight += w;
        }
        found /= weight;
    }
    if (found.a <= 0.001) discard;
    float3 normal = decode_octahedral(surface.xy);
    float3 mirror = unsqueeze(min(found.rgb / found.a, 0.995));
    float3 to_camera = to_camera_from(place_of(pixel, depth));
    float alpha = surface.z * surface.z;
    float3 mirrored = lerp(reflect(-to_camera, normal), normal, alpha * alpha);
    float3 sky = specular_cube.SampleLevel(smooth_sampler, mirrored, surface.z * frame.ambient.w).rgb * frame.ambient.rgb;
    // Below zero by a little where the sky was darker in the lit picture than here: whoever shows the picture cuts it off.
    return float4((mirror - sky) * (surface.w * found.a * options.strength), 1.0);
}

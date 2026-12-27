// Ambient occlusion: how much of the sky each pixel sees past its neighbours. Ground truth ambient occlusion
// (Jimenez 2016): in a few directions, the highest neighbour on both sides, from the depth alone, at half size.
#include "common.slang"

ConstantBuffer<Frame> frame : register(b0, space1);
Texture2D<float> depth_picture : register(t0, space1);
Texture2D<float2> raw : register(t1, space1);
RWTexture2D<float2> raw_output : register(u0, space1);
RWTexture2D<float> smooth_output : register(u1, space1);

struct Options {
    float radius;    // metres
    uint directions;
    uint steps;      // to each side
    uint moving;     // 1: other directions each frame, for temporal anti-aliasing
};
[[vk::push_constant]] ConstantBuffer<Options> options : register(b0, space0);

float depth_at(int2 pixel) {
    pixel = clamp(pixel, 0, int2(frame.size.xy) - 1);
    return linear_depth(depth_picture.Load(int3(pixel, 0)), frame.projection);
}
float3 view_point(int2 pixel, float distance) {
    float2 clip = (float2(pixel) + 0.5) * frame.size.zw * float2(2, -2) + float2(-1, 1);
    float w = frame.camera.w > 0.0 ? 1.0 : distance;
    float x = (clip.x * w - frame.projection[0][3] + frame.projection[0][2] * distance) / frame.projection[0][0];
    float y = (clip.y * w - frame.projection[1][3] + frame.projection[1][2] * distance) / frame.projection[1][1];
    return float3(x, y, -distance);
}
float3 point_at(int2 pixel) {
    pixel = clamp(pixel, 0, int2(frame.size.xy) - 1);
    return view_point(pixel, depth_at(pixel));
}

[shader("compute")]
[numthreads(8, 8, 1)]
void occlusionMain(uint3 id : SV_DispatchThreadID) {
    uint2 size;
    raw_output.GetDimensions(size.x, size.y);
    if (any(id.xy >= size)) return;
    int2 pixel = min(int2(id.xy) * 2, int2(frame.size.xy) - 1);
    float depth = depth_picture.Load(int3(pixel, 0));
    if (depth <= 0.0) {
        raw_output[id.xy] = float2(1.0, 60000.0);
        return;
    }
    float3 p = point_at(pixel);
    // The normal of the real surface, from the neighbours that lie on it.
    float3 right = point_at(pixel + int2(1, 0)) - p, left = p - point_at(pixel - int2(1, 0));
    float3 below = point_at(pixel + int2(0, 1)) - p, above = p - point_at(pixel - int2(0, 1));
    int2 last = int2(frame.size.xy) - 1;  // at the edges of the picture one neighbour is missing
    float3 x = pixel.x == 0 || (abs(right.z) < abs(left.z) && pixel.x < last.x) ? right : left;
    float3 y = pixel.y == 0 || (abs(below.z) < abs(above.z) && pixel.y < last.y) ? below : above;
    float3 normal = normalize(cross(y, x));
    float3 to_camera = frame.camera.w > 0.0 ? float3(0, 0, 1) : normalize(-p);
    float distance = -p.z;
    p += to_camera * distance * 0.001;  // depth has limited precision

    float pixels_per_metre = 0.5 * frame.size.y * abs(frame.projection[1][1]) / (frame.camera.w > 0.0 ? 1.0 : distance);
    float reach = min(options.radius * pixels_per_metre, 0.2 * frame.size.y);
    if (reach < 1.5) {
        raw_output[id.xy] = float2(1.0, distance);
        return;
    }
    // 16 different directions in each 4x4 block; the blur takes their mean.
    uint2 cell = id.xy & 3;
    uint turn = options.moving != 0 ? frame.number : 0;
    float direction_noise = float(((cell.x ^ cell.y) << 2 | cell.x) & 15) / 16.0 + float(turn % 6) / 6.0;
    float step_noise = frac(float((cell.y - cell.x) & 3) / 4.0 + float(turn % 4) / 4.0 + 0.125);

    float visible = 0;
    for (uint d = 0; d < options.directions; ++d) {
        float angle = frac((float(d) + direction_noise) / float(options.directions)) * PI;
        float2 along = float2(cos(angle), sin(angle));
        float3 direction = float3(along, 0);
        float3 across = direction - dot(direction, to_camera) * to_camera;
        float3 axis = normalize(cross(across, to_camera));
        float3 flat = normal - axis * dot(normal, axis);  // the normal in the plane of this direction
        float flat_length = max(length(flat), 1e-4);
        float cosine = saturate(dot(flat, to_camera) / flat_length);
        float n = (dot(across, flat) >= 0.0 ? 1.0 : -1.0) * acos(cosine);
        float low0 = cos(n + PI * 0.5), low1 = cos(n - PI * 0.5);
        float highest0 = low0, highest1 = low1;
        for (uint s = 0; s < options.steps; ++s) {
            float t = (float(s) + step_noise) / float(options.steps);
            float2 offset = float2(along.x, -along.y) * max(t * t * reach, 1.0 + float(s));
            float3 to0 = point_at(pixel + int2(round(offset))) - p;
            float3 to1 = point_at(pixel - int2(round(offset))) - p;
            float length0 = max(length(to0), 1e-5), length1 = max(length(to1), 1e-5);
            // Things further away than the radius do not count; fade out before it.
            float weight0 = saturate(2.5 - 2.5 * length0 / options.radius);
            float weight1 = saturate(2.5 - 2.5 * length1 / options.radius);
            highest0 = max(highest0, lerp(low0, dot(to0, to_camera) / length0, weight0));
            highest1 = max(highest1, lerp(low1, dot(to1, to_camera) / length1, weight1));
        }
        float h0 = -acos(clamp(highest1, -1.0, 1.0));
        float h1 = acos(clamp(highest0, -1.0, 1.0));
        float sine = sin(n);
        visible += flat_length * ((cosine + 2.0 * h0 * sine - cos(2.0 * h0 - n)) +
                                  (cosine + 2.0 * h1 * sine - cos(2.0 * h1 - n))) * 0.25;
    }
    visible = saturate(visible / float(options.directions));
    raw_output[id.xy] = float2(visible, distance);
}

// Takes the mean of 4x4 values and brings it to full size, without mixing surfaces at different distances.
[shader("compute")]
[numthreads(8, 8, 1)]
void smoothMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(frame.size.xy))) return;
    int2 pixel = int2(id.xy);
    float depth = depth_picture.Load(int3(pixel, 0));
    if (depth <= 0.0) {
        smooth_output[id.xy] = 1.0;
        return;
    }
    float distance = linear_depth(depth, frame.projection);
    // The slope of the surface, so that floors seen from the side count as one surface.
    float dx = depth_at(pixel + int2(1, 0)) - distance, dx2 = distance - depth_at(pixel - int2(1, 0));
    float dy = depth_at(pixel + int2(0, 1)) - distance, dy2 = distance - depth_at(pixel - int2(0, 1));
    int2 last = int2(frame.size.xy) - 1;
    float2 slope = float2(pixel.x == 0 || (abs(dx) < abs(dx2) && pixel.x < last.x) ? dx : dx2,
                          pixel.y == 0 || (abs(dy) < abs(dy2) && pixel.y < last.y) ? dy : dy2);
    int2 limit = (int2(frame.size.xy) + 1) / 2 - 1;
    int2 first = int2(floor((float2(pixel) - 3.0) * 0.5));
    float2 sum = float2(0.0, 0.0);
    for (int y = 0; y < 5; ++y) {
        for (int x = 0; x < 5; ++x) {
            int2 at = first + int2(x, y);
            float2 value = raw.Load(int3(clamp(at, 0, limit), 0));
            float2 away = float2(at * 2) - float2(pixel);
            float2 near = saturate(1.0 - abs(away) / 5.0);
            float expected = distance + dot(away, slope);
            float same = saturate(1.0 - abs(value.y - expected) / (0.02 * distance + 0.02));
            float weight = near.x * near.y * same + 1e-5;
            sum += float2(value.x, 1.0) * weight;
        }
    }
    smooth_output[id.xy] = sum.x / sum.y;
}

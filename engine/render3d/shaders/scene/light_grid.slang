// Which point and spot lights reach which part of the view. The view is cut into clusters: tiles on the screen, and
// slices that get thicker with the distance. Every cluster gets a list, so a pixel only looks at the lights near it.
#include "common.slang"

ConstantBuffer<Frame> frame : register(b0, space1);
StructuredBuffer<Light> lights : register(t0, space1);
// For each: count, then indices. At the very end: the longest list that did not fit, 0 if all did.
RWStructuredBuffer<uint> clusters : register(u0, space1);

float3 view_point(float2 pixel, float distance) {
    float2 clip = float2(pixel.x * frame.size.z * 2.0 - 1.0, 1.0 - pixel.y * frame.size.w * 2.0);
    float w = frame.camera.w > 0.0 ? 1.0 : distance;
    // x_clip = P00 * x + P02 * z + P03, with z = -distance
    float x = (clip.x * w - frame.projection[0][3] + frame.projection[0][2] * distance) / frame.projection[0][0];
    float y = (clip.y * w - frame.projection[1][3] + frame.projection[1][2] * distance) / frame.projection[1][1];
    return float3(x, y, -distance);
}

[shader("compute")]
[numthreads(4, 4, 4)]
void cullLights(uint3 id : SV_DispatchThreadID) {
    uint3 count = frame.cluster_count.xyz;
    if (any(id >= count)) return;
    float2 low = float2(id.xy) * frame.cluster.zw;
    float2 high = min(low + frame.cluster.zw, frame.size.xy);
    float near = id.z == 0 ? 0.0 : exp2((float(id.z) - frame.cluster.y) / frame.cluster.x);
    float far = exp2((float(id.z + 1) - frame.cluster.y) / frame.cluster.x);
    float3 box_min = 1e30, box_max = -1e30;
    for (uint i = 0; i < 8; ++i) {
        float2 pixel = float2((i & 1) != 0 ? high.x : low.x, (i & 2) != 0 ? high.y : low.y);
        float3 p = view_point(pixel, (i & 4) != 0 ? far : near);
        box_min = min(box_min, p);
        box_max = max(box_max, p);
    }
    float3 center = (box_min + box_max) * 0.5;
    float radius = length(box_max - center);

    uint place = ((id.z * count.y + id.y) * count.x + id.x) * (frame.cluster_count.w + 1);
    uint found = 0;
    // The lights are sorted: if the list is full, the least important ones are missing.
    for (uint n = 0; n < frame.light_count; ++n) {
        Light light = lights[n];
        float3 position = mul(frame.view, float4(light.position, 1.0)).xyz;
        float3 away = position - clamp(position, box_min, box_max);
        if (dot(away, away) > light.range * light.range) continue;
        if (light.spot_scale > 0.0) {
            // The sphere around the cluster against the cone.
            float3 axis = mul(frame.view, float4(light.direction, 0.0)).xyz;
            float3 to_center = center - position;
            float along = dot(to_center, axis);
            float side = sqrt(max(dot(to_center, to_center) - along * along, 0.0));
            if (side * light.cone_cos - along * light.cone_sin > radius || along < -radius) continue;
        }
        ++found;
        if (found <= frame.cluster_count.w) clusters[place + found] = n;
    }
    clusters[place] = min(found, frame.cluster_count.w);
    if (found > frame.cluster_count.w)
        InterlockedMax(clusters[count.x * count.y * count.z * (frame.cluster_count.w + 1)], found);
}

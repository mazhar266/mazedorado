// Light from the sky, calculated when the sky changes: a cube for reflections, whose levels get rougher, and a small
// one for diffuse light. Also the table for the reflection model, calculated once.
#include "common.slang"
#include "brdf.slang"
#include "sky.slang"

ConstantBuffer<Sky> sky : register(b0, space1);
Texture2D<float4> sky_picture : register(t0, space1);
SamplerState sky_sampler : register(s0, space1);
RWTexture2DArray<float4> cube : register(u0, space1);

struct Level {
    float roughness;
    uint size;
    uint2 unused;
};
[[vk::push_constant]] ConstantBuffer<Level> level : register(b0, space0);

RWTexture2D<float2> table : register(u0, space2);

float3 cube_direction(uint3 id, uint size) {
    float2 p = (float2(id.xy) + 0.5) / float(size) * 2.0 - 1.0;
    switch (id.z) {
    case 0: return normalize(float3(1, -p.y, -p.x));
    case 1: return normalize(float3(-1, -p.y, p.x));
    case 2: return normalize(float3(p.x, 1, p.y));
    case 3: return normalize(float3(p.x, -1, -p.y));
    case 4: return normalize(float3(p.x, -p.y, 1));
    default: return normalize(float3(-p.x, -p.y, -1));
    }
}
float2 hammersley(uint i, uint count) { return float2((float(i) + 0.5) / float(count), float(reversebits(i)) * 2.3283064365386963e-10); }
float3x3 around(float3 n) {  // rows: two directions beside n, and n
    float3 up = abs(n.z) < 0.99 ? float3(0, 0, 1) : float3(1, 0, 0);
    float3 x = normalize(cross(up, n));
    return float3x3(x, cross(n, x), n);
}
float3 ggx_half(float2 random, float alpha) {
    float cosine = sqrt((1.0 - random.y) / (1.0 + (alpha * alpha - 1.0) * random.y));
    float sine = sqrt(max(1.0 - cosine * cosine, 0.0));
    float angle = 2.0 * PI * random.x;
    return float3(cos(angle) * sine, sin(angle) * sine, cosine);
}
float3 look(float3 direction, float radians) {
    float3 color = sky_radiance(sky, sky_picture, sky_sampler, direction, radians);
    return min(mean_clouds(sky, color, direction), 10000.0);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void specularMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= level.size)) return;
    float3 n = cube_direction(id, level.size);
    float pixel = PI * 0.5 / float(level.size);
    if (level.roughness <= 0.0) {
        cube[id] = float4(look(n, pixel), 1.0);
        return;
    }
    const uint kSamples = 64;
    float alpha = level.roughness * level.roughness;
    float3x3 frame = around(n);
    float3 sum = 0;
    float weight = 0;
    for (uint i = 0; i < kSamples; ++i) {
        float3 h = ggx_half(hammersley(i, kSamples), alpha);
        float3 l = 2.0 * h.z * h - float3(0, 0, 1);
        if (l.z <= 0.0) continue;
        // Each sample stands for a part of the sky; take the mean over it.
        float density = ggx(h.z, alpha) * 0.25;
        float radians = sqrt(1.0 / (float(kSamples) * density + 1e-6));
        sum += look(mul(l, frame), max(radians, pixel)) * l.z;
        weight += l.z;
    }
    cube[id] = float4(sum / max(weight, 1e-4), 1.0);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void diffuseMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= level.size)) return;
    float3x3 frame = around(cube_direction(id, level.size));
    const uint kSamples = 256;
    float3 sum = 0;
    for (uint i = 0; i < kSamples; ++i) {
        float2 r = hammersley(i, kSamples);
        float side = sqrt(r.y);
        float3 l = float3(cos(2.0 * PI * r.x) * side, sin(2.0 * PI * r.x) * side, sqrt(1.0 - r.y));
        sum += look(mul(l, frame), sqrt(PI / (float(kSamples) * max(l.z, 0.05))));
    }
    cube[id] = float4(sum / float(kSamples), 1.0);
}

// x: angle to the camera, y: roughness. Result: factor and offset for the colour at a right angle.
[shader("compute")]
[numthreads(8, 8, 1)]
void tableMain(uint3 id : SV_DispatchThreadID) {
    uint2 size;
    table.GetDimensions(size.x, size.y);
    if (any(id.xy >= size)) return;
    float2 p = (float2(id.xy) + 0.5) / float2(size);
    float normal_view = p.x;
    float alpha = max(p.y * p.y, 0.002);
    float3 v = float3(sqrt(1.0 - normal_view * normal_view), 0, normal_view);
    const uint kSamples = 512;
    float2 sum = 0;
    for (uint i = 0; i < kSamples; ++i) {
        float3 h = ggx_half(hammersley(i, kSamples), alpha);
        float view_half = dot(v, h);
        float3 l = 2.0 * view_half * h - v;
        if (l.z <= 0.0 || view_half <= 0.0) continue;
        float visible = smith(normal_view, l.z, alpha) * 4.0 * l.z * view_half / h.z;
        float f = pow(1.0 - view_half, 5.0);
        sum += float2(1.0 - f, f) * visible;
    }
    table[id.xy] = sum / float(kSamples);
}

// One level of a blurred picture, from the level before it or from another picture.
#include "common.slang"

Texture2D<float4> colors : register(t0, space1);
RWTexture2D<float4> output : register(u0, space1);
SamplerState smooth_sampler : register(s0, space1);

[shader("compute")]
[numthreads(8, 8, 1)]
void levelMain(uint3 id : SV_DispatchThreadID) {
    uint2 size;
    output.GetDimensions(size.x, size.y);
    if (any(id.xy >= size)) return;
    float2 uv = (float2(id.xy) + 0.5) / float2(size), t = 0.5 / float2(size);
    float3 sum = 0.0;
    float weight = 0.0;
    static const float2 kPlaces[5] = { float2(0, 0), float2(-1, -1), float2(1, -1), float2(-1, 1), float2(1, 1) };
    for (uint i = 0; i < 5; ++i) {
        float3 c = colors.SampleLevel(smooth_sampler, uv + kPlaces[i] * t, 0).rgb;
        float w = (i == 0 ? 4.0 : 1.0) / (1.0 + luminance(c));  // single bright pixels must not flicker
        sum += c * w;
        weight += w;
    }
    output[id.xy] = float4(sum / weight, 1.0);
}

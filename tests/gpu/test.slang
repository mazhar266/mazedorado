#include "common.slang"

[[vk::push_constant]] ConstantBuffer<Push> push : register(b0, space0);

Texture2D<float4> picture : register(t0, space1);
SamplerState picture_sampler : register(s0, space1);

struct Vertex {
    float3 position : ATTR0;
    float2 uv : ATTR1;
};

[shader("vertex")]
Varying vertexMain(Vertex input) {
    Varying output;
    output.position = mul(push.transform, float4(input.position, 1.0));
    output.uv = input.uv;
    output.color = push.tint;
    return output;
}

[shader("fragment")]
float4 fragmentMain(Varying input) : SV_Target { return input.color; }

[shader("fragment")]
float4 texturedMain(Varying input) : SV_Target { return picture.Sample(picture_sampler, input.uv) * input.color; }

// The index comes from the position, so neighbouring pixels use different textures.
Texture2D<float4> many[] : register(t0, space2);
SamplerState many_sampler : register(s0, space2);

[shader("fragment")]
float4 bindlessMain(Varying input) : SV_Target {
    uint index = uint(input.uv.x * 4.0) * 7;
    return many[NonUniformResourceIndex(index)].SampleLevel(many_sampler, float2(0.5, 0.5), 0);
}

// --- mesh shader ---

[shader("mesh")]
[outputtopology("triangle")]
[numthreads(1, 1, 1)]
void meshMain(uint3 group : SV_GroupID, out vertices Varying vertices[3], out indices uint3 triangles[1]) {
    SetMeshOutputCounts(3, 1);
    // One triangle that covers the whole picture, counter-clockwise.
    const float2 corners[3] = { float2(-1, -1), float2(3, -1), float2(-1, 3) };
    for (uint i = 0; i < 3; ++i) {
        vertices[i].position = float4(corners[i], 0.5, 1.0);
        vertices[i].uv = corners[i];
        vertices[i].color = float4(0, 1, 0, 1);
    }
    triangles[0] = uint3(0, 1, 2);
}

[shader("fragment")]
float4 meshFragmentMain(Varying input) : SV_Target { return input.color; }

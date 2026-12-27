struct Object {
    float4x4 clip_from_world;
    float4x4 world_from_model;  // only turns and moves, so it is right for normals too
};
[[vk::push_constant]] ConstantBuffer<Object> object : register(b0, space0);

Texture2D<float4> base_color : register(t0, space1);
SamplerState base_sampler : register(s0, space1);

struct Vertex {
    float3 position : ATTR0;
    float3 normal : ATTR1;
    float2 uv : ATTR2;
};
struct Varying {
    float4 position : SV_Position;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
};

[shader("vertex")]
Varying vertexMain(Vertex input) {
    Varying output;
    output.position = mul(object.clip_from_world, mul(object.world_from_model, float4(input.position, 1.0)));
    output.normal = mul(object.world_from_model, float4(input.normal, 0.0)).xyz;
    output.uv = input.uv;
    return output;
}

[shader("fragment")]
float4 fragmentMain(Varying input) : SV_Target {
    const float3 to_light = normalize(float3(0.4, 0.8, 0.6));
    float3 color = base_color.Sample(base_sampler, input.uv).rgb;
    float light = 0.15 + 0.85 * saturate(dot(normalize(input.normal), to_light));
    return float4(color * light, 1.0);
}

// Everything that the 2D renderer draws: textured, coloured triangles in pixels of the target.
struct Screen {
    float2 scale;  // pixels to clip space
    float2 offset;
};
[[vk::push_constant]] ConstantBuffer<Screen> screen : register(b0, space0);

Texture2D<float4> picture : register(t0, space1);
SamplerState picture_sampler : register(s0, space2);

struct Vertex {
    float2 position : ATTR0;
    float4 color : ATTR1;
    float2 uv : ATTR2;
};
struct Varying {
    float4 position : SV_Position;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
};

[shader("vertex")]
Varying vertexMain(Vertex input) {
    Varying output;
    output.position = float4(input.position * screen.scale + screen.offset, 0.0, 1.0);
    output.color = input.color;
    output.uv = input.uv;
    return output;
}

[shader("fragment")]
float4 fragmentMain(Varying input) : SV_Target {
    return input.color * picture.Sample(picture_sampler, input.uv);
}

// The finished picture, over the whole window.
[shader("vertex")]
Varying windowVertexMain(uint index : SV_VertexID) {
    Varying output;
    output.uv = float2(float((index << 1) & 2), float(index & 2));
    output.position = float4(output.uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    output.color = float4(1.0, 1.0, 1.0, 1.0);
    return output;
}

[shader("fragment")]
float4 windowMain(Varying input) : SV_Target {
    return float4(picture.Sample(picture_sampler, input.uv).rgb, 1.0);
}

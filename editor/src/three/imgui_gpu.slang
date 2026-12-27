// Flat, textured triangles in pixels: the panels of the editor.
struct Screen {
    float2 scale;
    float2 offset;
};
[[vk::push_constant]] ConstantBuffer<Screen> screen : register(b0, space0);

Texture2D<float4> picture : register(t0, space1);
SamplerState picture_sampler : register(s0, space1);

struct Vertex {
    float2 position : ATTR0;
    float2 uv : ATTR1;
    float4 color : ATTR2;
};
struct Varying {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

[shader("vertex")]
Varying vertexMain(Vertex input) {
    Varying output;
    output.position = float4(input.position * screen.scale + screen.offset, 0.0, 1.0);
    output.uv = input.uv;
    output.color = input.color;
    return output;
}

[shader("fragment")]
float4 fragmentMain(Varying input) : SV_Target {
    return input.color * picture.Sample(picture_sampler, input.uv);
}

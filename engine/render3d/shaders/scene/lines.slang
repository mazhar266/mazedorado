// Lines for debugging, on top of the finished picture.
struct Push {
    float4x4 view_projection;
};
[[vk::push_constant]] ConstantBuffer<Push> push : register(b0, space0);

struct Vertex {
    float3 position : ATTR0;
    float4 color : ATTR1;
};
struct Varying {
    float4 position : SV_Position;
    float4 color : COLOR0;
};
[shader("vertex")]
Varying lineVertex(Vertex v) {
    Varying output;
    output.position = mul(push.view_projection, float4(v.position, 1.0));
    output.color = v.color;
    return output;
}
[shader("fragment")]
float4 lineFragment(Varying v) : SV_Target { return v.color; }

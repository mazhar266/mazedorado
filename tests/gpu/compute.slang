// float3 followed by float must have the C++ layout: 32 bytes.
struct Element {
    float3 a;
    float b;
    float2 c;
    uint d;
    uint e;
};
struct Settings {
    float4x4 transform;
    float3 offset;
    float scale;
    uint count;
};
ConstantBuffer<Settings> settings : register(b0, space1);
StructuredBuffer<Element> elements : register(t0, space1);
RWStructuredBuffer<float4> results : register(u0, space1);
RWTexture2D<float4> image : register(u1, space1);

[shader("compute")]
[numthreads(4, 1, 1)]
void layoutMain(uint3 id : SV_DispatchThreadID) {
    if (id.x >= settings.count) return;
    Element e = elements[id.x];
    float4 moved = mul(settings.transform, float4(e.a, 1.0));
    results[id.x] = float4(moved.xyz * settings.scale + settings.offset, e.b + e.c.x + e.c.y + float(e.d) + float(e.e));
}

[shader("compute")]
[numthreads(8, 8, 1)]
void computeMain(uint3 id : SV_DispatchThreadID) {
    uint2 size;
    image.GetDimensions(size.x, size.y);
    if (any(id.xy >= size)) return;
    image[id.xy] = float4(float(id.x) / 255.0, float(id.y) / 255.0, 1.0, 1.0);
}

// Two draws for draw_indirect; the second value of `counter` stays unused.
struct Draw {
    uint vertex_count;
    uint instance_count;
    uint first_vertex;
    uint first_instance;
};
RWStructuredBuffer<Draw> draws : register(u0, space2);
RWStructuredBuffer<uint> counter : register(u1, space2);

[shader("compute")]
[numthreads(1, 1, 1)]
void drawsMain() {
    for (uint i = 0; i < 4; ++i) draws[i] = { 3, 1, i * 3, 0 };
    counter[0] = 2;
}

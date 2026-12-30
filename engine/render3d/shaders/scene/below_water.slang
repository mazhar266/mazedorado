// Copies the solid picture and its depth, so that water can look at them while it is drawn into both.
Texture2D<float4> picture : register(t0, space1);
Texture2D<float> depth : register(t1, space1);
RWTexture2D<float4> picture_copy : register(u0, space1);
RWTexture2D<float> depth_copy : register(u1, space1);

[shader("compute")]
[numthreads(8, 8, 1)]
void copyMain(uint3 id : SV_DispatchThreadID) {
    int3 at = int3(int2(id.xy), 0);
    picture_copy[id.xy] = picture.Load(at);
    depth_copy[id.xy] = depth.Load(at);
}

// Included by test.slang; the build must notice changes here.
struct Push {
    float4x4 transform;
    float4 tint;
};
struct Varying {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

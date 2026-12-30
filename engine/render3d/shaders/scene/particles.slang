// Small pictures that face the camera. Colours are multiplied with their opacity here; additive ones then cover nothing.
#include "common.slang"

struct Particle {
    float3 position;
    float size;
    float4 color;
    float3 stretch;
    float angle;
};
ConstantBuffer<Frame> frame : register(b0, space1);
StructuredBuffer<Particle> particles : register(t0, space1);
Texture2D<float> depth_picture : register(t1, space1);
Texture2DArray<float> sun_shadows : register(t2, space1);
TextureCube<float4> diffuse_cube : register(t3, space1);
Texture3D<float4> fog_volume : register(t4, space1);
SamplerComparisonState shadow_sampler : register(s0, space1);
SamplerState smooth_sampler : register(s1, space1);  // clamps
Texture2D<float4> picture : register(t0, space2);
#include "fog.slang"

struct Options {
    uint first;
    uint flags;       // 1: additive, 2: lit, 4: has a texture
    float softness;
    float intensity;
};
[[vk::push_constant]] ConstantBuffer<Options> options : register(b0, space0);

struct Varying {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float depth : TEXCOORD1;
    nointerpolation float4 color : COLOR0;
    nointerpolation float4 fog : TEXCOORD2;
};

float sun_at(float3 world) {
    for (uint i = 0; i < frame.cascade_count; ++i) {
        float3 place = mul(frame.cascades[i], float4(world, 1.0)).xyz;
        float2 edge = min(place.xy, 1.0 - place.xy);
        if (min(edge.x, edge.y) > 0.002 && place.z >= 0.0)
            return sun_shadows.SampleCmpLevelZero(shadow_sampler, float3(place.xy, i), place.z);
    }
    return 1.0;
}
// Smoke scatters light to all sides, so it has no bright and dark side.
float3 light_at(float3 world) {
    float3 sky = 0;
    static const float3 kSides[6] = { float3(1, 0, 0), float3(-1, 0, 0), float3(0, 1, 0), float3(0, -1, 0), float3(0, 0, 1), float3(0, 0, -1) };
    for (uint i = 0; i < 6; ++i) sky += diffuse_cube.SampleLevel(smooth_sampler, kSides[i], 0).rgb / 6.0;
    float3 sum = sky * frame.ambient.rgb;
    for (uint n = 0; n < frame.directional_count; ++n) {
        float shadow = frame.directional[n].direction.w > 0.0 ? sun_at(world) : 1.0;
        sum += frame.directional[n].color.rgb * (shadow * 0.5 / PI);
    }
    return sum;
}

[shader("vertex")]
Varying particleVertex(uint vertex : SV_VertexID) {
    Particle p = particles[options.first + vertex / 6];
    static const float2 kCorners[6] = { float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1) };
    float2 corner = kCorners[vertex % 6];
    float3 right = frame.view[0].xyz, up = frame.view[1].xyz;
    float3 to_camera = frame.camera.w > 0.0 ? -frame.forward.xyz : normalize(frame.camera.xyz - p.position);
    float half_size = p.size * 0.5;
    float half_length = half_size;
    // Along its way on the screen.
    float3 way = p.stretch - to_camera * dot(p.stretch, to_camera);
    float way_length = length(way);
    if (way_length > 1e-5) {
        up = way / way_length;
        right = cross(up, to_camera);
        half_length += way_length;
    } else {
        float s = sin(p.angle), c = cos(p.angle);
        float3 turned = right * c + up * s;
        up = up * c - right * s;
        right = turned;
    }
    float3 world = p.position + right * (corner.x * half_size) + up * (corner.y * half_length);
    Varying output;
    output.position = mul(frame.view_projection, float4(world, 1.0));
    output.uv = float2(corner.x, -corner.y) * 0.5 + 0.5;
    output.depth = dot(world - frame.camera.xyz, frame.forward.xyz);
    output.color = p.color;
    output.color.rgb *= options.intensity * ((options.flags & 2) != 0 ? light_at(p.position) : frame.forward.w);
    // That of the middle, for the whole particle.
    float4 middle = mul(frame.view_projection, float4(p.position, 1.0));
    output.fog = fog_between(p.position, (float2(middle.x, -middle.y) / max(middle.w, 1e-4) * 0.5 + 0.5) * frame.size.xy);
    return output;
}

[shader("fragment")]
[earlydepthstencil]
float4 particleFragment(Varying v) : SV_Target {
    float4 color = v.color;
    if ((options.flags & 4) != 0) {
        color *= picture.Sample(smooth_sampler, v.uv);
    } else {
        float2 p = v.uv * 2.0 - 1.0;
        float inside = saturate(1.0 - dot(p, p));
        color.a *= inside * inside;
    }
    if (options.softness > 0.0) {
        float behind = linear_depth(depth_picture.Load(int3(int2(v.position.xy), 0)), frame.projection);
        color.a *= saturate((behind - v.depth) / options.softness);
    }
    // And before the camera flies through it.
    color.a = saturate(color.a) * saturate(v.depth * 2.0 - 0.2);
    bool additive = (options.flags & 1) != 0;
    color.rgb = (color.rgb * v.fog.a + (additive ? 0.0 : v.fog.rgb)) * color.a;
    return float4(min(color.rgb, 60000.0), additive ? 0.0 : color.a);
}

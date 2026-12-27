// What the sky looks like in a direction. Used for the background and for the light that comes from it.
struct Sky {
    float4 zenith;    // linear colour * intensity
    float4 horizon;
    float4 ground;
    uint kind;        // 0: zenith everywhere, 1: gradient, 2: texture
    float turn;       // radians about y
    float intensity;  // for the texture
    float texels;     // of the texture per radian
};

float3 sky_radiance(Sky sky, Texture2D<float4> picture, SamplerState wrap, float3 direction, float radians) {
    if (sky.kind == 0) return sky.zenith.rgb;
    if (sky.kind == 1) {
        float up = pow(saturate(direction.y), 0.6);
        float down = saturate(-direction.y * 6.0);
        return direction.y >= 0.0 ? lerp(sky.horizon.rgb, sky.zenith.rgb, up)
                                  : lerp(sky.horizon.rgb, sky.ground.rgb, down * down * (3.0 - 2.0 * down));
    }
    // The middle of the picture is forward, -z. A positive turn moves the picture as it moves a model.
    float s = sin(sky.turn), c = cos(sky.turn);
    float3 d = float3(c * direction.x - s * direction.z, direction.y, s * direction.x + c * direction.z);
    float2 uv = float2(atan2(d.x, -d.z) / (2.0 * PI) + 0.5, acos(clamp(d.y, -1.0, 1.0)) / PI);
    float level = log2(max(radians * sky.texels, 1.0));
    return picture.SampleLevel(wrap, uv, level).rgb * sky.intensity;
}

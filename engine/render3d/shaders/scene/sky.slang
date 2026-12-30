// What the sky looks like in a direction. Used for the background and for the light that comes from it.
struct Sky {
    float4 zenith;    // linear colour * intensity
    float4 horizon;
    float4 ground;
    uint kind;        // 0: zenith everywhere, 1: gradient, 2: texture
    float turn;       // radians about y
    float intensity;  // for the texture
    float texels;     // of the texture per radian
    float4 cloud_light;  // colour of clouds in the light * intensity; a: how much of the sky they cover
    float4 cloud_shade;  // x: how dark thick clouds are, y: 1 kilometre / their size
    float2 cloud_drift;  // how far the wind has carried them, in their size
    float2 unused;
};

// Clouds without their form, for the light that the sky gives: so that it stays the same while they move.
float3 mean_clouds(Sky sky, float3 color, float3 direction) {
    if (sky.cloud_light.a <= 0.0) return color;
    float cover = sky.cloud_light.a;
    float3 shown = sky.cloud_light.rgb * lerp(1.0, 0.95 - 0.5 * cover, sky.cloud_shade.x);
    float haze = smoothstep(0.35, 1.0, cover) * 0.9;  // at the horizon
    return lerp(color, shown, lerp(haze, cover, smoothstep(0.0, 0.2, direction.y)) * saturate(direction.y * 20.0 + 1.0));
}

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

// A layer of clouds before the sky: one flat picture, one kilometre above, whose light depends on how thick the clouds are
// here and towards the sun. Include it after `frame`, sky.slang and the declarations of `sky`, `cloud_shapes` and
// `cloud_sampler`.

// How thick the cloud is at a place of the layer, 0 to 1.
float cloud_at(float2 p, float level) {
    float2 drift = sky.cloud_drift;
    float n = cloud_shapes.SampleLevel(cloud_sampler, (p + drift) * 0.21, level - 2.3).r * 0.60 +
              cloud_shapes.SampleLevel(cloud_sampler, (p + drift * 1.15) * 0.83 + 0.37, level - 0.3).g * 0.27 +
              cloud_shapes.SampleLevel(cloud_sampler, (p + drift * 1.4) * 3.1 + 0.71, level + 1.6).g * 0.13;
    float edge = lerp(0.78, 0.12, sky.cloud_light.a);
    return saturate((n - edge) / 0.34);
}

// The sky with clouds. `radians`: size of a pixel.
float3 clouds_before(float3 color, float3 direction, float radians) {
    if (sky.cloud_light.a <= 0.0 || direction.y <= 0.005) return color;
    float up = direction.y + 0.09 * (1.0 - direction.y);  // the earth is round, so the layer ends at the horizon
    float2 p = direction.xz / up * sky.cloud_shade.y;
    float level = log2(max(512.0 * radians * sky.cloud_shade.y / (up * up), 1e-3)) * 0.8;
    float here = cloud_at(p, level);
    if (here <= 0.0) return color;
    float3 light = sky.cloud_light.rgb * frame.forward.w;
    float3 shown = light;
    float thick = here;
    if (frame.directional_count > 0) {
        float3 to_sun = frame.directional[0].direction.xyz;
        float2 step = to_sun.xz / max(to_sun.y, 0.25) * 0.10;
        thick = here * 0.4 + cloud_at(p + step, level) * 0.6 + cloud_at(p + step * 2.6, level + 1.0) * 0.5;
        // Bright around the sun where the clouds are thin.
        float cosine = dot(direction, to_sun);
        float glow = pow(saturate(cosine), 24.0) * 0.5 + pow(saturate(cosine), 4.0) * 0.06;
        shown += frame.directional[0].color.rgb * (glow * exp(-3.5 * here) * saturate(to_sun.y * 6.0 + 0.5));
    }
    shown *= lerp(1.0, exp(-1.6 * thick) * 1.15 + 0.1, sky.cloud_shade.x);
    float opacity = (1.0 - exp(-4.0 * here)) * smoothstep(0.005, 0.16, direction.y);
    return lerp(color, shown, opacity);
}

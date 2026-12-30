// A layer of clouds before the sky, one kilometre above. Their form is one flat picture that gives each place a height:
// the way of the eye through the layer meets flat undersides and round tops, so that near clouds have sides. Include it
// after `frame`, sky.slang and the declarations of `sky`, `cloud_shapes` and `cloud_sampler`.

static const int kCloudSteps = 6;
static const float kCloudHeight = 0.18;  // of the layer, in the size of the clouds

// How much cloud stands on a place of the layer, above cloud_edge. `fine`: small things, around 0. Heaps of middle size
// and small things only change the edges of large ones: they never stand alone.
float cloud_form(float2 p, float level, float edge, float fine) {
    float2 drift = sky.cloud_drift;
    float large = cloud_shapes.SampleLevel(cloud_sampler, (p + drift) * 0.21, level - 2.3).r * 0.60 + 0.186 - edge;
    float heaps = cloud_shapes.SampleLevel(cloud_sampler, (p + drift * 1.15) * 0.55 + 0.37, level - 0.9).g * 0.24 - 0.139;
    return large + (heaps + fine) * smoothstep(-0.12, 0.07, large);
}
// Fitted to the picture: so much of the sky is covered as `cloud_light.a` says.
float cloud_edge() {
    float x = 0.5 - sky.cloud_light.a;
    return 0.53 + 0.42 * x + 1.3 * x * x * x;
}

// The sky with clouds. `radians`: size of a pixel.
float3 clouds_before(float3 color, float3 direction, float radians) {
    float cover = sky.cloud_light.a;
    if (cover <= 0.0 || direction.y <= -0.05) return color;
    float3 light = sky.cloud_light.rgb * frame.forward.w;
    float dark = sky.cloud_shade.x, edge = cloud_edge();
    float height = max(direction.y, 0.0);
    float up = height + 0.09 * (1.0 - height);  // the earth is round, so the layer ends at the horizon
    float2 way = direction.xz / up, p = way * sky.cloud_shade.y;
    float level = log2(max(512.0 * radians * sky.cloud_shade.y / (up * up), 1e-3)) * 0.8;
    // From the underside to the top. Far away the steps would be so long that one sees them.
    float2 stride = way * (kCloudHeight * min(1.0, 2.2 / max(length(way), 1e-3)) / float(kCloudSteps));

    // Fine things belong to the place in the picture, or every step would show them again beside the last one.
    float2 small = (p + stride * 2.5 + sky.cloud_drift * 1.4) * 2.2 + 0.71;
    float fine = cloud_shapes.SampleLevel(cloud_sampler, small, level + 1.1).g * 0.08 - 0.046;
    float coarse = max(level, log2(max(length(stride) * 512.0 * 0.55, 1e-3)) - 2.0);

    float3 sun = 0.0;
    float toward = 0.0, cosine = 0.0;
    if (frame.directional_count > 0) {
        float3 to_sun = frame.directional[0].direction.xyz;
        sun = frame.directional[0].color.rgb * saturate(to_sun.y * 6.0 + 0.5);
        float2 step = to_sun.xz / max(to_sun.y, 0.25) * 0.10;
        toward = saturate(cloud_form(p + step, level, edge, 0.0) * 3.0) * 0.6 +
                 saturate(cloud_form(p + step * 2.6, level + 1.0, edge, 0.0) * 3.0) * 0.4;
        cosine = saturate(dot(direction, to_sun));
    }
    float3 sum = 0.0;
    float open = 1.0;
    for (int i = 0; i < kCloudSteps; ++i) {
        float h = (float(i) + 0.5) / float(kCloudSteps);
        float form = cloud_form(p + stride * float(i), coarse, edge, fine);
        float density = saturate((form - h * h * 0.30) * 4.5);
        if (density <= 0.0) continue;
        // Light comes from above and from the sun; both go through the cloud that is in the way.
        float above = max(form * 2.6 - h * 0.6, 0.0);
        float3 shown = light * lerp(1.0, exp(-1.7 * above) * 1.05 + 0.12, dark);
        float through = exp(-(1.5 + 2.8 * dark) * (toward + above * 0.7));
        // Bright around the sun where the clouds are thin.
        shown += sun * through * (0.13 + pow(cosine, 24.0) * 0.45 + pow(cosine, 4.0) * 0.08);
        float part = 1.0 - exp(-1.5 * density);
        sum += shown * (open * part);
        open *= 1.0 - part;
    }
    float3 result = color * open + sum;
    // At the horizon all of it is one haze, as bright as the mean.
    float3 haze = lerp(color, light * lerp(1.0, 0.45, dark * cover), smoothstep(0.35, 1.0, cover) * 0.9);
    return lerp(color, lerp(haze, result, smoothstep(0.0, 0.2, direction.y)), saturate(direction.y * 20.0 + 1.0));
}

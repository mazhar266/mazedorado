// A ground of up to four layers. Which one is seen follows from their weights and from how high each of them is at this
// place: the stones of one stick out of the mud of the other. Pictures of a layer: colour, normals, and packed
// (occlusion, roughness, height).

struct Ground {
    float4 base;
    float2 bumps;
    float occlusion;
    float roughness;
    float height;
    float room;          // for puddles
};

struct LayerSample {
    float3 color;
    float2 bumps;
    float3 packed;
};

// `sink`: how far the picture moves where the ground is at its lowest, for this direction of view; 0: it is flat.
LayerSample sample_layer(uint layer, Texture2D<float4> colors, Texture2D<float4> normals, Texture2D<float4> packed,
                         float2 uv, float2 dx, float2 dy, float far, float2 sink) {
    Layer l = material.layers[layer];
    uv *= l.shape.xy;
    dx *= l.shape.xy;
    dy *= l.shape.xy;
    uint has = material.flags >> (20 + 3 * layer);
    LayerSample s;
    s.color = l.color.rgb;
    s.bumps = 0.0;
    s.packed = float3(1.0, 1.0, 0.5);
    if ((has & 4) != 0 && any(sink != 0.0)) {
        // Two guesses are enough for stones and ruts. They do not hide each other as in walk_into.
        sink *= l.shape.xy;
        float low = 1.0 - packed.SampleGrad(material_samplers[0], uv, dx, dy).b;
        low = 0.5 * (low + 1.0 - packed.SampleGrad(material_samplers[0], uv + sink * low, dx, dy).b);
        uv += sink * low;
    }
    if ((has & 1) != 0) {
        float3 picture = colors.SampleGrad(material_samplers[0], uv, dx, dy).rgb;
        if (far > 0.0) {
            // Another place of the same picture, much larger: the eye does not find the tiles any more.
            float2 turned = float2(uv.x * 0.191 + uv.y * 0.107, uv.y * 0.191 - uv.x * 0.107) + 0.37;
            float2 tx = float2(dx.x * 0.191 + dx.y * 0.107, dx.y * 0.191 - dx.x * 0.107);
            float2 ty = float2(dy.x * 0.191 + dy.y * 0.107, dy.y * 0.191 - dy.x * 0.107);
            picture = lerp(picture, colors.SampleGrad(material_samplers[0], turned, tx, ty).rgb, far);
        }
        s.color *= picture;
    }
    if ((has & 2) != 0) s.bumps = (normals.SampleGrad(material_samplers[0], uv, dx, dy).xy * 2.0 - 1.0) * l.shape.z;
    if ((has & 4) != 0) s.packed = packed.SampleGrad(material_samplers[0], uv, dx, dy).rgb;
    s.packed.g *= l.color.w;
    return s;
}

Ground sample_ground(float4 vertex_uv, float4 vertex_color, float camera_distance, float2 sink) {
    float2 uv = material_uv(vertex_uv, 0);
    float bias = exp2(frame.mip_bias);
    float2 dx = ddx(uv) * bias, dy = ddy(uv) * bias;
    float4 mask = float4(0, 0, 0, 1);
    if ((material.flags & kMaterialWeightsFromColor) != 0) {
        mask = vertex_color;
    } else if ((material.flags & kMaterialMaskMap) != 0) {
        mask = occlusion_map.SampleBias(material_samplers[material.samplers >> 6 & 3], uv, frame.mip_bias);
    }
    float4 weight = float4(0.0, mask.rgb);
    for (uint i = 1; i < 4; ++i)
        if (i >= material.layer_count) weight[i] = 0.0;
    float others = dot(weight, 1.0);
    if (others > 1.0) weight /= others;
    weight.x = max(1.0 - others, 0.0);

    float far = material.layer_variation * saturate(camera_distance / 24.0 - 0.15) * 0.65;
    if (weather.detail == 0) {
        // Only the two strongest.
        far = 0.0;
        for (uint i = 0; i < 2; ++i) {
            float4 there = step(1e-6, weight);
            if (dot(there, 1.0) < 2.5) break;
            float4 found = select(there > 0.0, weight, 9.0);
            float least = min(min(found.x, found.y), min(found.z, found.w));
            weight = select(weight <= least, 0.0, weight);
        }
    }
    LayerSample samples[4];
    float4 level = -1.0;
    for (uint n = 0; n < 4; ++n) {
        samples[n].color = 0.0;
        samples[n].bumps = 0.0;
        samples[n].packed = 0.0;
        if (weight[n] < 0.004) continue;
        if (n == 0) samples[n] = sample_layer(0, base_color_map, normal_map, metallic_roughness_map, uv, dx, dy, far, sink);
        else if (n == 1) samples[n] = sample_layer(1, detail_normal_map, detail_map, translucency_map, uv, dx, dy, far, sink);
        else if (n == 2) samples[n] = sample_layer(2, height_map, extra_map_0, extra_map_1, uv, dx, dy, far, sink);
        else samples[n] = sample_layer(3, extra_map_2, extra_map_3, extra_map_4, uv, dx, dy, far, sink);
        // Towards weight 0 a layer sinks below everything, however high its picture is.
        level[n] = weight[n] + samples[n].packed.b * (0.2 + material.layer_sharpness) * saturate(weight[n] * 6.0);
    }
    float top = max(max(level.x, level.y), max(level.z, level.w));
    float soft = lerp(0.9, 0.08, material.layer_sharpness);
    float4 part = max(level - top + soft, 0.0) * step(0.004, weight);
    part /= max(dot(part, 1.0), 1e-4);

    Ground g;
    g.base = float4(0, 0, 0, 1);
    g.bumps = 0.0;
    float3 packed = 0.0;
    for (uint k = 0; k < 4; ++k) {
        g.base.rgb += samples[k].color * part[k];
        g.bumps += samples[k].bumps * part[k];
        packed += samples[k].packed * part[k];
    }
    g.occlusion = packed.r;
    g.roughness = packed.g;
    g.height = packed.b;
    g.room = mask.a;
    return g;
}

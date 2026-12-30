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

// Where the pictures of a layer are read, and what the packed one says there.
struct LayerPlace {
    float2 uv, dx, dy;
    float3 packed;
};
struct LayerSample {
    float3 color;
    float2 bumps;
};

// `sink`: how far the picture moves where the ground is at its lowest, for this direction of view; 0: it is flat.
LayerPlace place_layer(uint layer, Texture2D<float4> packed, float2 uv, float2 dx, float2 dy, float2 sink) {
    Layer l = material.layers[layer];
    LayerPlace p;
    p.uv = uv * l.shape.xy;
    p.dx = dx * l.shape.xy;
    p.dy = dy * l.shape.xy;
    p.packed = float3(1.0, 1.0, 0.5);
    if ((material.flags >> (20 + 3 * layer) & 4) != 0) {
        if (any(sink != 0.0)) {
            // Two guesses are enough for stones and ruts. They do not hide each other as in walk_into.
            sink *= l.shape.xy;
            float low = 1.0 - packed.SampleGrad(material_samplers[0], p.uv, p.dx, p.dy).b;
            low = 0.5 * (low + 1.0 - packed.SampleGrad(material_samplers[0], p.uv + sink * low, p.dx, p.dy).b);
            p.uv += sink * low;
        }
        p.packed = packed.SampleGrad(material_samplers[0], p.uv, p.dx, p.dy).rgb;
    }
    p.packed.g *= l.color.w;
    return p;
}

LayerSample sample_layer(uint layer, Texture2D<float4> colors, Texture2D<float4> normals, LayerPlace p, float far) {
    Layer l = material.layers[layer];
    uint has = material.flags >> (20 + 3 * layer);
    LayerSample s;
    s.color = l.color.rgb;
    s.bumps = 0.0;
    if ((has & 1) != 0) {
        float3 picture = colors.SampleGrad(material_samplers[0], p.uv, p.dx, p.dy).rgb;
        if (far > 0.0) {
            // Another place of the same picture, much larger: the eye does not find the tiles any more.
            float2 turned = float2(p.uv.x * 0.191 + p.uv.y * 0.107, p.uv.y * 0.191 - p.uv.x * 0.107) + 0.37;
            float2 tx = float2(p.dx.x * 0.191 + p.dx.y * 0.107, p.dx.y * 0.191 - p.dx.x * 0.107);
            float2 ty = float2(p.dy.x * 0.191 + p.dy.y * 0.107, p.dy.y * 0.191 - p.dy.x * 0.107);
            picture = lerp(picture, colors.SampleGrad(material_samplers[0], turned, tx, ty).rgb, far);
        }
        s.color *= picture;
    }
    if ((has & 2) != 0) s.bumps = (normals.SampleGrad(material_samplers[0], p.uv, p.dx, p.dy).xy * 2.0 - 1.0) * l.shape.z;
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
    // The heights decide which layers are seen, so they come first: most places show only one or two of them.
    LayerPlace places[4];
    float4 level = -1.0;
    for (uint n = 0; n < 4; ++n) {
        places[n] = (LayerPlace)0;
        if (weight[n] < 0.004) continue;
        if (n == 0) places[n] = place_layer(0, metallic_roughness_map, uv, dx, dy, sink);
        else if (n == 1) places[n] = place_layer(1, translucency_map, uv, dx, dy, sink);
        else if (n == 2) places[n] = place_layer(2, extra_map_1, uv, dx, dy, sink);
        else places[n] = place_layer(3, extra_map_4, uv, dx, dy, sink);
        // Towards weight 0 a layer sinks below everything, however high its picture is.
        level[n] = weight[n] + places[n].packed.b * (0.2 + material.layer_sharpness) * saturate(weight[n] * 6.0);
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
        if (part[k] <= 0.0) continue;
        LayerSample l;
        if (k == 0) l = sample_layer(0, base_color_map, normal_map, places[0], far);
        else if (k == 1) l = sample_layer(1, detail_normal_map, detail_map, places[1], far);
        else if (k == 2) l = sample_layer(2, height_map, extra_map_0, places[2], far);
        else l = sample_layer(3, extra_map_2, extra_map_3, places[3], far);
        g.base.rgb += l.color * part[k];
        g.bumps += l.bumps * part[k];
        packed += places[k].packed * part[k];
    }
    g.occlusion = packed.r;
    g.roughness = packed.g;
    g.height = packed.b;
    g.room = mask.a;
    return g;
}

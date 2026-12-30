// Fog, for everything that is drawn into the lit picture. Include it after `frame`, `fog_volume` and `smooth_sampler`.
//
//   color = apply_fog(color, world, pixel);          // surfaces
//   float4 fog = fog_between(world, pixel);          // color * fog.a + fog.rgb, for colours that are multiplied already
//
// Without `volumetric_fog` it is a formula: density by height, and light of the sun that no shadow stops. With it, the
// passes "fog light" and "fog" have filled `fog_volume`: a grid in the shape of the view, whose slices get thicker with
// the distance. Behind its end the formula goes on.

// Share of the light that goes on in a direction (Henyey and Greenstein). All directions together give 1.
float phase_of(float cosine, float forward) {
    float g2 = forward * forward;
    float d = max(1.0 + g2 - 2.0 * forward * cosine, 1e-4);
    return (1.0 - g2) / (4.0 * PI * d * sqrt(d));
}
// Most of it straight on and a part back. Right before the sun there is a limit: a screen could show only a white hole.
float fog_phase(float cosine, float forward) {
    float share = phase_of(cosine, forward) * 0.75 + phase_of(cosine, forward * -0.4) * 0.25;
    return share / (1.0 + 0.5 * share);
}

// Metres of fog of full density above the height 0 of the fog, up to `y`: the integral of the density over the height.
float fog_column(float y) {
    float above = y - frame.fog_shape.x;
    return above <= 0.0 ? above : (1.0 - exp(-above * frame.fog_shape.y)) / frame.fog_shape.y;
}
float fog_density_at(float y) {
    return frame.fog_shape.y > 0.0 ? exp(-max(y - frame.fog_shape.x, 0.0) * frame.fog_shape.y) : 1.0;
}
// Metres of fog of full density between two distances on a line.
// `start`: height at which the line begins, `up`: how much it rises per metre.
float fog_length(float start, float up, float from, float to) {
    float way = max(to - from, 0.0);
    if (frame.fog_shape.y <= 0.0) return way;
    float low = start + up * from, high = start + up * to;
    return abs(high - low) < 0.01 ? way * fog_density_at(low) : (fog_column(high) - fog_column(low)) / up;
}

float fog_amount(float distance) {
    return frame.fog.w > 0.0 ? 1.0 - exp(-frame.fog.w * max(distance - frame.fog_start, 0.0)) : 0.0;
}
// Light of the fog itself, for fog so thick that nothing is seen behind it.
float3 fog_glow(float3 direction) {
    float3 color = frame.fog.rgb;
    if (frame.fog_sun.w > 0.0)
        color += frame.fog_sun.rgb * fog_phase(dot(direction, frame.directional[0].direction.xyz), frame.fog_shape.z);
    return color;
}
float4 fog_formula(float3 direction, float start, float from, float to) {
    float amount = 1.0 - exp(-frame.fog.w * fog_length(start, direction.y, max(from, frame.fog_start), to));
    return float4(fog_glow(direction) * amount, 1.0 - amount);
}

float4 fog_from_volume(float3 direction, float start, float2 pixel, float depth, float distance) {
    float slice = log2(max(depth, 1e-4)) * frame.fog_cells.x + frame.fog_cells.y;
    // One sample between the cells would show the grid. Four of them give a smooth curve (B-spline).
    float3 size;
    fog_volume.GetDimensions(size.x, size.y, size.z);
    float2 place = pixel * frame.size.zw * size.xy - 0.5;
    float2 cell = floor(place), f = place - cell;
    float2 w0 = (1.0 - f) * (1.0 - f) * (1.0 - f) / 6.0, w3 = f * f * f / 6.0;
    float2 w1 = 2.0 / 3.0 - f * f * (1.0 - 0.5 * f), w2 = 1.0 - w0 - w1 - w3;
    float2 a = w0 + w1, b = w2 + w3;
    float2 low = (cell - 0.5 + w1 / a) / size.xy, high = (cell + 1.5 + w3 / b) / size.xy;
    float4 fog;
    if (frame.quick_fog != 0) {
        // One of the four, each as often as it counts. Temporal anti-aliasing takes the mean over the pictures.
        float turn = float(frame.number % 64) * 5.588238;
        float2 random = float2(gradient_noise(pixel + turn), gradient_noise(pixel.yx + 31.0 + turn));
        fog = fog_volume.SampleLevel(smooth_sampler, float3(select(random < b, high, low), slice), 0);
    } else {
        fog = (fog_volume.SampleLevel(smooth_sampler, float3(low, slice), 0) * a.x +
               fog_volume.SampleLevel(smooth_sampler, float3(high.x, low.y, slice), 0) * b.x) * a.y +
              (fog_volume.SampleLevel(smooth_sampler, float3(low.x, high.y, slice), 0) * a.x +
               fog_volume.SampleLevel(smooth_sampler, float3(high, slice), 0) * b.x) * b.y;
    }
    // The first slice holds the fog up to its end.
    fog = lerp(float4(0, 0, 0, 1), fog, saturate(depth / frame.fog_cells.w));
    float end = frame.fog_cells.z * distance / max(depth, 1e-4);
    if (distance > end) {
        float4 behind = fog_formula(direction, start, end, distance);
        fog = float4(fog.rgb + behind.rgb * fog.a, fog.a * behind.a);
    }
    return fog;
}

// rgb: light that the fog adds between the camera and this place, a: part of the light from there that arrives.
float4 fog_between(float3 world, float2 pixel) {
    if (frame.fog.w <= 0.0 && frame.fog_cells.z <= 0.0) return float4(0, 0, 0, 1);
    float3 way = world - frame.camera.xyz;
    float depth = dot(way, frame.forward.xyz);
    float distance = frame.camera.w > 0.0 ? depth : length(way);
    float3 direction = frame.camera.w > 0.0 ? frame.forward.xyz : way / max(distance, 1e-5);
    float start = world.y - direction.y * distance;
    if (frame.fog_cells.z > 0.0) return fog_from_volume(direction, start, pixel, depth, distance);
    if (frame.fog_sun.w > 0.0 || frame.fog_shape.y > 0.0) return fog_formula(direction, start, 0.0, distance);
    float amount = fog_amount(distance);
    return float4(frame.fog.rgb * amount, 1.0 - amount);
}
// `arrives`: part of the light from that place that reaches the camera.
float3 apply_fog(float3 color, float3 world, float2 pixel, out float arrives) {
    if (frame.fog_cells.z <= 0.0 && frame.fog_sun.w <= 0.0 && frame.fog_shape.y <= 0.0) {  // fog of one colour
        float amount = fog_amount(frame.camera.w > 0.0 ? dot(world - frame.camera.xyz, frame.forward.xyz)
                                                       : distance(world, frame.camera.xyz));
        arrives = 1.0 - amount;
        return lerp(color, frame.fog.rgb, amount);
    }
    float4 fog = fog_between(world, pixel);
    arrives = fog.a;
    return color * fog.a + fog.rgb;
}
float3 apply_fog(float3 color, float3 world, float2 pixel) {
    float arrives;
    return apply_fog(color, world, pixel, arrives);
}
// The same for the sky. Fog that is the same at every height is 30 metres high there, so that it covers the horizon and
// not the sky above.
float3 apply_fog_to_sky(float3 color, float3 direction, float2 pixel) {
    if (frame.fog.w <= 0.0 && frame.fog_cells.z <= 0.0) return color;
    bool low = frame.fog_shape.y <= 0.0;
    if (low && frame.fog_cells.z <= 0.0 && frame.fog_sun.w <= 0.0)
        return lerp(color, frame.fog.rgb, fog_amount(30.0 / max(direction.y, 1e-4)));
    float distance = low ? 30.0 / max(direction.y, 1e-4) : 1e5;
    float4 fog;
    if (frame.fog_cells.z > 0.0) {
        fog = fog_from_volume(direction, frame.camera.y, pixel, distance * dot(direction, frame.forward.xyz), distance);
    } else {
        fog = fog_formula(direction, frame.camera.y, 0.0, distance);
    }
    return color * fog.a + fog.rgb;
}

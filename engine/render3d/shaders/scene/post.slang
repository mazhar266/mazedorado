// From the lit picture to the screen.
#include "common.slang"

ConstantBuffer<Frame> frame : register(b0, space1);
Texture2D<float4> picture : register(t0, space2);
Texture2D<float4> second : register(t1, space2);
Texture2D<float2> motion : register(t2, space2);
Texture2D<float> depth_picture : register(t3, space2);
SamplerState smooth_sampler : register(s0, space2);  // linear, clamp

struct Options {
    float4 size;         // of what is drawn, and 1 / size
    float4 source;       // size of `picture`, and 1 / size
    float strength;
    uint first;          // bloom: first step. temporal: no history. show: 1 if the target converts to sRGB itself
    uint tone_mapping;   // 0 none, 1 ACES, 2 AgX
    float sharpen;
    float2 offset;       // show: corner of the area in the target
    float history_scale; // temporal: exposure now / exposure then
    float unused;
};
[[vk::push_constant]] ConstantBuffer<Options> options : register(b0, space0);

[shader("vertex")]
Fullscreen fullscreenVertex(uint vertex : SV_VertexID) { return fullscreen_triangle(vertex, 0.5); }

// --- temporal anti-aliasing ---

// Bright pixels would dominate a mean and flicker; this makes them count less.
float3 squeeze(float3 c) { return c / (1.0 + max(c.r, max(c.g, c.b))); }
float3 unsqueeze(float3 c) { return c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-3); }
float3 to_ycocg(float3 c) {
    return float3(dot(c, float3(0.25, 0.5, 0.25)), dot(c, float3(0.5, 0, -0.5)), dot(c, float3(-0.25, 0.5, -0.25)));
}
float3 from_ycocg(float3 c) { return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }

// Catmull-Rom with 5 bilinear samples: sharper than one bilinear sample.
float4 sample_history(float2 uv) {
    float2 size = options.size.xy;
    float2 place = uv * size;
    float2 center = floor(place - 0.5) + 0.5;
    float2 f = place - center;
    float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    float2 w3 = f * f * (-0.5 + 0.5 * f);
    float2 w12 = w1 + w2;
    float2 at0 = (center - 1.0) / size, at3 = (center + 2.0) / size, at12 = (center + w2 / w12) / size;
    float4 sum = second.SampleLevel(smooth_sampler, float2(at12.x, at0.y), 0) * (w12.x * w0.y) +
                 second.SampleLevel(smooth_sampler, float2(at0.x, at12.y), 0) * (w0.x * w12.y) +
                 second.SampleLevel(smooth_sampler, at12, 0) * (w12.x * w12.y) +
                 second.SampleLevel(smooth_sampler, float2(at3.x, at12.y), 0) * (w3.x * w12.y) +
                 second.SampleLevel(smooth_sampler, float2(at12.x, at3.y), 0) * (w12.x * w3.y);
    float weight = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(sum / weight, 0.0);
}

[shader("fragment")]
float4 temporalFragment(Fullscreen v) : SV_Target {
    int2 pixel = int2(v.position.xy);
    int2 limit = int2(options.size.xy) - 1;
    float3 mean = 0, squares = 0, center = 0;
    float nearest = -1;
    int2 nearest_pixel = pixel;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            int2 at = clamp(pixel + int2(x, y), 0, limit);
            float3 c = to_ycocg(squeeze(picture.Load(int3(at, 0)).rgb));
            if (x == 0 && y == 0) center = c;
            mean += c;
            squares += c * c;
            // Edges move with the thing in front.
            float d = depth_picture.Load(int3(at, 0));
            if (d > nearest) {
                nearest = d;
                nearest_pixel = at;
            }
        }
    }
    if (options.first != 0) return float4(unsqueeze(from_ycocg(center)), 1.0);
    mean /= 9.0;
    float3 deviation = sqrt(max(squares / 9.0 - mean * mean, 0.0));

    float2 moved = motion.Load(int3(nearest_pixel, 0));
    if (nearest <= 0.0) {
        // The sky has no motion of its own: where was this direction in the last frame?
        float2 clip = float2(v.uv.x * 2.0 - 1.0, 1.0 - v.uv.y * 2.0);
        float4 near_point = mul(frame.inverse_view_projection, float4(clip, 1.0, 1.0));
        float3 direction = near_point.xyz / near_point.w - frame.camera.xyz;
        float4 now = mul(frame.steady_view_projection, float4(direction, 0.0));
        float4 before = mul(frame.previous_steady_view_projection, float4(direction, 0.0));
        moved = frame.camera.w > 0.0 || before.w <= 1e-5 || now.w <= 1e-5
                    ? 0.0
                    : (now.xy / now.w - before.xy / before.w) * float2(0.5, -0.5);
    }
    float2 old_uv = v.uv - moved;
    if (any(old_uv < 0.0) || any(old_uv > 1.0)) return float4(unsqueeze(from_ycocg(center)), 1.0);
    float3 history = to_ycocg(squeeze(sample_history(old_uv).rgb * options.history_scale));
    // Old light that does not fit to anything here is pulled towards what is here now (Salvi 2016).
    float3 away = history - mean;
    float3 units = abs(away) / max(deviation * 1.25, 1e-4);
    float most = max(units.x, max(units.y, units.z));
    if (most > 1.0) history = mean + away / most;
    float speed = length(moved * options.size.xy);
    float now_part = lerp(0.08, 0.2, saturate(speed * 0.1));
    return float4(unsqueeze(from_ycocg(lerp(history, center, now_part))), 1.0);
}

// --- bloom ---

float4 bright(float2 uv) { return float4(min(picture.SampleLevel(smooth_sampler, uv, 0).rgb, 1000.0), 1.0); }
float4 group_mean(float4 a, float4 b, float4 c, float4 d) {
    float4 sum = (a + b + c + d) * 0.25;
    // In the first step, single bright pixels count less, so they do not flicker (Karis 2013).
    if (options.first != 0) sum *= 1.0 / (1.0 + luminance(sum.rgb));
    return sum;
}
// To half the size, 13 samples (Jimenez 2014).
[shader("fragment")]
float4 bloomDownFragment(Fullscreen v) : SV_Target {
    float2 t = options.source.zw;
    float4 a = bright(v.uv + t * float2(-2, -2)), b = bright(v.uv + t * float2(0, -2)), c = bright(v.uv + t * float2(2, -2));
    float4 d = bright(v.uv + t * float2(-2, 0)), e = bright(v.uv), f = bright(v.uv + t * float2(2, 0));
    float4 g = bright(v.uv + t * float2(-2, 2)), h = bright(v.uv + t * float2(0, 2)), i = bright(v.uv + t * float2(2, 2));
    float4 j = bright(v.uv + t * float2(-1, -1)), k = bright(v.uv + t * float2(1, -1));
    float4 l = bright(v.uv + t * float2(-1, 1)), m = bright(v.uv + t * float2(1, 1));
    float4 sum = group_mean(j, k, l, m) * 0.5 + (group_mean(a, b, d, e) + group_mean(b, c, e, f) +
                 group_mean(d, e, g, h) + group_mean(e, f, h, i)) * 0.125;
    return float4(sum.rgb / sum.a, 1.0);
}
// To twice the size, mixed with the picture of that size (`second`).
[shader("fragment")]
float4 bloomUpFragment(Fullscreen v) : SV_Target {
    float2 t = options.source.zw;
    float3 sum = bright(v.uv).rgb * 4.0;
    sum += (bright(v.uv + t * float2(-1, 0)) + bright(v.uv + t * float2(1, 0)) + bright(v.uv + t * float2(0, -1)) +
            bright(v.uv + t * float2(0, 1))).rgb * 2.0;
    sum += (bright(v.uv + t * float2(-1, -1)) + bright(v.uv + t * float2(1, -1)) + bright(v.uv + t * float2(-1, 1)) +
            bright(v.uv + t * float2(1, 1))).rgb;
    return float4(lerp(second.SampleLevel(smooth_sampler, v.uv, 0).rgb, sum / 16.0, options.strength), 1.0);
}

// --- to the screen ---

// Fit of the ACES reference by Stephen Hill (MIT licence).
float3 aces(float3 c) {
    c = float3(dot(c, float3(0.59719, 0.35458, 0.04823)), dot(c, float3(0.07600, 0.90834, 0.01566)),
               dot(c, float3(0.02840, 0.13383, 0.83777)));
    c = (c * (c + 0.0245786) - 0.000090537) / (c * (0.983729 * c + 0.4329510) + 0.238081);
    return saturate(float3(dot(c, float3(1.60475, -0.53108, -0.07367)), dot(c, float3(-0.10208, 1.10813, -0.00605)),
                           dot(c, float3(-0.00327, -0.07276, 1.07602))));
}
// AgX by Troy Sobotka, polynomial fit by Benjamin Wrensch (MIT licence).
float3 agx(float3 c) {
    c = float3(dot(c, float3(0.842479062253094, 0.0784335999999992, 0.0792237451477643)),
               dot(c, float3(0.0423282422610123, 0.878468636469772, 0.0791661274605434)),
               dot(c, float3(0.0423756549057051, 0.0784336, 0.879142973793104)));
    c = saturate((log2(max(c, 1e-10)) + 12.47393) / (4.026069 + 12.47393));
    float3 c2 = c * c, c4 = c2 * c2;
    c = 15.5 * c4 * c2 - 40.14 * c4 * c + 31.96 * c4 - 6.868 * c2 * c + 0.4298 * c2 + 0.1191 * c - 0.00232;
    c = float3(dot(c, float3(1.19687900512017, -0.0980208811401368, -0.0990297440797205)),
               dot(c, float3(-0.0528968517574562, 1.15190312990417, -0.0989611768448433)),
               dot(c, float3(-0.0529716355144438, -0.0980434501171241, 1.15107367264116)));
    return pow(saturate(c), 2.2);  // to linear light
}

float3 finished(float2 uv) {
    float3 color = picture.SampleLevel(smooth_sampler, uv, 0).rgb;
    if (options.sharpen > 0.0) {
        // Only as far as the neighbours go, so there are no halos.
        float2 t = options.source.zw;
        float3 a = squeeze(picture.SampleLevel(smooth_sampler, uv + float2(t.x, 0), 0).rgb);
        float3 b = squeeze(picture.SampleLevel(smooth_sampler, uv - float2(t.x, 0), 0).rgb);
        float3 c = squeeze(picture.SampleLevel(smooth_sampler, uv + float2(0, t.y), 0).rgb);
        float3 d = squeeze(picture.SampleLevel(smooth_sampler, uv - float2(0, t.y), 0).rgb);
        float3 e = squeeze(color);
        float3 low = min(e, min(min(a, b), min(c, d))), high = max(e, max(max(a, b), max(c, d)));
        color = unsqueeze(clamp(e + (e - (a + b + c + d) * 0.25) * options.sharpen, low, high));
    }
    if (options.strength > 0.0) color = lerp(color, second.SampleLevel(smooth_sampler, uv, 0).rgb, options.strength);
    if (options.tone_mapping == 1) return aces(color);
    if (options.tone_mapping == 2) return agx(color);
    return saturate(color);
}
// Less than one step of 8 bits, so that slow gradients have no bands.
float3 dither(float3 color, float2 pixel) { return color + (gradient_noise(pixel) - 0.5) / 255.0; }

[shader("fragment")]
float4 showFragment(Fullscreen v) : SV_Target {
    float2 uv = (v.position.xy - options.offset) * options.size.zw;
    float3 color = dither(srgb_from_linear(finished(uv)), v.position.xy);
    return float4(color, 1.0);
}
// For smoothEdgesFragment: brightness in alpha.
[shader("fragment")]
float4 encodeFragment(Fullscreen v) : SV_Target {
    float3 color = srgb_from_linear(finished(v.uv));
    return float4(color, luminance(color));
}

// Anti-aliasing from one picture, after the idea of FXAA (Lottes 2009): finds edges by their brightness, follows them to
// both ends and moves the sample across the edge. Where there is no edge, the picture stays as it is.
[shader("fragment")]
float4 smoothEdgesFragment(Fullscreen v) : SV_Target {
    float2 uv = (v.position.xy - options.offset) * options.size.zw;
    float2 t = options.source.zw;
    float4 center = picture.SampleLevel(smooth_sampler, uv, 0);
    float m = center.a;
    float n = picture.SampleLevel(smooth_sampler, uv + float2(0, -t.y), 0).a;
    float s = picture.SampleLevel(smooth_sampler, uv + float2(0, t.y), 0).a;
    float w = picture.SampleLevel(smooth_sampler, uv + float2(-t.x, 0), 0).a;
    float e = picture.SampleLevel(smooth_sampler, uv + float2(t.x, 0), 0).a;
    float high = max(m, max(max(n, s), max(w, e))), low = min(m, min(min(n, s), min(w, e)));
    float contrast = high - low;
    if (contrast < max(0.04, high * 0.125)) return float4(dither(center.rgb, v.position.xy), 1.0);
    float nw = picture.SampleLevel(smooth_sampler, uv + float2(-t.x, -t.y), 0).a;
    float ne = picture.SampleLevel(smooth_sampler, uv + float2(t.x, -t.y), 0).a;
    float sw = picture.SampleLevel(smooth_sampler, uv + float2(-t.x, t.y), 0).a;
    float se = picture.SampleLevel(smooth_sampler, uv + float2(t.x, t.y), 0).a;
    float across_y = abs(nw + ne - 2.0 * n) + 2.0 * abs(w + e - 2.0 * m) + abs(sw + se - 2.0 * s);
    float across_x = abs(nw + sw - 2.0 * w) + 2.0 * abs(n + s - 2.0 * m) + abs(ne + se - 2.0 * e);
    // The larger change is across the edge.
    bool flat = across_x >= across_y;
    float2 across = flat ? float2(0, t.y) : float2(t.x, 0);
    float2 along = flat ? float2(t.x, 0) : float2(0, t.y);
    float before = flat ? n : w, after = flat ? s : e;
    float change_before = abs(before - m), change_after = abs(after - m);
    if (change_before > change_after) across = -across;
    float edge = 0.5 * (m + (change_before > change_after ? before : after));
    float gradient = 0.25 * max(change_before, change_after);

    float2 start = uv + across * 0.5;
    static const float kSteps[8] = { 1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0 };
    float2 low_end = start, high_end = start;
    float low_change = 0, high_change = 0;
    bool low_done = false, high_done = false;
    for (int i = 0; i < 8 && !(low_done && high_done); ++i) {
        if (!low_done) {
            low_end -= along * kSteps[i];
            low_change = picture.SampleLevel(smooth_sampler, low_end, 0).a - edge;
            low_done = abs(low_change) >= gradient;
        }
        if (!high_done) {
            high_end += along * kSteps[i];
            high_change = picture.SampleLevel(smooth_sampler, high_end, 0).a - edge;
            high_done = abs(high_change) >= gradient;
        }
    }
    float to_low = flat ? uv.x - low_end.x : uv.y - low_end.y;
    float to_high = flat ? high_end.x - uv.x : high_end.y - uv.y;
    float end_change = to_low < to_high ? low_change : high_change;
    float shift = (end_change < 0.0) != (m - edge < 0.0) ? 0.5 - min(to_low, to_high) / (to_low + to_high) : 0.0;
    // Single pixels and thin lines.
    float mean = (2.0 * (n + s + w + e) + nw + ne + sw + se) / 12.0;
    float thin = smoothstep(0.0, 1.0, saturate(abs(mean - m) / contrast));
    shift = max(shift, thin * thin * 0.4);
    return float4(dither(picture.SampleLevel(smooth_sampler, uv + across * shift, 0).rgb, v.position.xy), 1.0);
}

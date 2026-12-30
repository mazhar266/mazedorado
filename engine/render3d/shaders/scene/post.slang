// From the lit picture to the screen.
#include "common.slang"

ConstantBuffer<Frame> frame : register(b0, space1);
Texture2D<float4> picture : register(t0, space2);
Texture2D<float4> second : register(t1, space2);
Texture2D<float2> motion : register(t2, space2);
Texture2D<float> depth_picture : register(t3, space2);
StructuredBuffer<float> exposure : register(t4, space2);  // see camera.slang
Texture2D<float> last_depth : register(t5, space2);  // of the last picture, small like depth_picture
SamplerState smooth_sampler : register(s0, space2);  // linear, clamp

// The last look of the picture. Without changes `active` is 0.
struct Finish {
    float3 lift;
    float contrast;
    float3 gamma;             // 1 / of what the Environment says
    float saturation;
    float3 gain;
    float vignette;
    float4 white[3];          // rows: colour of the light
    float grain;
    uint active;
    uint automatic_exposure;  // 0, or the place in `exposure`
    float unused;
};
ConstantBuffer<Finish> finish : register(b1, space1);

struct Options {
    float4 size;         // of what is drawn, and 1 / size
    float4 source;       // size of `picture`, and 1 / size
    float strength;
    uint first;          // bloom: first step. temporal: no history
    uint tone_mapping;   // 0 none, 1 ACES, 2 AgX
    float sharpen;
    float2 offset;       // show: corner of the area in the target
    float history_scale; // temporal: exposure now / exposure then
    uint knows_depth;    // upscale: 1 if there is a `last_depth`
    float2 jitter;       // upscale: where this picture was taken inside of its pixels, in pixels
    float2 unused;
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

// The last pictures at a place between their pixels, with 5 bilinear samples: sharper than one. `sharp`: 0.5 is the curve
// of Catmull and Rom. More makes up for what is lost when a thing moves by parts of a pixel and is taken from there again
// and again. `middle`: alpha of the sample in the middle.
float4 sample_history(float2 uv, float sharp, out float middle) {
    float2 size = options.size.xy;
    float2 place = uv * size;
    float2 center = floor(place - 0.5) + 0.5;
    float2 f = place - center;
    float2 w0 = f * (-sharp + f * (2.0 * sharp - sharp * f));
    float2 w1 = 1.0 + f * f * (sharp - 3.0 + (2.0 - sharp) * f);
    float2 w2 = f * (sharp + f * (3.0 - 2.0 * sharp + (sharp - 2.0) * f));
    float2 w3 = f * f * (-sharp + sharp * f);
    float2 w12 = w1 + w2;
    float2 at0 = (center - 1.0) / size, at3 = (center + 2.0) / size, at12 = (center + w2 / w12) / size;
    float4 center_sample = second.SampleLevel(smooth_sampler, at12, 0);
    middle = center_sample.a;
    float4 sum = second.SampleLevel(smooth_sampler, float2(at12.x, at0.y), 0) * (w12.x * w0.y) +
                 second.SampleLevel(smooth_sampler, float2(at0.x, at12.y), 0) * (w0.x * w12.y) +
                 center_sample * (w12.x * w12.y) +
                 second.SampleLevel(smooth_sampler, float2(at3.x, at12.y), 0) * (w3.x * w12.y) +
                 second.SampleLevel(smooth_sampler, float2(at12.x, at3.y), 0) * (w12.x * w3.y);
    float weight = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(sum / weight, 0.0);
}
float4 sample_history(float2 uv) {
    float middle;
    return sample_history(uv, 0.5, middle);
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

// Where the thing at this place was in the last picture. Edges move with what is in front.
float2 motion_at(float2 uv, int2 pixel, out float depth) {
    int2 limit = int2(frame.size.xy) - 1, nearest_pixel = pixel;
    depth = -1.0;
    // The middle and the corners.
    static const int2 kPlaces[5] = { int2(0, 0), int2(-1, -1), int2(1, -1), int2(-1, 1), int2(1, 1) };
    for (int i = 0; i < 5; ++i) {
        int2 at = clamp(pixel + kPlaces[i], 0, limit);
        float d = depth_picture.Load(int3(at, 0));
        if (d > depth) {
            depth = d;
            nearest_pixel = at;
        }
    }
    if (depth > 0.0) return motion.Load(int3(nearest_pixel, 0));
    // The sky has no motion of its own.
    float2 clip = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float4 near_point = mul(frame.inverse_view_projection, float4(clip, 1.0, 1.0));
    float3 direction = near_point.xyz / near_point.w - frame.camera.xyz;
    float4 now = mul(frame.steady_view_projection, float4(direction, 0.0));
    float4 before = mul(frame.previous_steady_view_projection, float4(direction, 0.0));
    if (frame.camera.w > 0.0 || before.w <= 1e-5 || now.w <= 1e-5) return 0.0;
    return (now.xy / now.w - before.xy / before.w) * float2(0.5, -0.5);
}

// Metres in front of the camera. 0: the sky.
float metres_of(float depth) { return frame.projection[2].w / max(depth + frame.projection[2].z, 1e-7); }
// Whether something else was in front of this place in the last picture. Then its colours have to go, also when they
// would fit: a leg in front of leaves is as dark as some of the leaves. `depth`: now, of the closest thing around.
bool was_covered(float2 uv, float2 old_uv, float depth) {
    if (options.knows_depth == 0 || frame.camera.w > 0.0) return false;
    float metres = 1e6;
    if (depth > 0.0) {
        float4 world = mul(frame.inverse_view_projection, float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth, 1.0));
        metres = mul(frame.previous_steady_view_projection, world / world.w).w;
    }
    // All four pixels there: half covered ones have a part of this place, and thin leaves come and go.
    int2 corner = int2(floor(old_uv * frame.size.xy - 0.5)), limit = int2(frame.size.xy) - 1;
    float furthest = 1.0;
    for (int i = 0; i < 4; ++i)
        furthest = min(furthest, last_depth.Load(int3(clamp(corner + int2(i & 1, i >> 1), 0, limit), 0)));
    return furthest > 0.0 && metres_of(furthest) < metres * 0.9 - 0.05;
}

// Anti-aliasing and scaling at once: every picture has its samples at other places, and here they are put where they
// belong in a picture of full size. Alpha remembers how much has been collected at a place, so that a new place takes
// what is there and an old one stays calm, also with leaves and grass that are thinner than a pixel.
[shader("fragment")]
float4 upscaleFragment(Fullscreen v) : SV_Target {
    float2 scale = options.source.xy * options.size.zw;  // small pixels per large one
    // The place in the small picture. Its pixel i shows what is at i + 0.5 - jitter.
    float2 place = v.uv * options.source.xy + options.jitter;
    int2 pixel = int2(floor(place)), limit = int2(options.source.xy) - 1;
    // Weights of the 3 x 3 pixels around: for the pixel itself, about as sharp as the mean over a pixel of the result, and
    // for what is to be expected here.
    float2 middle_away = float2(pixel) + 0.5 - place;
    float3 away_x = middle_away.x + float3(-1, 0, 1), away_y = middle_away.y + float3(-1, 0, 1);
    float3 near_x = exp(-0.6 * away_x * away_x), near_y = exp(-0.6 * away_y * away_y);
    away_x /= scale.x;
    away_y /= scale.y;
    float3 own_x = exp(-3.5 * away_x * away_x), own_y = exp(-3.5 * away_y * away_y);
    float3 mean = 0.0, squares = 0.0, sum = 0.0, low = 1.0, high = 0.0;
    float weight = 0.0, box_weight = 0.0, closest = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            int2 at = pixel + int2(x, y);
            float3 c = squeeze(picture.Load(int3(clamp(at, 0, limit), 0)).rgb);
            low = min(low, c);
            high = max(high, c);
            c = to_ycocg(c);
            float w = own_x[x + 1] * own_y[y + 1];
            sum += c * w;
            weight += w;
            closest = max(closest, w);
            float b = near_x[x + 1] * near_y[y + 1];
            mean += c * b;
            squares += c * c * b;
            box_weight += b;
        }
    }
    float3 now = sum / max(weight, 1e-5);
    mean /= box_weight;
    float3 deviation = sqrt(max(squares / box_weight - mean * mean, 0.0));
    float share = clamp(closest, 0.02, 1.0);

    float depth;
    int2 middle = clamp(int2(v.uv * frame.size.xy), 0, int2(frame.size.xy) - 1);
    float2 moved = motion_at(v.uv, middle, depth);
    float2 old_uv = v.uv - moved;
    if (options.first != 0 || any(old_uv < 0.0) || any(old_uv > 1.0) || was_covered(v.uv, old_uv, depth)) {
        // One picture alone has steps along its edges and single dots in hair. The pixels around make them soft.
        return float4(max(unsqueeze(from_ycocg(lerp(mean, now, 0.4))), 0.0), share);
    }
    // What moves by parts of a pixel gets softer each time it is taken from the last picture. Then the memory is shorter,
    // and the samples from it are sharper.
    float2 way = frac(moved * options.size.xy);
    way = 4.0 * way * (1.0 - way);
    float between = max(way.x, way.y);
    float collected;
    float4 before = sample_history(old_uv, lerp(0.5, 0.75, between), collected);
    float3 history = to_ycocg(squeeze(before.rgb * options.history_scale));
    float speed = length(moved * options.size.xy);
    // Old light that does not fit to anything here is pulled towards what is here now. Where nothing moves and much has
    // been collected, more is allowed: thin leaves are in one picture and not in the next. Things that move collect less
    // than that, so the places that they leave get no such permission.
    float calm = saturate((collected - 6.0) / 2.0) * saturate(1.0 - speed * 2.0);
    float3 room = deviation * lerp(1.0, 2.5, calm) + 1e-4;
    float3 away = history - mean;
    float3 units = abs(away) / room;
    float most = max(units.x, max(units.y, units.z));
    if (most > 1.0) {
        history = mean + away / most;
        collected *= lerp(1.0, 0.4, saturate((most - 1.0) * 0.5));
    }
    // The limits above allow colours that are nowhere around, such as blue between red and green spots.
    history = to_ycocg(clamp(from_ycocg(history), low - calm, high + calm));
    collected = min(collected, lerp(16.0, 4.0, max(saturate(speed), between)));
    // As above, less and less while pictures are collected.
    now = lerp(mean, now, lerp(0.4, 1.0, saturate(collected * 0.5)));
    float3 result = lerp(history, now, share / (collected + share));
    return float4(max(unsqueeze(from_ycocg(result)), 0.0), collected + share);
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

// On linear light: vignette, white, contrast, saturation.
float3 developed(float3 color, float2 uv) {
    if (finish.vignette > 0.0) {
        float2 p = (uv - 0.5) * float2(options.size.x * options.size.w, 1.0) * 1.2;
        float fall = 1.0 + dot(p, p);
        color *= lerp(1.0, 1.0 / (fall * fall), finish.vignette);  // as a wide lens does
    }
    color = max(float3(dot(finish.white[0].xyz, color), dot(finish.white[1].xyz, color),
                       dot(finish.white[2].xyz, color)), 0.0);
    color = 0.18 * pow(max(color, 1e-6) / 0.18, finish.contrast);
    float gray = luminance(color);
    return max(gray + (color - gray) * finish.saturation, 0.0);
}
// On the colours of the screen: lift, gamma, gain, grain.
float3 printed(float3 color, float2 pixel) {
    if (finish.active == 0) return color;
    color = saturate(finish.gain * (color + finish.lift * (1.0 - color)));
    color = pow(color, finish.gamma);
    if (finish.grain > 0.0) {
        // Grains are a little larger than a pixel of a large screen, and seen best in the middle tones.
        float2 p = pixel * min(1080.0 * options.size.w, 1.0);
        uint2 cell = uint2(p) + uint2(frame.number * 97, frame.number * 57);
        uint h = cell.x * 374761393u + cell.y * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        uint h2 = (h ^ (h >> 16)) * 2246822519u;
        float n = (float(h >> 16) + float(h2 >> 16)) / 65535.0 - 1.0;
        float gray = luminance(color);
        color = saturate(color + n * finish.grain * 0.12 * (0.25 + 3.0 * gray * (1.0 - gray)));
    }
    return color;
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
    if (finish.automatic_exposure != 0) color *= exposure[finish.automatic_exposure];
    if (finish.active != 0) color = developed(color, uv);
    if (options.tone_mapping == 1) return aces(color);
    if (options.tone_mapping == 2) return agx(color);
    return saturate(color);
}
// Less than one step of 8 bits, so that slow gradients have no bands.
float3 dither(float3 color, float2 pixel) { return color + (gradient_noise(pixel) - 0.5) / 255.0; }

[shader("fragment")]
float4 showFragment(Fullscreen v) : SV_Target {
    float2 uv = (v.position.xy - options.offset) * options.size.zw;
    float3 color = dither(printed(srgb_from_linear(finished(uv)), v.position.xy), v.position.xy);
    return float4(color, 1.0);
}
// For smoothEdgesFragment: brightness in alpha.
[shader("fragment")]
float4 encodeFragment(Fullscreen v) : SV_Target {
    float3 color = printed(srgb_from_linear(finished(v.uv)), v.position.xy);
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

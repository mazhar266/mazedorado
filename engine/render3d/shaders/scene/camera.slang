// The camera as a thing of glass and film: blur before and behind the distance that it is set to ("lens..."), blur of what
// moves while the shutter is open ("motion..."), and exposure that follows the brightness ("exposure...").
#include "common.slang"

ConstantBuffer<Frame> frame : register(b0, space1);
Texture2D<float4> colors : register(t0, space1);     // the picture so far
Texture2D<float> depth_picture : register(t1, space1);
Texture2D<float2> motion : register(t2, space1);
Texture2D<float4> tiles : register(t3, space1);      // the largest blur in each part of the picture; later: the small one
Texture2D<float4> blurred : register(t4, space1);
RWTexture2D<float4> output : register(u0, space1);
RWStructuredBuffer<uint> counts : register(u1, space1);  // kBins numbers, then the state of the exposure as floats
SamplerState smooth_sampler : register(s0, space1);

struct Options {
    float4 size;          // of `output`, and 1 / size
    float4 source;        // of `colors`
    float focus;          // metres
    float lens;           // radius of the blur of a point very far away, as a part of the height of the picture
    float largest;        // the same: no blur is larger
    uint rings;
    float shutter;        // part of the motion of one picture
    float seconds;        // since the last picture; less than 0: start anew
    float speed;
    float low, high;      // stops
    float2 unused;
    uint flags;           // 1: the sky moves with the camera
};
[[vk::push_constant]] ConstantBuffer<Options> options : register(b0, space0);

static const int kTile = 16;  // pixels of the picture that a tile stands for
static const uint kBins = 128;

float depth_of(float2 uv) {
    int2 pixel = clamp(int2(uv * frame.size.xy), 0, int2(frame.size.xy) - 1);
    return depth_picture.Load(int3(pixel, 0));
}

// --- the lens ---

// Radius of the disc that a point becomes, in parts of the height of the picture. Negative: before the sharp distance.
float disc_of(float depth) {
    if (depth <= 0.0) return min(options.lens, options.largest);
    float distance = max(linear_depth(depth, frame.projection), 1e-3);
    return clamp(options.lens * (distance - options.focus) / distance, -options.largest, options.largest);
}

// Half the size: colour, and in alpha the radius in pixels of this size.
[shader("compute")]
[numthreads(8, 8, 1)]
void lensPrepareMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(options.size.xy))) return;
    float2 uv = (float2(id.xy) + 0.5) * options.size.zw;
    float2 t = options.source.zw * 0.5;
    static const float2 kPlaces[4] = { float2(-1, -1), float2(1, -1), float2(-1, 1), float2(1, 1) };
    // Of four pixels, those with the same distance as the closest one count.
    float disc[4];
    float nearest = 1e9;
    for (uint i = 0; i < 4; ++i) {
        disc[i] = disc_of(depth_of(uv + kPlaces[i] * t)) * options.size.y;
        nearest = min(nearest, disc[i]);
    }
    float3 sum = 0.0;
    float weight = 0.0;
    for (uint n = 0; n < 4; ++n) {
        float3 c = min(colors.SampleLevel(smooth_sampler, uv + kPlaces[n] * t, 0).rgb, 500.0);
        float w = saturate(1.0 - abs(disc[n] - nearest) * 0.5) + 1e-3;
        sum += c * w;
        weight += w;
    }
    output[id.xy] = float4(sum / weight, nearest);
}

// x: the largest radius before the sharp distance, y: behind it, in a tile of the picture above.
[shader("compute")]
[numthreads(8, 8, 1)]
void lensTilesMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(options.size.xy))) return;
    int2 first = int2(id.xy) * (kTile / 2), last = int2(options.source.xy) - 1;
    float2 most = 0.0;
    for (int y = 0; y < kTile / 2; ++y) {
        for (int x = 0; x < kTile / 2; ++x) {
            float r = colors.Load(int3(min(first + int2(x, y), last), 0)).a;
            most = max(most, float2(-r, r));
        }
    }
    output[id.xy] = float4(most, 0, 0);
}

// A disc of samples. rgb: what is seen through it, a: how much of it things before the sharp distance cover.
[shader("compute")]
[numthreads(8, 8, 1)]
void lensBlurMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(options.size.xy))) return;
    float2 uv = (float2(id.xy) + 0.5) * options.size.zw;
    float4 middle = colors.Load(int3(id.xy, 0));
    // Blurred things before others cover more than their own pixels, so ask the tiles around.
    int2 tile = int2(id.xy) / (kTile / 2);
    uint2 tile_count;
    tiles.GetDimensions(tile_count.x, tile_count.y);
    float before = 0.0;
    int wide = int(ceil(options.largest * options.size.y / float(kTile / 2)));
    for (int ty = -wide; ty <= wide; ++ty)
        for (int tx = -wide; tx <= wide; ++tx) {
            int2 at = tile + int2(tx, ty);
            if (any(at < 0) || any(at >= int2(tile_count))) continue;
            float r = tiles.Load(int3(at, 0)).x;
            // Does it reach this tile at all?
            if (r > (float(max(abs(tx), abs(ty))) - 1.0) * float(kTile / 2)) before = max(before, r);
        }
    float radius = max(before, abs(middle.a));
    if (radius < 0.5) {
        output[id.xy] = float4(middle.rgb, 0.0);
        return;
    }
    // Before the sharp distance the middle says nothing about what is behind it.
    float far_weight = middle.a > -0.5 ? 0.5 : 1e-3, near_weight = saturate(-middle.a);
    float3 far_sum = middle.rgb * far_weight, near_sum = middle.rgb * near_weight;
    float near_cover = near_weight * square(radius / max(-middle.a, 1.0)), total = 1.0;
    float turn = gradient_noise(float2(id.xy)) * 2.0 * PI;  // hides the rings
    float margin = max(radius / float(options.rings), 1.0);
    for (uint ring = 1; ring <= options.rings; ++ring) {
        uint count = ring * 7;
        float r = (float(ring) - 0.25) / float(options.rings) * radius;
        for (uint i = 0; i < count; ++i) {
            float angle = (float(i) + 0.5 * float(ring & 1)) / float(count) * 2.0 * PI + turn / float(count);
            float2 there = uv + float2(cos(angle), sin(angle)) * r * options.size.zw;
            // Not between two pixels: a radius between that of a sharp and a blurred thing would belong to neither.
            float4 c = colors.Load(int3(clamp(int2(there * options.size.xy), 0, int2(options.size.xy) - 1), 0));
            // Behind: only as wide as this place itself is blurred, so that nothing sharp spreads.
            float w = saturate((max(min(c.a, middle.a), 0.0) - r) / margin + 1.0) * saturate(c.a);
            far_sum += c.rgb * w;
            far_weight += w;
            w = saturate((-c.a - r) / margin + 1.0) * saturate(-c.a);
            // A large disc spreads its light over more pixels.
            float cover = w * square(radius / max(-c.a, 1.0));
            near_sum += c.rgb * w;
            near_weight += w;
            near_cover += min(cover, 4.0);
            total += 1.0;
        }
    }
    near_cover = saturate(near_cover / total);
    float3 far = far_sum / far_weight;
    float3 near = near_sum / max(near_weight, 1e-4);
    output[id.xy] = float4(lerp(far, near, near_cover), near_cover);
}

// Whether a pixel of the small picture may give its colour to a place whose disc has the radius `own`: something sharp
// must not spread into what is blurred behind it.
float fits(float4 seen, float radius, float own) {
    return saturate(1.5 - abs(radius - own) / max(min(abs(radius), abs(own)), 0.25)) + seen.a;
}

// Closes what is left between the samples.
[shader("compute")]
[numthreads(8, 8, 1)]
void lensFillMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(options.size.xy))) return;
    int2 at = int2(id.xy), last = int2(options.size.xy) - 1;
    float own = tiles.Load(int3(at, 0)).a;
    float4 sum = colors.Load(int3(at, 0)) * 4.0;
    float weight = 4.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            if (x == 0 && y == 0) continue;
            int3 there = int3(clamp(at + int2(x, y), 0, last), 0);
            float4 c = colors.Load(there);
            float w = fits(c, tiles.Load(there).a, own) * (x != 0 && y != 0 ? 1.0 : 2.0);
            sum += c * w;
            weight += w;
        }
    }
    output[id.xy] = sum / weight;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void lensApplyMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(options.size.xy))) return;
    float2 uv = (float2(id.xy) + 0.5) * options.size.zw;
    float3 sharp = colors.Load(int3(id.xy, 0)).rgb;
    float disc = disc_of(depth_of(uv));
    float2 place = uv * options.source.xy - 0.5;
    int2 first = int2(floor(place)), last = int2(options.source.xy) - 1;
    float2 f = place - floor(place);
    float4 soft = 0.0;
    float weight = 0.0;
    for (int i = 0; i < 4; ++i) {
        int2 step = int2(i & 1, i >> 1);
        int3 at = int3(clamp(first + step, 0, last), 0);
        float4 c = blurred.Load(at);
        float w = (step.x == 0 ? 1.0 - f.x : f.x) * (step.y == 0 ? 1.0 - f.y : f.y) *
                  (fits(c, tiles.Load(at).a, disc * options.source.y) + 1e-3);
        soft += c * w;
        weight += w;
    }
    soft /= weight;
    float radius = abs(disc) * options.size.y;
    // Blur of less than half a pixel is none; from one and a half on the small picture is good enough.
    float part = smoothstep(0.5, 1.75, radius);
    part = part + soft.a - part * soft.a;
    output[id.xy] = float4(lerp(sharp, soft.rgb, part), 1.0);
}

// --- motion ---

// Pixels of the picture that this place has moved while the shutter was open; half of it to each side.
float2 way_of(float2 uv) {
    int2 pixel = clamp(int2(uv * frame.size.xy), 0, int2(frame.size.xy) - 1);
    float2 moved = motion.Load(int3(pixel, 0));
    if (depth_picture.Load(int3(pixel, 0)) <= 0.0) {
        moved = 0.0;
        if ((options.flags & 1) != 0) {
            float4 p = mul(frame.inverse_view_projection, float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 1.0, 1.0));
            float3 direction = p.xyz / p.w - frame.camera.xyz;
            float4 now = mul(frame.steady_view_projection, float4(direction, 0.0));
            float4 before = mul(frame.previous_steady_view_projection, float4(direction, 0.0));
            if (now.w > 1e-5 && before.w > 1e-5)
                moved = (now.xy / now.w - before.xy / before.w) * float2(0.5, -0.5);
        }
    }
    float2 way = moved * options.source.xy * options.shutter;
    float length2 = dot(way, way), most = options.largest * options.source.y;
    return length2 > most * most ? way * (most / sqrt(length2)) : way;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void motionTilesMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(options.size.xy))) return;
    float2 longest = 0.0;
    for (int y = 0; y < kTile; y += 2) {
        for (int x = 0; x < kTile; x += 2) {
            float2 way = way_of((float2(int2(id.xy) * kTile + int2(x, y)) + 0.5) * options.source.zw);
            if (dot(way, way) > dot(longest, longest)) longest = way;
        }
    }
    output[id.xy] = float4(longest, 0, 0);
}

// After McGuire and others (2012): looks along the longest way nearby, and takes what is in front or moves over here.
[shader("compute")]
[numthreads(8, 8, 1)]
void motionBlurMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(options.size.xy))) return;
    float3 middle = colors.Load(int3(id.xy, 0)).rgb;
    float2 uv = (float2(id.xy) + 0.5) * options.size.zw;
    float noise = gradient_noise(float2(id.xy) + float(frame.number % 64) * 5.588238);
    // The edges of the tiles would be seen, so the border between them is rough.
    int2 tile = int2((float2(id.xy) + (float2(noise, frac(noise * 7.3)) - 0.5) * float(kTile) * 0.75) / float(kTile));
    uint2 count;
    tiles.GetDimensions(count.x, count.y);
    float2 longest = 0.0;
    int wide = max(int(ceil(options.largest * options.size.y * 0.5 / float(kTile))), 1);
    for (int y = -wide; y <= wide; ++y) {
        for (int x = -wide; x <= wide; ++x) {
            float2 way = tiles.Load(int3(clamp(tile + int2(x, y), 0, int2(count) - 1), 0)).xy;
            // Only ways that lead here.
            float reach = length(way) * 0.5 + float(kTile);
            if (length(float2(x, y)) * float(kTile) <= reach && dot(way, way) > dot(longest, longest)) longest = way;
        }
    }
    if (dot(longest, longest) < 1.0) {
        output[id.xy] = float4(middle, 1.0);
        return;
    }
    float2 own = way_of(uv);
    float own_length = length(own);
    float distance = linear_depth(depth_of(uv), frame.projection);
    const uint kSamples = 12;
    float weight = 1.0 / max(own_length, 1.0);
    float3 sum = middle * weight;
    for (uint i = 0; i < kSamples; ++i) {
        float t = (float(i) + noise) / float(kSamples) - 0.5;
        // Half of them along the own way, for things that turn.
        float2 way = (i & 1) != 0 && own_length > 1.0 ? own : longest;
        float2 step = way * t;
        float2 there = uv + step * options.size.zw;
        if (any(there < 0.0) || any(there > 1.0)) continue;
        float away = length(step);
        float other = length(way_of(there)) * 0.5;
        float d = linear_depth(depth_of(there), frame.projection);
        float soft = 0.05 * min(d, distance) + 0.05;
        float before = saturate(1.0 + (distance - d) / soft), behind = saturate(1.0 + (d - distance) / soft);
        float w = before * saturate(other - away + 1.0) / max(other, 1.0) * 0.5 +
                  behind * saturate(own_length * 0.5 - away + 1.0) / max(own_length * 0.5, 1.0) * 0.5;
        sum += colors.SampleLevel(smooth_sampler, there, 0).rgb * w;
        weight += w;
    }
    output[id.xy] = float4(sum / weight, 1.0);
}

// --- exposure ---

static const float kDarkest = -14.0, kStops = 28.0;  // what the bins cover

[shader("compute")]
[numthreads(8, 8, 1)]
void exposureCountMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(options.size.xy))) return;
    float2 uv = (float2(id.xy) + 0.5) * options.size.zw;
    float3 c = colors.SampleLevel(smooth_sampler, uv, 0).rgb;
    float stops = log2(max(luminance(c), 1e-6));
    uint bin = uint(clamp((stops - kDarkest) / kStops * float(kBins), 0.0, float(kBins - 1)));
    // What is in the middle of the picture is more important.
    float2 p = uv * 2.0 - 1.0;
    uint weight = uint(8.0 * exp(-dot(p, p)) + 1.0);
    InterlockedAdd(counts[bin], weight);
}

// Finds the brightness between the dark and the bright parts, goes towards it, and empties the bins.
// The state: how many stops are added, what was measured, how long something else has been measured.
[shader("compute")]
[numthreads(1, 1, 1)]
void exposureMain() {
    uint total = 0;
    for (uint i = 0; i < kBins; ++i) total += counts[i];
    float low = float(total) * 0.4, high = float(total) * 0.92;  // neither shadows nor lamps
    float passed = 0.0, sum = 0.0, weight = 0.0;
    for (uint n = 0; n < kBins; ++n) {
        float here = float(counts[n]);
        float inside = max(min(passed + here, high) - max(passed, low), 0.0);
        sum += inside * ((float(n) + 0.5) / float(kBins) * kStops + kDarkest);
        weight += inside;
        passed += here;
        counts[n] = 0;
    }
    float measured = weight > 0.0 ? sum / weight : 0.0;
    float wanted = clamp(log2(0.18) - measured, options.low, options.high);
    float now = asfloat(counts[kBins]), held = asfloat(counts[kBins + 1]), waited = asfloat(counts[kBins + 2]);
    if (options.seconds < 0.0) {
        now = held = wanted;
        waited = 0.0;
    } else {
        // A flash is over before the eye has followed it. So a sudden change must last before it counts.
        waited = abs(wanted - held) > 0.75 ? waited + options.seconds : 0.0;
        if (waited == 0.0 || waited > 0.4) held = lerp(held, wanted, waited > 0.4 ? 1.0 : saturate(options.seconds * 4.0));
        now = lerp(now, held, 1.0 - exp(-options.seconds * options.speed));
    }
    counts[kBins] = asuint(clamp(now, options.low, options.high));
    counts[kBins + 1] = asuint(held);
    counts[kBins + 2] = asuint(waited);
    counts[kBins + 3] = asuint(exp2(clamp(now, options.low, options.high)));  // what the picture is multiplied with
}

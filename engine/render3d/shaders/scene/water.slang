// Water: one pipeline for all of it, drawn after the solid picture and before what is transparent. It sees a copy of the
// solid picture and its depth: the ground through the water, bent by the waves, and the shore. The C++ side is
// scene_water.cpp; the shape of the waves is also in src/water.cpp, and both must agree.
#include "common.slang"
#include "brdf.slang"
#include "sky.slang"
#include "weather.slang"

static const uint kWaves = 6;

struct Water {
    float4 place;          // center; w: turn, 1 if the shadows of the sun fall on it
    float4 axis;           // x, z: along the width; z, w: half size
    float4 color;          // of deep water, linear; w: 1 / clearness
    float4 waves[kWaves];  // x, z: direction * 2 pi / length, phase, height
    float4 waves_before[kWaves];
    float4 drift[2];       // of the ripples: two layers, metres
    float4 grid;           // cells along both sides, place of the camera on them
    float ripples;
    float foam;
    float shore;           // metres
    float refraction;
    float roughness;
    float wave_height;
    float longest;         // wave, metres
    uint ring_count;
    uint trace_steps;      // 0: no rays through the picture
    float3 unused;
    float4 rings[24];      // x, z, age, strength: ripples around things that move in it
};

ConstantBuffer<Frame> frame : register(b0, space1);
ConstantBuffer<WeatherFrame> weather : register(b1, space1);
ConstantBuffer<Water> water : register(b2, space1);
Texture2D<float4> solid_color : register(t0, space2);
Texture2D<float> solid_depth : register(t1, space2);
Texture2D<float4> ripple_map : register(t2, space2);  // x, y: slope, z: height, w: foam
SamplerState ripple_sampler : register(s0, space2);

#include "light.slang"  // space3
#include "trace.slang"

struct Shape {
    float height;
    float2 slope;
};
// The sum of some waves whose crests are sharper than their hollows. `finest`: shorter ones than this are left out.
Shape waves_at(float4 waves[kWaves], float2 place, float finest) {
    Shape s;
    s.height = 0.0;
    s.slope = 0.0;
    for (uint i = 0; i < kWaves; ++i) {
        float4 w = waves[i];
        float number = length(w.xy);
        float there = saturate(2.0 * PI / max(number, 1e-4) / max(finest, 1e-4) - 1.0);
        float angle = dot(w.xy, place) + w.z;
        float c = cos(angle), sine = sin(angle);
        s.height += w.w * there * (c + 0.3 * (2.0 * c * c - 1.0));
        s.slope -= w.xy * (w.w * there * (sine + 1.2 * sine * c));
    }
    return s;
}

struct Varying {
    float4 position : SV_Position;
    float3 world : TEXCOORD0;
    float2 flat_place : TEXCOORD1;  // x, z without the waves: the same here, as they only go up and down
    float3 now : TEXCOORD2;
    float3 before : TEXCOORD3;
};

// Lines of the grid lie close together near the camera.
float grid_line(float part, float camera, float half_size) {
    static const float kPower = 2.4;
    float low = pow((camera + half_size) / half_size, 1.0 / kPower), high = pow((half_size - camera) / half_size, 1.0 / kPower);
    float s = lerp(-low, high, part);
    return camera + sign(s) * pow(abs(s), kPower) * half_size;
}

[shader("vertex")]
Varying waterVertex(uint vertex : SV_VertexID) {
    static const uint2 kCorners[6] = { uint2(0, 0), uint2(0, 1), uint2(1, 1), uint2(0, 0), uint2(1, 1), uint2(1, 0) };
    uint across = uint(water.grid.x);
    uint cell = vertex / 6;
    float2 part = float2(uint2(cell % across, cell / across) + kCorners[vertex % 6]) / water.grid.xy;
    float2 local = float2(grid_line(part.x, water.grid.z, water.axis.z), grid_line(part.y, water.grid.w, water.axis.w));
    float2 place = water.place.xz + water.axis.xy * local.x + float2(-water.axis.y, water.axis.x) * local.y;
    float away = distance(float3(place.x, water.place.y, place.y), frame.camera.xyz);
    float finest = away * 0.09;  // what the grid cannot show there

    Varying output;
    output.flat_place = place;
    output.world = float3(place.x, water.place.y + waves_at(water.waves, place, finest).height, place.y);
    float3 old = float3(place.x, water.place.y + waves_at(water.waves_before, place, finest).height, place.y);
    output.position = mul(frame.view_projection, float4(output.world, 1.0));
    output.now = mul(frame.steady_view_projection, float4(output.world, 1.0)).xyw;
    output.before = mul(frame.previous_steady_view_projection, float4(old, 1.0)).xyw;
    return output;
}

// Rings that run away from things which move in the water.
float2 ring_slope(float2 place) {
    float2 slope = 0.0;
    for (uint i = 0; i < water.ring_count; ++i) {
        float4 r = water.rings[i];
        float2 away = place - r.xy;
        float distance = length(away);
        float front = r.z * 0.9 + 0.1;              // metres that it has run
        float x = (distance - front) * 9.0;
        if (abs(x) > 5.0) continue;
        slope += away / max(distance, 0.05) * (sin(x) * exp(-x * x * 0.22) * r.w / (1.0 + front));
    }
    return slope;
}

struct Output {
    float4 color : SV_Target0;
    float2 motion : SV_Target1;
};

Output shade(Varying v) {
    Output output;
    output.motion = 0.0;
    if (v.before.z > 1e-5) output.motion = (v.now.xy / v.now.z - v.before.xy / v.before.z) * float2(0.5, -0.5);

    float3 to_camera = frame.camera.w > 0.0 ? -frame.forward.xyz : normalize(frame.camera.xyz - v.world);
    float away = distance(v.world, frame.camera.xyz);
    float depth = dot(v.world - frame.camera.xyz, frame.forward.xyz);
    float2 place = v.flat_place;

    // --- the surface ---
    float pixel = max(length(ddx(place)), length(ddy(place)));  // metres
    Shape shape = waves_at(water.waves, place, pixel * 3.0);
    // Two pictures of ripples that slide over each other, and a large one that makes calm and rough places.
    float4 a = ripple_map.Sample(ripple_sampler, (place + water.drift[0].xy) * 0.37);
    float4 b = ripple_map.Sample(ripple_sampler, float2(place.y + water.drift[0].w, -place.x + water.drift[0].z) * 0.83);
    float4 c = ripple_map.Sample(ripple_sampler, (place + water.drift[1].xy) * 0.061);
    float calm = 0.45 + 0.75 * c.z;
    float2 fine = (a.xy * 2.0 - 1.0) * 0.55 + float2(-(b.y * 2.0 - 1.0), b.x * 2.0 - 1.0) * 0.45 + (c.xy * 2.0 - 1.0) * 0.35;
    float2 slope = shape.slope + fine * (water.ripples * calm * 0.42) + ring_slope(place);
    slope += rain_rings(place, weather.wind.time, weather.rain) * saturate(1.5 - pixel * 30.0) * 0.8;
    // What is too fine for a pixel makes the mirror dull instead.
    float lost = saturate(pixel * 1.6) * water.ripples * 0.10 + weather.rain * saturate(pixel * 20.0) * 0.05;
    float3 normal = normalize(float3(-slope.x, 1.0, -slope.y));
    bool below = dot(to_camera, float3(0, 1, 0)) < 0.0 && frame.camera.y < v.world.y;
    if (below) normal = -normal;
    // A wave that turns away from the camera is hidden behind another one.
    float facing = dot(normal, to_camera);
    if (facing < 0.03) normal = normalize(normal + to_camera * (0.03 - facing));

    // --- the ground through it ---
    float2 uv = v.position.xy * frame.size.zw;
    float ground = linear_depth(solid_depth.Load(int3(int2(v.position.xy), 0)), frame.projection);
    float per_depth = away / max(depth, 1e-3);              // metres along the view for each metre of depth
    float through = max(ground - depth, 0.0) * per_depth;   // metres of water that one looks through
    float2 bent = mul(frame.view, float4(normal.x, 0.0, normal.z, 0.0)).xy * float2(1, -1);
    float2 shift = bent * (water.refraction * 0.55 * min(through, 3.0) / max(depth, 0.5)) * abs(frame.projection[1][1]);
    shift.x *= frame.size.y * frame.size.z;
    float2 seen = clamp(uv + shift, frame.size.zw, 1.0 - frame.size.zw);
    float bent_ground = linear_depth(solid_depth.Load(int3(int2(seen * frame.size.xy), 0)), frame.projection);
    if (bent_ground < depth) seen = uv;                     // something stands in front of the water there
    else through = lerp(through, max(bent_ground - depth, 0.0) * per_depth, 0.8);
    float3 bottom = solid_color.SampleLevel(smooth_sampler, seen, 0).rgb;
    float deep = max(through * max(abs(to_camera.y), 0.06), 0.0);  // straight down, about

    // --- light ---
    float sunlit = 1.0;
    float3 to_sun = float3(0, 1, 0), sun = 0.0;
    if (frame.directional_count > 0) {
        to_sun = frame.directional[0].direction.xyz;
        sun = frame.directional[0].color.rgb;
        if (frame.directional[0].direction.w > 0.0) sunlit = sun_shadow(v.world, float3(0, 1, 0), to_sun);
    }
    float3 sky_light = diffuse_cube.SampleLevel(smooth_sampler, float3(0, 1, 0), 0).rgb * frame.ambient.rgb;
    float3 daylight = sky_light + sun * (sunlit * saturate(to_sun.y) / PI);
    // Red is lost first, then the colour that the water does not have.
    float3 lose = water.color.w * (1.35 - water.color.rgb / max(max(water.color.r, water.color.g), max(water.color.b, 1e-3)) * 0.75);
    float3 left = exp(-lose * through);
    float3 body = water.color.rgb * daylight;
    // Waves that stand before the sun shine from inside.
    body += water.color.rgb * sun * (sunlit * 0.35 * saturate(shape.height / max(water.wave_height, 0.02) + 0.2) *
                                     pow(saturate(dot(-to_sun, to_camera) * 0.5 + 0.5), 4.0));

    float roughness = clamp(water.roughness + lost, 0.02, 1.0);
    float alpha = max(square(roughness), 0.0006);
    float normal_view = max(dot(normal, to_camera), 1e-3);
    float2 table = brdf_table.SampleLevel(smooth_sampler, float2(normal_view, roughness), 0);
    float mirror = 0.02 * table.x + table.y;

    float3 direction = reflect(-to_camera, normal);
    direction.y = max(direction.y, 0.02);
    direction = normalize(direction);
    float3 reflected = specular_cube.SampleLevel(smooth_sampler, direction, roughness * frame.ambient.w).rgb * frame.ambient.rgb;
    if (roughness < 0.3) {
        // The cube is coarse, and has no form of the clouds. Smooth water shows the sky itself.
        float radians = max(alpha * 3.0, 2.0 * frame.size.w / max(abs(frame.projection[1][1]), 1e-3)) + lost;
        float3 sharp = clouds_before(sky_radiance(sky, sky_picture, sky_sampler, direction, radians) * frame.forward.w, direction, radians);
        reflected = lerp(sharp * (frame.ambient.rgb / frame.forward.w), reflected, saturate(roughness * 8.0 - 1.4));
    }
    float shift_noise = weather.noise_shift >= 0.0 ? gradient_noise(v.position.xy + weather.noise_shift) : 0.5;
    if (water.trace_steps > 0) {
        ScreenHit hit = trace_screen(solid_depth, v.world, direction, 60.0, water.trace_steps, 0.35, shift_noise);
        if (hit.confidence > 0.0)
            reflected = lerp(reflected, solid_color.SampleLevel(smooth_sampler, hit.uv, 0).rgb, hit.confidence);
    }

    // The sun and lamps on it.
    Surface surface;
    surface.normal = normal;
    surface.to_camera = to_camera;
    surface.diffuse = surface.multiple = 0.0;
    surface.specular = surface.single = 0.02;
    surface.boost = 1.0;
    surface.alpha = max(alpha, 0.0025);
    surface.normal_view = normal_view;
    float3 glints = 0.0;
    for (uint i = 0; i < frame.directional_count; ++i) {
        float3 to_light = frame.directional[i].direction.xyz;
        float cosine = dot(normal, to_light);
        if (cosine > 0.0) glints += frame.directional[i].color.rgb * (cosine * (i == 0 ? sunlit : 1.0)) * reflect_light(surface, to_light, cosine);
    }
    float3 lamps = 0.0;  // light that falls on foam and mud
    if (frame.light_count > 0) {
        uint cluster = cluster_of(v.position.xy, depth);
        if (cluster != ~0u) {
            uint first = cluster * (frame.cluster_count.w + 1);
            uint count = clusters[first];
            for (uint n = 0; n < count; ++n) {
                Light light = lights[clusters[first + 1 + n]];
                float3 to_light = light.position - v.world;
                float distance2 = dot(to_light, to_light);
                if (distance2 >= light.range * light.range) continue;
                to_light /= max(sqrt(distance2), 1e-4);
                float cosine = dot(normal, to_light);
                if (cosine <= 0.0) continue;
                float strength = saturate(1.0 - square(distance2 / square(light.range))) / max(distance2, 1e-4);
                if (light.spot_scale > 0.0) strength *= square(saturate(-dot(light.direction, to_light) * light.spot_scale + light.spot_offset));
                glints += light.color * (strength * cosine) * reflect_light(surface, to_light, cosine);
                lamps += light.color * (strength * cosine / PI);
            }
        }
    }
    body += water.color.rgb * lamps;

    // --- foam ---
    float foam = 0.0;
    if (water.foam > 0.0) {
        float pattern = saturate(a.w * 0.6 + b.w * 0.6 - 0.1);
        // Lines that run towards the shore, and a border right at it.
        float reach = 0.10 + 0.55 * water.foam;             // metres of depth
        float near_shore = saturate(1.0 - deep / reach);
        float line_ = saturate(sin(deep * 34.0 + weather.wind.time * 1.3 + c.z * 9.0) * 1.4 - 0.5) * near_shore;
        foam = saturate(near_shore * near_shore * 0.7 + line_ * 0.45) * smoothstep(0.62 - 0.5 * near_shore, 0.95, pattern + near_shore * 0.25);
        float crest = saturate(shape.height / max(water.wave_height, 1e-3) * 2.2 - 0.62) * saturate(water.wave_height * 3.0);
        foam = saturate(foam + crest * smoothstep(0.5, 0.9, pattern) * 0.8) * water.foam;
    }
    float3 white = 0.62 * (daylight + lamps);

    // --- all of it ---
    float4 fog = fog_between(v.world, v.position.xy);
    float3 clear = left * (1.0 - mirror) * (1.0 - foam);
    float3 own = (body * (1.0 - left) * (1.0 - mirror)) * (1.0 - foam) + white * foam + (reflected * mirror + glints) * (1.0 - foam * 0.8);
    float3 color = bottom * clear + own * fog.a + fog.rgb * (1.0 - clear);
    // The edge of the water is a film that fades out.
    float edge = saturate(max(ground - depth, 0.0) * per_depth * max(abs(to_camera.y), 0.12) / max(water.shore, 1e-3));
    float3 behind = solid_color.Load(int3(int2(v.position.xy), 0)).rgb;
    output.color = float4(min(lerp(behind, color, edge), 60000.0), 1.0);
    return output;
}

[shader("fragment")]
float4 waterFragment(Varying v) : SV_Target0 { return shade(v).color; }
[shader("fragment")]
Output waterMotionFragment(Varying v) { return shade(v); }

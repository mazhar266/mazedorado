// Wind, wetness, and the noise that makes holes and hair soft. The C++ side is WeatherConstants in
// src/scene_shared.hpp. Include it after common.slang and declare
//   ConstantBuffer<WeatherFrame> weather;

static const uint kMaxBenders = 16;

struct Wind {             // as in src/wind.cpp
    float3 direction;
    float speed;          // metres per second
    float3 travelled;     // by the gusts
    float gusts;
    float turn;           // 2 pi / size of a gust
    float time;
    float2 unused;
};

struct WeatherFrame {
    Wind wind;
    Wind wind_before;                    // at the time of the last picture
    float4 benders[kMaxBenders];         // position, radius
    float4 benders_before[kMaxBenders];
    float4 bender_strength[kMaxBenders / 4];
    float4x4 cover;                      // world to texture (x, y) and depth of the map from above
    float4 cover_shape;                  // x: 1 if there is one, y: metres per pixel, z: metres of depth, w: its pixels
    uint bender_count;
    float wetness;
    float puddles;
    float rain;
    float noise_shift;                   // of the noise, another one in each picture; negative: no temporal
                                         // anti-aliasing, or its first picture
    uint detail;                         // the setting material_detail
    float2 unused;
};

// --- noise ---

// A number from 0 to 1 that decides whether a pixel stays, for things that are partly there. `moving`: another pattern in
// each picture, which temporal anti-aliasing turns into something half transparent.
float dither(float2 pixel, bool moving, float shift) {
    return gradient_noise(moving && shift >= 0.0 ? pixel + shift : pixel);
}

// 0 to 1 for a cell. Only whole numbers: the sine of a large number is another one on every graphics card, and then
// puddles lie somewhere else.
float hash_of(int2 cell, uint salt) {
    uint h = uint(cell.x) * 374761393u + uint(cell.y) * 668265263u + salt * 2654435761u;
    h = (h ^ (h >> 15)) * 2246822519u;
    h = (h ^ (h >> 13)) * 3266489917u;
    return float((h ^ (h >> 16)) & 0xFFFF) / 65535.0;
}
float value_noise(float2 p) {
    int2 cell = int2(floor(p));
    float2 f = p - floor(p);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(hash_of(cell, 0), hash_of(cell + int2(1, 0), 0), f.x),
                lerp(hash_of(cell + int2(0, 1), 0), hash_of(cell + int2(1, 1), 0), f.x), f.y);
}

// --- rain ---

// Slope of the rings that drops make on standing water, x and z. `amount`: 0 to 1.
float2 rain_rings(float2 place, float time, float amount) {
    float2 slope = 0.0;
    if (amount <= 0.0) return slope;
    for (uint layer = 0; layer < 3; ++layer) {
        // In each cell one drop after the other falls, always at another place.
        float size = 0.55 - 0.12 * float(layer);
        float2 p = place / size + float2(17.3, 41.7) * float(layer);
        float2 cell = floor(p);
        float start = hash_of(int2(cell), layer);
        float beat = time * 1.15 + start;
        float number = floor(beat), age = beat - number;
        uint drop = 3 + 9 * uint(number) + 3 * layer;
        float2 chance = float2(hash_of(int2(cell), drop), hash_of(int2(cell), drop + 1));
        if (hash_of(int2(cell), drop + 2) > amount) continue;
        float2 away = (p - cell - lerp(0.3, 0.7, chance)) * size;
        float distance = length(away), radius = age * 0.17;
        float inside = (distance - radius) * 110.0;
        float ring = cos(inside) * exp(-inside * inside * 0.12) * square(1.0 - age);
        slope += away / max(distance, 1e-3) * ring;
    }
    return slope * 0.42;
}

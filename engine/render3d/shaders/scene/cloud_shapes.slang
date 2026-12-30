// The picture that clouds.slang makes its clouds of, calculated once. It can be repeated without a seam. Red: heaps of
// heaps, green: finer ones.
RWTexture2D<float4> output : register(u0, space1);

float hash(int2 p, uint salt) {
    uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFF) / 65535.0;
}
int2 wrapped(int2 p, int period) { return ((p % period) + period) % period; }
float smooth_noise(float2 p, int period, uint salt) {
    int2 cell = int2(floor(p));
    float2 f = p - floor(p);
    f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float a = hash(wrapped(cell, period), salt), b = hash(wrapped(cell + int2(1, 0), period), salt);
    float c = hash(wrapped(cell + int2(0, 1), period), salt), d = hash(wrapped(cell + int2(1, 1), period), salt);
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}
// 1 at points that lie at random, 0 far from all of them.
float heaps(float2 p, int period, uint salt) {
    int2 cell = int2(floor(p));
    float nearest = 1.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            int2 at = cell + int2(x, y), known = wrapped(at, period);
            float2 point = float2(at) + float2(hash(known, salt), hash(known, salt + 1));
            nearest = min(nearest, distance(p, point));
        }
    }
    return 1.0 - nearest;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void shapesMain(uint3 id : SV_DispatchThreadID) {
    uint2 size;
    output.GetDimensions(size.x, size.y);
    if (any(id.xy >= size)) return;
    float2 p = (float2(id.xy) + 0.5) / float2(size);
    float wide = 0.0, strength = 0.5, whole = 0.0;
    int period = 4;
    for (uint i = 0; i < 6; ++i) {
        wide += smooth_noise(p * float(period), period, 10 + i) * strength;
        whole += strength;
        strength *= 0.5;
        period *= 2;
    }
    wide /= whole;
    float round = heaps(p * 6.0, 6, 31) * 0.6 + heaps(p * 13.0, 13, 41) * 0.28 + heaps(p * 27.0, 27, 51) * 0.12;
    float fine = heaps(p * 8.0, 8, 61) * 0.5 + heaps(p * 17.0, 17, 71) * 0.3 + heaps(p * 35.0, 35, 81) * 0.2;
    float red = saturate((wide * 0.62 + round * 0.38 - 0.25) / 0.5);
    output[id.xy] = float4(red, saturate((fine - 0.2) / 0.65), wide, 1.0);
}

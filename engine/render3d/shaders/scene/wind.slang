// How plants and cloth move. All of it is a formula of the place and the time, so the last picture can be asked as well,
// and thousands of plants need nothing on the processor. Include it after weather.slang and `weather`.

// 0 to 1, 0.5 on average. The same as wind_gust in src/wind.cpp.
float wind_gust(Wind wind, float3 position) {
    float3 p = position - wind.travelled;
    float along = dot(p, wind.direction) * wind.turn;
    float across = (p.x * wind.direction.z - p.z * wind.direction.x) * wind.turn;
    float large = sin(along + 1.3 * sin(across * 0.43 + 0.7) + 0.8 * sin(along * 0.31));
    float small = sin(along * 2.3 + across * 0.9 + 1.9 * sin(across * 0.61));
    return 0.5 + 0.35 * large + 0.15 * small;
}

static const uint kWindGrass = 1;
static const uint kWindTree = 2;
static const uint kWindCloth = 3;

struct Swaying {         // of one vertex
    uint kind;
    float strength;      // of the material
    float height;        // metres from the fixed end to the free end, in the world; negative: it hangs
    float sway;          // 0: fixed, 1: free
    float flutter;       // the same for small quick movements, as at the edge of leaves
    float up;            // 0 at the fixed end, 1 at `height`
    float phase;
    float3 root;         // of the object, in the world
};

struct Bend {
    float3 shift;        // metres
    float3 axis;         // the way it leans, level; times the angle in radians at this vertex
};

// Turns a stalk of length `reach` around its root: the tip goes to the side and down.
Bend lean(float3 way, float free, float reach) {
    Bend bend;
    float angle = length(way);
    if (angle < 1e-5) {
        bend.shift = 0.0;
        bend.axis = 0.0;
        return bend;
    }
    float3 to_side = way / angle;
    angle = min(angle, 1.45) * free;
    bend.shift = to_side * (sin(angle) * abs(reach)) - float3(0, (1.0 - cos(angle)) * reach, 0);
    bend.axis = to_side * angle;
    return bend;
}

Bend sway(Swaying s, float3 world, Wind wind, float4 benders[kMaxBenders]) {
    float gust = wind.speed * (1.0 + wind.gusts * (2.0 * wind_gust(wind, world) - 1.0));
    float force = gust * s.strength * 0.1;       // 1: a strong wind of 10 metres per second
    float pressed = 1.0 - exp(-force);           // nothing bends further than flat
    float time = wind.time;
    float place = dot(world, float3(1.7, 0.6, 2.3)) + s.phase;
    float3 side = float3(-wind.direction.z, 0, wind.direction.x);
    float reach = s.height * s.up;

    if (s.kind == kWindTree) {
        float body = dot(s.root, float3(0.37, 0, 0.53)) + s.phase;
        float whole = pressed * (0.05 + 0.025 * sin(time * 1.1 + body)) ;
        Bend bend = lean(wind.direction * whole + side * (pressed * 0.012 * sin(time * 0.83 + body * 1.7)), s.up, reach);
        // Branches: slower and wider, each with its own beat. Leaves: quick and small.
        float swing = time * 2.1 + place * 0.45;
        bend.shift += (wind.direction * (0.10 + 0.07 * sin(swing)) + side * (0.05 * sin(swing * 1.31 + 1.0)) +
                       float3(0, 0.06 * sin(swing * 0.87 + 2.0), 0)) * (pressed * s.sway);
        float quick = time * (6.0 + 3.0 * pressed) + place * 5.0;
        float3 shake = float3(sin(quick), sin(quick * 1.17 + 1.3), sin(quick * 0.93 + 2.1));
        bend.shift += shake * (0.022 * min(force * 1.6, 1.0) * s.flutter);
        return bend;
    }
    if (s.kind == kWindCloth) {
        // It hangs into the wind and waves run down through it.
        float wave = time * 3.6 - s.up * 4.0 + dot(world, side) * 2.4 + s.phase;
        float out_ = pressed * (0.55 + 0.22 * sin(wave) + 0.10 * sin(wave * 1.9 + dot(world, side) * 3.1 + 0.8));
        float across = pressed * 0.10 * sin(time * 2.3 + s.up * 3.0 + s.phase);
        Bend bend = lean(wind.direction * out_ + side * across, s.sway, reach);
        // Folds from top to bottom that wander sideways, deeper where it hangs free. Some are there without any wind.
        float place_ = dot(world, side) * 9.0 + s.phase + 1.4 * sin(time * 0.9 + s.up * 1.7);
        float folds = sin(place_ - time * 1.6 * pressed) * 0.6 + sin(place_ * 1.83 + 1.1 + time * 1.1 * pressed) * 0.4;
        bend.shift += wind.direction * (folds * s.sway * abs(s.height) * (0.02 + 0.055 * pressed));
        return bend;
    }
    // Grass and other plants without a stem of wood.
    float beat = time * 2.4 + place * 1.3;
    float3 way = wind.direction * (pressed * (0.62 + 0.20 * sin(beat) + 0.08 * sin(beat * 2.7 + 1.1))) +
                 side * (pressed * 0.16 * sin(beat * 1.27 + 0.6));
    // People who walk through it.
    for (uint i = 0; i < weather.bender_count; ++i) {
        float3 away = world - benders[i].xyz;
        float radius = benders[i].w;
        if (abs(away.y) > radius + 1.5) continue;
        away.y = 0.0;
        float distance2 = dot(away, away);
        if (distance2 >= radius * radius) continue;
        float distance = sqrt(distance2);
        float push = 1.0 - distance / radius;
        float strength = weather.bender_strength[i / 4][i % 4];
        way += (distance > 1e-3 ? away / distance : wind.direction) * (push * (2.0 - push) * 1.35 * strength);
    }
    Bend bend = lean(way, s.sway, reach);
    float quick = time * 7.5 + place * 6.0;
    bend.shift += side * (0.012 * min(force * 1.5, 1.0) * s.flutter * sin(quick));
    return bend;
}

#pragma once
// 2D transform: x' = a*x + c*y + tx, y' = b*x + d*y + ty.
#include <cmath>

#include "maze/core/math.hpp"

namespace maze {

// Exact for multiples of 90 degrees, so that turned sprites and tiles keep straight edges.
struct SinCos {
    float s = 0.0f;
    float c = 1.0f;
};
inline SinCos sin_cos(float degrees) {
    const float r = std::remainder(degrees, 360.0f);
    if (r == 0.0f) return {0.0f, 1.0f};
    if (r == 90.0f) return {1.0f, 0.0f};
    if (r == -90.0f) return {-1.0f, 0.0f};
    if (r == 180.0f || r == -180.0f) return {0.0f, -1.0f};
    return {std::sin(to_radians(r)), std::cos(to_radians(r))};
}
inline Vec2 turn(Vec2 v, SinCos r) { return {v.x * r.c - v.y * r.s, v.x * r.s + v.y * r.c}; }

struct Affine {
    float a = 1.0f, b = 0.0f, c = 0.0f, d = 1.0f, tx = 0.0f, ty = 0.0f;

    Vec2 apply(Vec2 p) const { return {a * p.x + c * p.y + tx, b * p.x + d * p.y + ty}; }
    Vec2 apply_vector(Vec2 v) const { return {a * v.x + c * v.y, b * v.x + d * v.y}; }

    // First `inner`, then `outer`.
    static Affine combine(const Affine& outer, const Affine& inner) {
        const Vec2 x = outer.apply_vector({inner.a, inner.b});
        const Vec2 y = outer.apply_vector({inner.c, inner.d});
        const Vec2 t = outer.apply({inner.tx, inner.ty});
        return {x.x, x.y, y.x, y.y, t.x, t.y};
    }
    static Affine make(Vec2 position, float rotation, Vec2 scale) {
        const SinCos r = sin_cos(rotation);
        return {r.c * scale.x, r.s * scale.x, -r.s * scale.y, r.c * scale.y, position.x, position.y};
    }
};

inline Rect bounds_of(const Vec2* points, int count) {
    Vec2 low = points[0], high = points[0];
    for (int i = 1; i < count; ++i) {
        low = {std::min(low.x, points[i].x), std::min(low.y, points[i].y)};
        high = {std::max(high.x, points[i].x), std::max(high.y, points[i].y)};
    }
    return {low.x, low.y, high.x - low.x, high.y - low.y};
}

// Upright bounds of a rectangle whose pivot is at `position`.
inline Rect turned_bounds(Vec2 position, Vec2 size, Vec2 pivot, float rotation) {
    const SinCos r = sin_cos(rotation);
    Vec2 p[4];
    for (int i = 0; i < 4; ++i) {
        const Vec2 corner{i == 1 || i == 2 ? 1.0f : 0.0f, i >= 2 ? 1.0f : 0.0f};
        p[i] = position + turn((corner - pivot) * size, r);
    }
    return bounds_of(p, 4);
}

}  // namespace maze

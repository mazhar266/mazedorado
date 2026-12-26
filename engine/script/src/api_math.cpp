// maze.math. Everything is passed and returned as plain numbers, so nothing here makes work for the garbage collector.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "host.hpp"
#include "maze/core/math3d.hpp"

namespace maze::script {
namespace {

int push3(const Args& a, double x, double y, double z) {
    a.push(x);
    a.push(y);
    a.push(z);
    return 3;
}

int clamp(Args& a) {
    const double v = a.real(1, "v");
    const double low = a.real(2, "min");
    const double high = a.real(3, "max");
    if (low > high) a.fail("min must not be more than max");
    lua_pushvalue(a.L, v < low ? 2 : v > high ? 3 : 1);   // integers stay integers
    return 1;
}

int lerp_(Args& a) {
    const double from = a.real(1, "a");
    const double to = a.real(2, "b");
    return a.push(from + (to - from) * a.real(3, "t"));
}

// In 3D projects the functions for vectors take two or three numbers per vector. In 2D projects a further number is
// ignored, as it always was.
bool has_z(const Args& a, int i) { return a.host.project_3d() && !a.absent(i); }

int length_(Args& a) {
    const double x = a.real(1, "x");
    const double y = a.real(2, "y");
    return a.push(has_z(a, 3) ? std::hypot(x, y, a.real(3, "z")) : std::hypot(x, y));
}

int distance(Args& a) {
    if (has_z(a, 5)) {
        const double x = a.real(1, "x1") - a.real(4, "x2");
        const double y = a.real(2, "y1") - a.real(5, "y2");
        return a.push(std::hypot(x, y, a.real(3, "z1") - a.real(6, "z2")));
    }
    const double x1 = a.real(1, "x1");
    const double y1 = a.real(2, "y1");
    return a.push(std::hypot(a.real(3, "x2") - x1, a.real(4, "y2") - y1));
}

int normalize(Args& a) {
    const double x = a.real(1, "x");
    const double y = a.real(2, "y");
    if (has_z(a, 3)) {
        const double z = a.real(3, "z");
        const double l = std::hypot(x, y, z);
        return l > 0.0 ? push3(a, x / l, y / l, z / l) : push3(a, 0.0, 0.0, 0.0);
    }
    const double l = std::hypot(x, y);
    return l > 0.0 ? a.push2(x / l, y / l) : a.push2(0.0, 0.0);
}

constexpr double kDegrees = 180.0 / std::numbers::pi;

int angle(Args& a) {
    const double x = a.real(1, "x");
    return a.push(std::atan2(a.real(2, "y"), x) * kDegrees);
}

int direction(Args& a) {
    const double degrees = std::fmod(a.finite(1, "degrees"), 360.0);
    // Exact for the four main directions, where cos and sin give values such as 6e-17.
    if (std::fmod(degrees, 90.0) == 0.0) {
        constexpr double kX[] = {1.0, 0.0, -1.0, 0.0};
        constexpr double kY[] = {0.0, 1.0, 0.0, -1.0};
        const int quarter = (static_cast<int>(degrees / 90.0) + 4) % 4;
        return a.push2(kX[quarter], kY[quarter]);
    }
    return a.push2(std::cos(degrees / kDegrees), std::sin(degrees / kDegrees));
}

// --- Changing values step by step ---

// The way from one angle to another by the shorter side, -180 to 180.
double shortest(double from, double to) { return std::remainder(to - from, 360.0); }

double positive(const Args& a, int i, const char* argument) {
    const double v = a.finite(i, argument);
    if (v < 0.0) a.fail(std::string(argument) + " must not be negative");
    return v;
}

int approach(Args& a) {
    const double value = a.real(1, "value");
    const double target = a.real(2, "target");
    const double step = positive(a, 3, "step");
    return a.push(value < target ? std::min(value + step, target) : std::max(value - step, target));
}

int approach_angle(Args& a) {
    const double value = a.finite(1, "value");
    const double target = a.finite(2, "target");
    const double step = positive(a, 3, "step");
    const double way = shortest(value, target);
    return a.push(std::abs(way) <= step ? target : value + std::copysign(step, way));
}

int lerp_angle(Args& a) {
    const double from = a.finite(1, "a");
    const double way = shortest(from, a.finite(2, "b"));
    return a.push(from + way * a.real(3, "t"));
}

int damp(Args& a) {
    const double from = a.real(1, "a");
    const double to = a.real(2, "b");
    const double rate = positive(a, 3, "rate");
    return a.push(to + (from - to) * std::exp(-rate * positive(a, 4, "dt")));
}

// --- Vectors and rotations in 3D ---

int dot_(Args& a) {
    const Vec3 v = a.vec3(1, "x1", "y1", "z1");
    return a.push(dot(v, a.vec3(4, "x2", "y2", "z2")));
}

int cross_(Args& a) {
    const Vec3 v = a.vec3(1, "x1", "y1", "z1");
    return a.push(cross(v, a.vec3(4, "x2", "y2", "z2")));
}

Quat rotation(const Args& a, int i) { return Quat::from_euler(a.vec3(i, "rx", "ry", "rz")); }

int rotate_(Args& a) {
    const Vec3 v = a.vec3(1, "x", "y", "z");
    return a.push(rotate(rotation(a, 4), v));
}

int combine_(Args& a) {
    const Quat first = Quat::from_euler(a.vec3(1, "ax", "ay", "az"));
    return a.push(normalize(first * Quat::from_euler(a.vec3(4, "bx", "by", "bz"))).to_euler());
}

int slerp_(Args& a) {
    const Quat from = Quat::from_euler(a.vec3(1, "ax", "ay", "az"));
    const Quat to = Quat::from_euler(a.vec3(4, "bx", "by", "bz"));
    return a.push(slerp(from, to, a.number(7, "t")).to_euler());
}

int look_rotation(Args& a) {
    const Vec3 forward = normalize(a.vec3(1, "x", "y", "z"));
    return a.push(forward == Vec3{} ? Vec3{} : Quat::look_rotation(forward).to_euler());
}

int axis_rotation(Args& a) {
    const Vec3 axis = normalize(a.vec3(1, "x", "y", "z"));
    if (axis == Vec3{}) a.fail("the axis x, y, z must not be 0, 0, 0");
    return a.push(Quat::from_axis_angle(axis, a.number(4, "degrees")).to_euler());
}

// --- Cameras ---

Vec3 forward_of(const Args& a, int yaw, int pitch) {
    const float y = a.number(yaw, "yaw");
    return rotate(Quat::from_euler({a.number(pitch, "pitch"), y, 0.0f}), {0.0f, 0.0f, -1.0f});
}

int yaw_pitch(Args& a) {
    const double x = a.finite(1, "x");
    const double y = a.finite(2, "y");
    const double z = a.finite(3, "z");
    const double flat = std::hypot(x, z);
    // 0.0 - x and not -x, because of -0.
    return a.push2(flat > 0.0 ? std::atan2(0.0 - x, 0.0 - z) * kDegrees : 0.0,
                   flat > 0.0 || y != 0.0 ? std::atan2(y, flat) * kDegrees : 0.0);
}

int forward(Args& a) { return a.push(forward_of(a, 1, 2)); }

int orbit(Args& a) {
    const Vec3 center = a.vec3(1, "x", "y", "z");
    const Vec3 way = forward_of(a, 4, 5);
    return a.push(center - way * a.number(6, "distance"));
}

int ground_move(Args& a) {
    double right = a.finite(1, "right");
    double ahead = a.finite(2, "forward");
    const double yaw = a.finite(3, "yaw") / kDegrees;
    const double length = std::max(std::hypot(right, ahead), 1.0);   // not faster on the diagonal
    right /= length;
    ahead /= length;
    const double c = std::cos(yaw);
    const double s = std::sin(yaw);
    return a.push2(right * c - ahead * s, -right * s - ahead * c);
}

constexpr Binding kMath[] = {
    {"maze.math.clamp", clamp},
    {"maze.math.lerp", lerp_},
    {"maze.math.length", length_},
    {"maze.math.distance", distance},
    {"maze.math.normalize", normalize},
    {"maze.math.angle", angle},
    {"maze.math.direction", direction},
    {"maze.math.approach", approach},
    {"maze.math.approach_angle", approach_angle},
    {"maze.math.lerp_angle", lerp_angle},
    {"maze.math.damp", damp},
    {"maze.math.dot", dot_},
    {"maze.math.cross", cross_},
    {"maze.math.rotate", rotate_},
    {"maze.math.combine_rotations", combine_},
    {"maze.math.slerp", slerp_},
    {"maze.math.look_rotation", look_rotation},
    {"maze.math.axis_rotation", axis_rotation},
    {"maze.math.yaw_pitch", yaw_pitch},
    {"maze.math.forward", forward},
    {"maze.math.orbit", orbit},
    {"maze.math.ground_move", ground_move},
};

}  // namespace

void add_math_api(sol::table& maze) {
    sol::table table = maze.create_named("math");
    add_bindings(table, kMath);
}

}  // namespace maze::script

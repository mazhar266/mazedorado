#pragma once
// Rotations, matrices and simple shapes for 3D. The conventions, fixed for the whole engine:
//  - Right-handed, y up; a camera looks along -z. Lengths are metres.
//  - Angles in public APIs are degrees, positive by the right-hand rule. Three angles (x, y, z) mean
//    R = Ry * Rx * Rz: first roll about z, then pitch about x, then yaw about y.
//  - Matrices are stored by columns and multiply column vectors: M * v.
//  - Clip space has y up and a REVERSED depth from 1 (near) to 0 (far).
#include <array>
#include <cstddef>
#include <limits>
#include <optional>

#include "maze/core/math.hpp"

namespace maze {

// Length 1; `fallback` when the vector is too short to have a direction.
Vec3 normalize(Vec3 v, Vec3 fallback = {});

struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;
    bool operator==(const Vec4&) const = default;
    constexpr Vec3 xyz() const { return {x, y, z}; }
};
constexpr Vec4 operator+(Vec4 a, Vec4 b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
constexpr Vec4 operator-(Vec4 a, Vec4 b) { return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; }
constexpr Vec4 operator*(Vec4 a, float s) { return {a.x * s, a.y * s, a.z * s, a.w * s}; }
constexpr float dot(Vec4 a, Vec4 b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

// --- Rotation ------------------------------------------------------------------------------------------------

// A rotation when its length is 1. The order x, y, z, w is that of glTF and Jolt. q and -q are the same rotation.
struct Quat {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
    bool operator==(const Quat&) const = default;

    static Quat from_axis_angle(Vec3 axis, float degrees);  // the axis does not need to have length 1
    static Quat from_euler(Vec3 degrees);
    // Each angle is from -180 to 180, x from -90 to 90. With x at 90 or -90, y and z turn about the same axis:
    // then z is 0. The angles can differ from those given to from_euler, but the rotation is the same.
    Vec3 to_euler() const;
    // Turns -z to `forward` and y as close to `up` as possible. Any `up` is accepted.
    static Quat look_rotation(Vec3 forward, Vec3 up = {0.0f, 1.0f, 0.0f});
};
constexpr float dot(Quat a, Quat b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
constexpr Quat operator*(Quat a, Quat b) {  // first b, then a
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
constexpr Quat conjugate(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }  // the inverse of a rotation
Quat normalize(Quat q);                                               // identity when the length is 0
constexpr Vec3 rotate(Quat q, Vec3 v) {
    const Vec3 u{q.x, q.y, q.z};
    const Vec3 t = cross(u, v) * 2.0f;
    return v + t * q.w + cross(u, t);
}
Quat slerp(Quat a, Quat b, float t);  // constant speed, the shorter way round

// --- Matrix --------------------------------------------------------------------------------------------------

struct Mat4 {
    // Column by column, as shaders and glTF have it: m[12], m[13], m[14] are the translation.
    std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    bool operator==(const Mat4&) const = default;

    constexpr float& at(int row, int column) { return m[static_cast<std::size_t>(column * 4 + row)]; }
    constexpr float at(int row, int column) const { return m[static_cast<std::size_t>(column * 4 + row)]; }
    constexpr Vec4 row(int r) const { return {at(r, 0), at(r, 1), at(r, 2), at(r, 3)}; }
    constexpr Vec4 column(int c) const { return {at(0, c), at(1, c), at(2, c), at(3, c)}; }

    static Mat4 translation(Vec3 t);
    static Mat4 scaling(Vec3 s);
    static Mat4 rotation(Quat q);
    static Mat4 trs(Vec3 position, Quat rotation, Vec3 scale);  // translation * rotation * scale

    // From world to camera space.
    static Mat4 look_at(Vec3 eye, Vec3 target, Vec3 up = {0.0f, 1.0f, 0.0f});
    // `fov` is the full vertical angle in degrees, `aspect` width / height. The far plane is infinitely far away.
    static Mat4 perspective(float fov, float aspect, float near_plane);
    static Mat4 orthographic(float width, float height, float near_plane, float far_plane);
};
Mat4 operator*(const Mat4& a, const Mat4& b);  // first b, then a
Vec4 operator*(const Mat4& a, Vec4 v);
Vec3 transform_point(const Mat4& a, Vec3 p);   // w is taken as 1 and not divided by
Vec3 transform_vector(const Mat4& a, Vec3 v);  // without the translation
Mat4 transpose(const Mat4& a);
std::optional<Mat4> inverse(const Mat4& a);    // nothing when there is none

// --- Pose ----------------------------------------------------------------------------------------------------

// Position, rotation and scale. Unlike a matrix it cannot be skewed; see combine.
struct Pose {
    Vec3 position;
    Quat rotation;
    Vec3 scale{1.0f, 1.0f, 1.0f};
    bool operator==(const Pose&) const = default;
    Mat4 matrix() const { return Mat4::trs(position, rotation, scale); }
};
// The pose in the world of something at `local` below `parent`. Equal to the product of the matrices, except when a
// turned child has a parent with different scales per axis: a matrix would be skewed then, and here the skew is left
// out. So everything has a position, rotation and scale, and `relative` always undoes `combine`.
Pose combine(const Pose& parent, const Pose& local);
Pose relative(const Pose& parent, const Pose& world);  // where the parent's scale is 0, the result is 0 too
Pose lerp(const Pose& a, const Pose& b, float t);      // slerp for the rotation

// --- Shapes --------------------------------------------------------------------------------------------------

// Box along the axes. Empty by default; `include` makes it grow.
struct Aabb {
    static constexpr float kInfinity = std::numeric_limits<float>::infinity();
    Vec3 min{kInfinity, kInfinity, kInfinity};
    Vec3 max{-kInfinity, -kInfinity, -kInfinity};
    bool operator==(const Aabb&) const = default;

    constexpr bool empty() const { return !(min.x <= max.x && min.y <= max.y && min.z <= max.z); }
    constexpr Vec3 center() const { return (min + max) * 0.5f; }
    constexpr Vec3 half_size() const { return (max - min) * 0.5f; }
    void include(Vec3 p);
    void include(const Aabb& b);
    bool contains(Vec3 p) const;
    bool overlaps(const Aabb& b) const;  // touching counts
};
Aabb transform(const Mat4& a, const Aabb& box);  // the box around the transformed box; a must be affine

// Points p with dot(normal, p) + distance == 0. In front of it, where the normal points, the value is positive.
struct Plane {
    Vec3 normal{0.0f, 1.0f, 0.0f};
    float distance = 0.0f;
    static Plane from_point(Vec3 point, Vec3 normal);  // the normal must have length 1
    constexpr float signed_distance(Vec3 p) const { return dot(normal, p) + distance; }
};

// The space a camera sees. The normals point inside.
struct Frustum {
    enum Side { Left, Right, Bottom, Top, Near, Far };
    std::array<Plane, 6> planes;  // an infinite far plane accepts everything
    static Frustum from_matrix(const Mat4& view_projection);
    // False when it is surely outside. A box near a corner of the frustum can be reported as visible.
    bool intersects(const Aabb& box) const;
    bool intersects_sphere(Vec3 center, float radius) const;
};

struct Ray {
    Vec3 origin;
    Vec3 direction{0.0f, 0.0f, -1.0f};  // distances are multiples of its length
    constexpr Vec3 at(float distance) const { return origin + direction * distance; }
};
// Distance to the first hit in front of the origin. Boxes and spheres that contain the origin are hit at 0.
std::optional<float> intersect(const Ray& ray, const Plane& plane);  // from both sides
std::optional<float> intersect(const Ray& ray, const Aabb& box);
std::optional<float> intersect_sphere(const Ray& ray, Vec3 center, float radius);
std::optional<float> intersect_triangle(const Ray& ray, Vec3 a, Vec3 b, Vec3 c);  // from both sides

// --- View ----------------------------------------------------------------------------------------------------

// What a 3D camera sees, and the only place where 3D positions become screen positions and back.
// Screen units are those of 2D: 0, 0 is the top left corner and y points down.
struct View3D {
    Mat4 view;                         // world to camera
    Mat4 projection;                   // camera to clip space
    Vec3 position;                     // of the camera in the world
    Vec2 viewport{1280.0f, 720.0f};    // size of the output in screen units
    // The lens, see Camera3D in render3d. The defaults change nothing.
    float focus_distance = 0.0f;       // metres; 0: everything is sharp
    float f_stop = 2.8f;
    float motion_blur = 0.0f;          // part of the time of a picture that the shutter is open

    // `pose` is that of the camera; its scale is ignored.
    static View3D perspective(const Pose& pose, float fov, float near_plane, Vec2 viewport);
    static View3D orthographic(const Pose& pose, float height, float near_plane, float far_plane, Vec2 viewport);

    Mat4 view_projection() const { return projection * view; }
    std::optional<Vec2> world_to_screen(Vec3 world) const;  // nothing for points behind the camera's near plane
    Ray screen_to_ray(Vec2 screen) const;                   // starts on the near plane; the direction has length 1
};

}  // namespace maze

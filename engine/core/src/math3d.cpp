#include "maze/core/math3d.hpp"

#include <utility>

namespace maze {
namespace {

constexpr float sign(float v) { return v < 0.0f ? -1.0f : 1.0f; }
constexpr Vec3 absolute(Vec3 v) { return {v.x * sign(v.x), v.y * sign(v.y), v.z * sign(v.z)}; }

// D * R * D, where D mirrors the axes with a negative scale. It is a rotation again.
Quat mirrored(Quat q, Vec3 scale) {
    const Vec3 d{sign(scale.x), sign(scale.y), sign(scale.z)};
    return {q.x * d.y * d.z, q.y * d.x * d.z, q.z * d.x * d.y, q.w};
}

float divide(float a, float b) { return b != 0.0f ? a / b : 0.0f; }

// The camera's axes: x to the right, y up, z backwards.
struct Axes {
    Vec3 x, y, z;
};
Axes look_axes(Vec3 forward, Vec3 up) {
    const Vec3 z = -normalize(forward, {0.0f, 0.0f, -1.0f});
    Vec3 x = cross(normalize(up, {0.0f, 1.0f, 0.0f}), z);
    if (dot(x, x) < 1e-10f) x = std::abs(z.y) < 0.9f ? cross({0.0f, 1.0f, 0.0f}, z) : Vec3{1.0f, 0.0f, 0.0f};
    x = normalize(x - z * dot(x, z), {1.0f, 0.0f, 0.0f});
    return {x, cross(z, x), z};
}

Mat4 view_matrix(Vec3 eye, const Axes& a) {
    Mat4 r;
    r.m = {a.x.x, a.y.x, a.z.x, 0, a.x.y,          a.y.y,          a.z.y,          0,
           a.x.z, a.y.z, a.z.z, 0, -dot(a.x, eye), -dot(a.y, eye), -dot(a.z, eye), 1};
    return r;
}

Mat4 camera_matrix(const Pose& pose) {
    const Quat q = normalize(pose.rotation);
    return view_matrix(pose.position, {rotate(q, {1, 0, 0}), rotate(q, {0, 1, 0}), rotate(q, {0, 0, 1})});
}

}  // namespace

Vec3 normalize(Vec3 v, Vec3 fallback) {
    // Scaled first, so that very long and very short vectors do not overflow or vanish.
    const float largest = std::max({std::abs(v.x), std::abs(v.y), std::abs(v.z)});
    if (!(largest > 1e-30f) || !std::isfinite(largest)) return fallback;
    const Vec3 scaled = v / largest;
    return scaled / length(scaled);
}

// --- Rotation ---

Quat Quat::from_axis_angle(Vec3 axis, float degrees) {
    const Vec3 a = normalize(axis);
    // Whole turns first: a large angle would lose precision.
    const float half = to_radians(std::remainder(degrees, 360.0f)) * 0.5f, s = std::sin(half);
    return {a.x * s, a.y * s, a.z * s, std::cos(half)};
}

Quat Quat::from_euler(Vec3 degrees) {
    return from_axis_angle({0, 1, 0}, degrees.y) * from_axis_angle({1, 0, 0}, degrees.x) *
           from_axis_angle({0, 0, 1}, degrees.z);
}

Vec3 Quat::to_euler() const {
    const double n = std::sqrt(double{x} * x + double{y} * y + double{z} * z + double{w} * w);
    if (!(n > 0.0)) return {};
    const double qx = x / n, qy = y / n, qz = z / n, qw = w / n;
    // Elements of the rotation matrix, row and column.
    const double r00 = 1 - 2 * (qy * qy + qz * qz), r01 = 2 * (qx * qy - qz * qw), r02 = 2 * (qx * qz + qy * qw);
    const double r10 = 2 * (qx * qy + qz * qw), r11 = 1 - 2 * (qx * qx + qz * qz), r12 = 2 * (qy * qz - qx * qw);
    const double r20 = 2 * (qx * qz - qy * qw), r21 = 2 * (qy * qz + qx * qw), r22 = 1 - 2 * (qx * qx + qy * qy);

    const double cos_x = std::hypot(r10, r11);
    const double angle_x = std::atan2(-r12, cos_x);
    double angle_y = 0.0, angle_z = 0.0;
    if (cos_x > 1e-6) {
        angle_y = std::atan2(r02, r22);
        // From what is left after undoing y. Near the poles y is imprecise, and z makes up for its error.
        const double c = std::cos(angle_y), s = std::sin(angle_y);
        angle_z = std::atan2(s * r21 - c * r01, c * r00 - s * r20);
    } else {
        angle_y = std::atan2(-r20, r00);
    }
    const auto degrees = [](double radians) {
        return static_cast<float>(radians * (180.0 / 3.14159265358979323846)) + 0.0f;  // + 0: no negative zero
    };
    return {degrees(angle_x), degrees(angle_y), degrees(angle_z)};
}

Quat Quat::look_rotation(Vec3 forward, Vec3 up) {
    const Axes a = look_axes(forward, up);
    const float m00 = a.x.x, m10 = a.x.y, m20 = a.x.z, m01 = a.y.x, m11 = a.y.y, m21 = a.y.z, m02 = a.z.x, m12 = a.z.y,
                m22 = a.z.z;
    // The largest of the four parts first, which avoids dividing by a small number.
    Quat q;
    if (const float trace = m00 + m11 + m22; trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q = {(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, s * 0.25f};
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        q = {s * 0.25f, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s};
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        q = {(m01 + m10) / s, s * 0.25f, (m12 + m21) / s, (m02 - m20) / s};
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        q = {(m02 + m20) / s, (m12 + m21) / s, s * 0.25f, (m10 - m01) / s};
    }
    return normalize(q);
}

Quat normalize(Quat q) {
    const float n = std::sqrt(dot(q, q));
    if (!(n > 1e-20f) || !std::isfinite(n)) return {};
    return {q.x / n, q.y / n, q.z / n, q.w / n};
}

Quat slerp(Quat a, Quat b, float t) {
    float d = dot(a, b);
    if (d < 0.0f) {
        b = {-b.x, -b.y, -b.z, -b.w};
        d = -d;
    }
    float from = 1.0f - t, to = t;
    if (d < 0.9995f) {  // otherwise the straight line is as good, and the division would be imprecise
        const float angle = std::acos(d), s = std::sin(angle);
        from = std::sin(from * angle) / s;
        to = std::sin(to * angle) / s;
    }
    return normalize(Quat{a.x * from + b.x * to, a.y * from + b.y * to, a.z * from + b.z * to, a.w * from + b.w * to});
}

// --- Matrix ---

Mat4 Mat4::translation(Vec3 t) { return trs(t, {}, {1.0f, 1.0f, 1.0f}); }
Mat4 Mat4::scaling(Vec3 s) { return trs({}, {}, s); }
Mat4 Mat4::rotation(Quat q) { return trs({}, q, {1.0f, 1.0f, 1.0f}); }

Mat4 Mat4::trs(Vec3 p, Quat q, Vec3 s) {
    Mat4 r;
    r.m = {(1 - 2 * (q.y * q.y + q.z * q.z)) * s.x,
           2 * (q.x * q.y + q.z * q.w) * s.x,
           2 * (q.x * q.z - q.y * q.w) * s.x,
           0,
           2 * (q.x * q.y - q.z * q.w) * s.y,
           (1 - 2 * (q.x * q.x + q.z * q.z)) * s.y,
           2 * (q.y * q.z + q.x * q.w) * s.y,
           0,
           2 * (q.x * q.z + q.y * q.w) * s.z,
           2 * (q.y * q.z - q.x * q.w) * s.z,
           (1 - 2 * (q.x * q.x + q.y * q.y)) * s.z,
           0,
           p.x,
           p.y,
           p.z,
           1};
    return r;
}

Mat4 Mat4::look_at(Vec3 eye, Vec3 target, Vec3 up) { return view_matrix(eye, look_axes(target - eye, up)); }

Mat4 Mat4::perspective(float fov, float aspect, float near_plane) {
    const float f = 1.0f / std::tan(to_radians(fov) * 0.5f);
    Mat4 r;
    r.m = {f / aspect, 0, 0, 0, 0, f, 0, 0, 0, 0, 0, -1, 0, 0, near_plane, 0};
    return r;
}

Mat4 Mat4::orthographic(float width, float height, float near_plane, float far_plane) {
    const float depth = far_plane - near_plane;
    Mat4 r;
    r.m = {2 / width, 0, 0, 0, 0, 2 / height, 0, 0, 0, 0, 1 / depth, 0, 0, 0, far_plane / depth, 1};
    return r;
}

Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < 4; ++i)
            r.at(i, c) =
                a.at(i, 0) * b.at(0, c) + a.at(i, 1) * b.at(1, c) + a.at(i, 2) * b.at(2, c) + a.at(i, 3) * b.at(3, c);
    return r;
}

Vec4 operator*(const Mat4& a, Vec4 v) {
    return {dot(a.row(0), v), dot(a.row(1), v), dot(a.row(2), v), dot(a.row(3), v)};
}

Vec3 transform_point(const Mat4& a, Vec3 p) { return (a * Vec4{p.x, p.y, p.z, 1.0f}).xyz(); }
Vec3 transform_vector(const Mat4& a, Vec3 v) { return (a * Vec4{v.x, v.y, v.z, 0.0f}).xyz(); }

Mat4 transpose(const Mat4& a) {
    Mat4 r;
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < 4; ++i)
            r.at(c, i) = a.at(i, c);
    return r;
}

std::optional<Mat4> inverse(const Mat4& a) {
    // Gauss-Jordan with the largest pivot, in double: projection and world matrices mix large and small numbers.
    double left[4][4], right[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            left[r][c] = a.at(r, c);
    for (int c = 0; c < 4; ++c) {
        int pivot = c;
        for (int r = c + 1; r < 4; ++r)
            if (std::abs(left[r][c]) > std::abs(left[pivot][c])) pivot = r;
        const double p = left[pivot][c];
        if (!(std::abs(p) > 1e-30) || !std::isfinite(p)) return std::nullopt;
        for (int k = 0; k < 4; ++k) {
            std::swap(left[c][k], left[pivot][k]);
            std::swap(right[c][k], right[pivot][k]);
        }
        for (int k = 0; k < 4; ++k) {
            left[c][k] /= p;
            right[c][k] /= p;
        }
        for (int r = 0; r < 4; ++r) {
            const double factor = left[r][c];
            if (r == c || factor == 0.0) continue;
            for (int k = 0; k < 4; ++k) {
                left[r][k] -= factor * left[c][k];
                right[r][k] -= factor * right[c][k];
            }
        }
    }
    Mat4 result;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            result.at(r, c) = static_cast<float>(right[r][c]);
    return result;
}

// --- Pose ---

Pose combine(const Pose& parent, const Pose& local) {
    return {parent.position + rotate(parent.rotation, parent.scale * local.position),
            normalize(parent.rotation * mirrored(local.rotation, parent.scale)), parent.scale * local.scale};
}

Pose relative(const Pose& parent, const Pose& world) {
    const Quat back = conjugate(parent.rotation);
    const Vec3 p = rotate(back, world.position - parent.position);
    return {{divide(p.x, parent.scale.x), divide(p.y, parent.scale.y), divide(p.z, parent.scale.z)},
            mirrored(normalize(back * world.rotation), parent.scale),
            {divide(world.scale.x, parent.scale.x), divide(world.scale.y, parent.scale.y),
             divide(world.scale.z, parent.scale.z)}};
}

Pose lerp(const Pose& a, const Pose& b, float t) {
    return {lerp(a.position, b.position, t), slerp(a.rotation, b.rotation, t), lerp(a.scale, b.scale, t)};
}

// --- Shapes ---

void Aabb::include(Vec3 p) {
    min = {std::min(min.x, p.x), std::min(min.y, p.y), std::min(min.z, p.z)};
    max = {std::max(max.x, p.x), std::max(max.y, p.y), std::max(max.z, p.z)};
}

void Aabb::include(const Aabb& b) {
    if (b.empty()) return;
    include(b.min);
    include(b.max);
}

bool Aabb::contains(Vec3 p) const {
    return p.x >= min.x && p.x <= max.x && p.y >= min.y && p.y <= max.y && p.z >= min.z && p.z <= max.z;
}

bool Aabb::overlaps(const Aabb& b) const {
    return min.x <= b.max.x && b.min.x <= max.x && min.y <= b.max.y && b.min.y <= max.y && min.z <= b.max.z &&
           b.min.z <= max.z;
}

Aabb transform(const Mat4& a, const Aabb& box) {
    if (box.empty()) return {};
    const Vec3 center = transform_point(a, box.center()), half = box.half_size();
    const Vec3 size = absolute(a.column(0).xyz()) * half.x + absolute(a.column(1).xyz()) * half.y +
                      absolute(a.column(2).xyz()) * half.z;
    return {center - size, center + size};
}

Plane Plane::from_point(Vec3 point, Vec3 normal) { return {normal, -dot(normal, point)}; }

Frustum Frustum::from_matrix(const Mat4& a) {
    const auto plane = [](Vec4 v) -> Plane {
        const float n = length(v.xyz());
        if (!(n > 1e-12f)) return {{}, 1.0f};  // infinitely far away
        return {v.xyz() / n, v.w / n};
    };
    const Vec4 x = a.row(0), y = a.row(1), z = a.row(2), w = a.row(3);
    // Inside: -w <= x <= w, -w <= y <= w, and 0 (far) <= z <= w (near).
    return {{plane(w + x), plane(w - x), plane(w + y), plane(w - y), plane(w - z), plane(z)}};
}

bool Frustum::intersects(const Aabb& box) const {
    if (box.empty()) return false;
    const Vec3 center = box.center(), half = box.half_size();
    return std::all_of(planes.begin(), planes.end(), [&](const Plane& p) {
        return p.signed_distance(center) + dot(absolute(p.normal), half) >= 0.0f;
    });
}

bool Frustum::intersects_sphere(Vec3 center, float radius) const {
    return std::all_of(planes.begin(), planes.end(),
                       [&](const Plane& p) { return p.signed_distance(center) >= -radius; });
}

std::optional<float> intersect(const Ray& ray, const Plane& plane) {
    const float speed = dot(plane.normal, ray.direction);
    if (speed == 0.0f) return std::nullopt;
    const float t = -plane.signed_distance(ray.origin) / speed;
    if (!(t >= 0.0f) || !std::isfinite(t)) return std::nullopt;
    return t;
}

std::optional<float> intersect(const Ray& ray, const Aabb& box) {
    if (box.empty()) return std::nullopt;
    float enter = 0.0f, leave = Aabb::kInfinity;
    const auto axis = [&](float origin, float direction, float low, float high) {
        if (direction == 0.0f) return origin >= low && origin <= high;
        float a = (low - origin) / direction, b = (high - origin) / direction;
        if (a > b) std::swap(a, b);
        enter = std::max(enter, a);
        leave = std::min(leave, b);
        return enter <= leave;
    };
    if (!axis(ray.origin.x, ray.direction.x, box.min.x, box.max.x) ||
        !axis(ray.origin.y, ray.direction.y, box.min.y, box.max.y) ||
        !axis(ray.origin.z, ray.direction.z, box.min.z, box.max.z))
        return std::nullopt;
    return enter;
}

std::optional<float> intersect_sphere(const Ray& ray, Vec3 center, float radius) {
    const Vec3 to = ray.origin - center;
    const float c = dot(to, to) - radius * radius;
    if (c <= 0.0f) return 0.0f;
    const float a = dot(ray.direction, ray.direction), b = dot(to, ray.direction);
    const float discriminant = b * b - a * c;
    if (b >= 0.0f || discriminant < 0.0f) return std::nullopt;
    return (-b - std::sqrt(discriminant)) / a;
}

std::optional<float> intersect_triangle(const Ray& ray, Vec3 a, Vec3 b, Vec3 c) {
    const Vec3 ab = b - a, ac = c - a, p = cross(ray.direction, ac);
    const float det = dot(ab, p);
    if (det == 0.0f) return std::nullopt;
    const Vec3 from = ray.origin - a;
    const float u = dot(from, p) / det;
    if (!(u >= 0.0f && u <= 1.0f)) return std::nullopt;
    const Vec3 q = cross(from, ab);
    const float v = dot(ray.direction, q) / det;
    if (!(v >= 0.0f && u + v <= 1.0f)) return std::nullopt;
    const float t = dot(ac, q) / det;
    if (!(t >= 0.0f)) return std::nullopt;
    return t;
}

// --- View ---

View3D View3D::perspective(const Pose& pose, float fov, float near_plane, Vec2 viewport) {
    return {camera_matrix(pose), Mat4::perspective(fov, viewport.x / viewport.y, near_plane), pose.position, viewport};
}

View3D View3D::orthographic(const Pose& pose, float height, float near_plane, float far_plane, Vec2 viewport) {
    return {camera_matrix(pose), Mat4::orthographic(height * viewport.x / viewport.y, height, near_plane, far_plane),
            pose.position, viewport};
}

std::optional<Vec2> View3D::world_to_screen(Vec3 world) const {
    const Vec3 local = transform_point(view, world);
    const Vec4 clip = projection * Vec4{local.x, local.y, local.z, 1.0f};
    if (!(clip.w > 0.0f) || clip.z > clip.w) return std::nullopt;
    return Vec2{(clip.x / clip.w + 1.0f) * 0.5f * viewport.x, (1.0f - clip.y / clip.w) * 0.5f * viewport.y};
}

Ray View3D::screen_to_ray(Vec2 screen) const {
    const float x = screen.x / viewport.x * 2.0f - 1.0f, y = 1.0f - screen.y / viewport.y * 2.0f;
    const std::optional<Mat4> to_camera = inverse(projection);
    if (!to_camera) return {position, {0.0f, 0.0f, -1.0f}};
    // Two points at different depths, in camera space, where numbers are small and precise.
    const auto at_depth = [&](float depth) {
        const Vec4 p = *to_camera * Vec4{x, y, depth, 1.0f};
        return p.xyz() / p.w;
    };
    const Vec3 near_point = at_depth(1.0f), direction = normalize(at_depth(0.5f) - near_point, {0.0f, 0.0f, -1.0f});
    // The view matrix has only a rotation and a translation, so its transpose turns back.
    const Mat4 back = transpose(view);
    return {position + transform_vector(back, near_point), transform_vector(back, direction)};
}

}  // namespace maze

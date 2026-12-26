#include "model/view_3d.hpp"

#include <algorithm>
#include <cmath>

#include "model/scene_view.hpp"

namespace maze::editor {

namespace {

constexpr float kNear = 0.05f;
constexpr float kMinDistance = 0.1f;
constexpr float kMaxDistance = 5000.0f;
constexpr float kDegreesPerPixel = 0.22f;
constexpr float kOrthographicDepth = 10000.0f;

float half_height(float distance) { return distance * std::tan(to_radians(FreeCamera::kFov) * 0.5f); }

}  // namespace

Vec3 FreeCamera::position() const { return target_ - forward() * distance_; }

View3D FreeCamera::view() const {
    if (!orthographic_) return View3D::perspective({position(), rotation(), {1, 1, 1}}, kFov, kNear, viewport_);
    // Far away, so that nothing is cut off when zooming in.
    const Vec3 from = target_ - forward() * (kOrthographicDepth * 0.5f);
    return View3D::orthographic({from, rotation(), {1, 1, 1}}, 2.0f * half_height(distance_), kNear, kOrthographicDepth,
                                viewport_);
}

void FreeCamera::orbit(Vec2 mouse) {
    yaw_ = std::remainder(yaw_ - mouse.x * kDegreesPerPixel, 360.0f);
    pitch_ = std::clamp(pitch_ - mouse.y * kDegreesPerPixel, -90.0f, 90.0f);
}

void FreeCamera::look(Vec2 mouse) {
    const Vec3 from = position();
    orbit(mouse);
    target_ = from + forward() * distance_;
}

void FreeCamera::pan(Vec2 mouse) {
    const float metres = 2.0f * half_height(distance_) / std::max(viewport_.y, 1.0f);
    const Quat turn = rotation();
    target_ += rotate(turn, {-mouse.x * metres, mouse.y * metres, 0.0f});
}

void FreeCamera::zoom(float steps) {
    distance_ = std::clamp(distance_ * std::pow(0.87f, steps), kMinDistance, kMaxDistance);
}

void FreeCamera::fly(Vec3 direction, float seconds, bool fast) {
    const Quat turn = rotation();
    const Vec3 step = rotate(turn, {direction.x, 0.0f, direction.z}) + Vec3{0.0f, direction.y, 0.0f};
    target_ += normalize(step) * (speed_ * seconds * (fast ? 4.0f : 1.0f));
}

void FreeCamera::change_speed(float steps) { speed_ = std::clamp(speed_ * std::pow(1.2f, steps), 0.1f, 500.0f); }

void FreeCamera::place(Vec3 position, Vec3 target) {
    const Vec3 way = target - position;
    distance_ = std::clamp(length(way), kMinDistance, kMaxDistance);
    look_along(way);
    target_ = target;
}

void FreeCamera::frame(const Aabb& box) {
    if (box.empty()) return;
    target_ = box.center();
    const float radius = std::max(length(box.half_size()), 0.25f);
    const float narrow = std::min(1.0f, viewport_.x / std::max(viewport_.y, 1.0f));
    distance_ = std::clamp(radius / std::sin(to_radians(kFov) * 0.5f) / narrow * 1.15f, kMinDistance, kMaxDistance);
}

void FreeCamera::look_along(Vec3 direction) {
    const Vec3 d = normalize(direction, {0.0f, 0.0f, -1.0f});
    pitch_ = to_degrees(std::asin(std::clamp(d.y, -1.0f, 1.0f)));
    // Straight up or down, the present yaw is as good as any other: snap it, so that the grid is upright.
    yaw_ = std::abs(d.y) > 0.9999f ? std::round(yaw_ / 90.0f) * 90.0f : to_degrees(std::atan2(-d.x, -d.z));
}

// --- Projection ---

Vec2 Projector::on_screen(Vec4 clip) const {
    return {(clip.x / clip.w * 0.5f + 0.5f) * viewport_.x, (0.5f - clip.y / clip.w * 0.5f) * viewport_.y};
}

// In front of the near plane, depth is at most 1: z <= w.
std::optional<Vec2> Projector::point(Vec3 world) const {
    const Vec4 clip = matrix_ * Vec4{world.x, world.y, world.z, 1.0f};
    if (clip.w <= 0.0f || clip.z > clip.w) return std::nullopt;
    return on_screen(clip);
}

std::optional<std::pair<Vec2, Vec2>> Projector::line(Vec3 a, Vec3 b) const {
    Vec4 p = matrix_ * Vec4{a.x, a.y, a.z, 1.0f}, q = matrix_ * Vec4{b.x, b.y, b.z, 1.0f};
    const float inside_p = p.w - p.z, inside_q = q.w - q.z;
    if (inside_p < 0.0f && inside_q < 0.0f) return std::nullopt;
    if (inside_p < 0.0f) p = p + (q - p) * (inside_p / (inside_p - inside_q));
    if (inside_q < 0.0f) q = q + (p - q) * (inside_q / (inside_q - inside_p));
    if (p.w <= 0.0f || q.w <= 0.0f) return std::nullopt;
    // Far outside, the numbers get too large for drawing.
    const auto limited = [](Vec2 v) { return std::abs(v.x) < 1e6f && std::abs(v.y) < 1e6f; };
    const Vec2 from = on_screen(p), to = on_screen(q);
    if (!limited(from) || !limited(to)) return std::nullopt;
    return std::pair{from, to};
}

float world_size(const View3D& view, Vec3 at, float pixels) {
    const Vec4 clip = view.view_projection() * Vec4{at.x, at.y, at.z, 1.0f};
    const float scale = view.projection.at(1, 1);  // clip units per metre at w = 1
    if (scale == 0.0f || view.viewport.y <= 0.0f) return 1.0f;
    return pixels * 2.0f / view.viewport.y * std::max(std::abs(clip.w), 1e-4f) / scale;
}

// --- Lines ---

void grid_lines(const FreeCamera& camera, const std::function<void(const GridLine&)>& line) {
    // The two directions of the rows, and the normal.
    int normal = 1;
    if (camera.orthographic()) {
        const Vec3 f = camera.forward();
        const float x = std::abs(f.x), y = std::abs(f.y), z = std::abs(f.z);
        if (x > 0.999f)
            normal = 0;
        else if (z > 0.999f)
            normal = 2;
        else if (y < 0.02f)
            return;  // the ground is seen from its edge
    }
    const int first = normal == 0 ? 1 : 0, second = normal == 2 ? 1 : 2;
    const auto axis = [](int i) { return Vec3{i == 0 ? 1.0f : 0.0f, i == 1 ? 1.0f : 0.0f, i == 2 ? 1.0f : 0.0f}; };
    const Vec3 u = axis(first), v = axis(second);

    const Vec3 middle = camera.target();
    const float height = std::abs(dot(camera.position(), axis(normal)));
    const float away = camera.orthographic() ? camera.distance() : std::max(height, camera.distance() * 0.5f);
    const float step = std::pow(10.0f, std::max(0.0f, std::floor(std::log10(std::max(away, 0.1f) / 8.0f)) + 1.0f));
    constexpr int kRows = 32, kPieces = 8;
    const float reach = step * static_cast<float>(kRows);
    const float cu = std::round(dot(middle, u) / step) * step, cv = std::round(dot(middle, v) / step) * step;
    const auto rows = [&](Vec3 along, Vec3 across, float c_along, float c_across, int along_axis) {
        for (int i = -kRows; i <= kRows; ++i) {
            const float at = c_across + static_cast<float>(i) * step;
            GridLine piece;
            piece.axis = std::abs(at) < step * 0.5f ? along_axis : -1;
            piece.major = std::abs(std::remainder(at, step * 10.0f)) < step * 0.5f;
            for (int k = 0; k < kPieces; ++k) {
                const float a = -reach + 2.0f * reach * static_cast<float>(k) / kPieces;
                const float b = -reach + 2.0f * reach * static_cast<float>(k + 1) / kPieces;
                const float far = length(Vec2{(a + b) * 0.5f, at - c_across}) / reach;
                piece.strength = std::clamp(1.15f - far, 0.0f, 1.0f);
                if (piece.strength <= 0.0f) continue;
                piece.from = along * (c_along + a) + across * at;
                piece.to = along * (c_along + b) + across * at;
                line(piece);
            }
        }
    };
    rows(u, v, cu, cv, first);
    rows(v, u, cv, cu, second);
}

void box_lines(const Pose& pose, const Aabb& box, const LineFunction& line) {
    if (box.empty()) return;
    std::array<Vec3, 8> corners;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const Vec3 p{(i & 1) != 0 ? box.max.x : box.min.x, (i & 2) != 0 ? box.max.y : box.min.y,
                     (i & 4) != 0 ? box.max.z : box.min.z};
        corners[i] = pose.position + rotate(pose.rotation, pose.scale * p);
    }
    for (std::size_t i = 0; i < corners.size(); ++i)
        for (const std::size_t bit : {1u, 2u, 4u})
            if ((i & bit) == 0) line(corners[i], corners[i | bit]);
}

void circle_lines(Vec3 center, Vec3 a, Vec3 b, float radius, const LineFunction& line, float degrees) {
    const int steps = std::max(8, static_cast<int>(degrees / 360.0f * 48.0f));
    Vec3 last = center + a * radius;
    for (int i = 1; i <= steps; ++i) {
        const float angle = to_radians(degrees * static_cast<float>(i) / static_cast<float>(steps));
        const Vec3 next = center + (a * std::cos(angle) + b * std::sin(angle)) * radius;
        line(last, next);
        last = next;
    }
}

Vec3 snap(Vec3 value, float step) { return {snap(value.x, step), snap(value.y, step), snap(value.z, step)}; }

Vec3 tidy(Vec3 value, float step) {
    const double steps = std::round(1.0 / static_cast<double>(step));  // in one unit
    const auto one = [&](float v) {
        return static_cast<float>(std::round(static_cast<double>(v) * steps) / steps) + 0.0f;  // no -0
    };
    return {one(value.x), one(value.y), one(value.z)};
}

}  // namespace maze::editor

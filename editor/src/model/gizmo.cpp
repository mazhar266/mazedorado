#include "model/gizmo.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "maze/ecs/hierarchy.hpp"
#include "model/scene_view.hpp"

namespace maze::editor {

namespace {

constexpr float kPlaneFrom = 0.22f, kPlaneTo = 0.46f;  // of the squares, relative to the axes

int axis_of(GizmoHandle handle) {
    switch (handle) {
    case GizmoHandle::X:
    case GizmoHandle::YZ: return 0;
    case GizmoHandle::Y:
    case GizmoHandle::ZX: return 1;
    case GizmoHandle::Z:
    case GizmoHandle::XY: return 2;
    default: return -1;
    }
}
bool is_axis(GizmoHandle handle) {
    return handle == GizmoHandle::X || handle == GizmoHandle::Y || handle == GizmoHandle::Z;
}
constexpr std::array kAxes{GizmoHandle::X, GizmoHandle::Y, GizmoHandle::Z};
constexpr std::array kPlanes{GizmoHandle::YZ, GizmoHandle::ZX, GizmoHandle::XY};

// From the camera to a place.
Vec3 sight(const View3D& view, Vec3 at) {
    const std::optional<Vec2> screen = view.world_to_screen(at);
    return view.screen_to_ray(screen.value_or(view.viewport * 0.5f)).direction;
}

float distance_to_line(Vec2 p, Vec2 a, Vec2 b) {
    const Vec2 way = b - a;
    const float square = dot(way, way);
    const float t = square > 0.0f ? std::clamp(dot(p - a, way) / square, 0.0f, 1.0f) : 0.0f;
    return length(p - (a + way * t));
}

bool inside(const std::array<Vec2, 4>& corners, Vec2 p) {
    int left = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        const Vec2 a = corners[i], b = corners[(i + 1) % 4];
        left += (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x) > 0.0f ? 1 : -1;
    }
    return std::abs(left) == 4;
}

float& component(Vec3& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }

bool upright(Quat q) { return std::abs(q.w) > 0.99999f; }

std::vector<Vec3> circle(Vec3 center, Vec3 a, Vec3 b, float radius) {
    constexpr int kSteps = 64;
    std::vector<Vec3> points;
    for (int i = 0; i < kSteps; ++i) {
        const float angle = 2.0f * kPi * static_cast<float>(i) / kSteps;
        points.push_back(center + (a * std::cos(angle) + b * std::sin(angle)) * radius);
    }
    return points;
}

}  // namespace

const char* to_string(GizmoHandle handle) {
    static constexpr const char* kNames[] = {"", "x", "y", "z", "yz", "zx", "xy", "view", "all"};
    return kNames[static_cast<int>(handle)];
}

Vec3 GizmoFrame::axis(int i) const {
    return rotate(axes, {i == 0 ? 1.0f : 0.0f, i == 1 ? 1.0f : 0.0f, i == 2 ? 1.0f : 0.0f});
}

GizmoShape GizmoShape::make(GizmoMode mode, const GizmoFrame& frame, const View3D& view, float pixels) {
    GizmoShape shape;
    shape.mode = mode;
    shape.frame = frame;
    shape.size = world_size(view, frame.origin, pixels);
    const Vec3 to_origin = sight(view, frame.origin);
    for (int i = 0; i < 3; ++i) {
        const float facing = std::abs(dot(to_origin, frame.axis(i)));
        shape.axis_visible[static_cast<std::size_t>(i)] = mode == GizmoMode::Rotate || facing < 0.985f;
        shape.plane_visible[static_cast<std::size_t>(i)] = mode == GizmoMode::Move && facing > 0.2f;
    }
    return shape;
}

std::array<Vec3, 4> GizmoShape::plane(int normal) const {
    const Vec3 a = frame.axis((normal + 1) % 3) * size, b = frame.axis((normal + 2) % 3) * size;
    const Vec3 o = frame.origin;
    return {o + a * kPlaneFrom + b * kPlaneFrom, o + a * kPlaneTo + b * kPlaneFrom, o + a * kPlaneTo + b * kPlaneTo,
            o + a * kPlaneFrom + b * kPlaneTo};
}

std::vector<Vec3> GizmoShape::ring(int axis) const {
    return circle(frame.origin, frame.axis((axis + 1) % 3), frame.axis((axis + 2) % 3), size);
}

Vec3 GizmoShape::grip(GizmoHandle handle, const View3D& view) const {
    const Vec3 to_origin = sight(view, frame.origin);
    if (handle == GizmoHandle::View && mode == GizmoMode::Rotate)
        return frame.origin + normalize(cross(to_origin, {0.31f, 0.9f, 0.2f}), {1, 0, 0}) * (size * kViewRing);
    const int axis = axis_of(handle);
    if (axis < 0) return frame.origin;
    if (!is_axis(handle)) {
        const std::array<Vec3, 4> corners = plane(axis);
        return (corners[0] + corners[2]) * 0.5f;
    }
    if (mode != GizmoMode::Rotate) return frame.origin + frame.axis(axis) * (size * 0.85f);
    // On the ring, on the near side and away from the other rings.
    Vec3 best = axis_end((axis + 1) % 3);
    float best_value = -std::numeric_limits<float>::infinity();
    for (const Vec3 p : ring(axis)) {
        const Vec3 way = normalize(p - frame.origin);
        const float a = std::abs(dot(way, frame.axis((axis + 1) % 3))),
                    b = std::abs(dot(way, frame.axis((axis + 2) % 3)));
        const float value = -dot(way, to_origin) + 2.0f * std::min(a, b);
        if (value > best_value) {
            best_value = value;
            best = p;
        }
    }
    return best;
}

GizmoHandle gizmo_hit(const GizmoShape& shape, const View3D& view, Vec2 mouse, float tolerance) {
    const Projector projector(view);
    const std::optional<Vec2> origin = projector.point(shape.frame.origin);
    if (!origin) return GizmoHandle::None;
    GizmoHandle best = GizmoHandle::None;
    float best_distance = tolerance;
    const auto offer = [&](GizmoHandle handle, float distance) {
        if (distance >= best_distance) return;
        best = handle;
        best_distance = distance;
    };
    const auto to_segment = [&](Vec3 a, Vec3 b) {
        const auto line = projector.line(a, b);
        return line ? distance_to_line(mouse, line->first, line->second) : std::numeric_limits<float>::infinity();
    };
    if (shape.mode == GizmoMode::Rotate) {
        const Vec3 to_origin = sight(view, shape.frame.origin);
        for (int i = 0; i < 3; ++i) {
            const std::vector<Vec3> points = shape.ring(i);
            for (std::size_t k = 0; k < points.size(); ++k) {
                const Vec3 a = points[k], b = points[(k + 1) % points.size()];
                // The far half is drawn weakly and cannot be taken.
                if (dot((a + b) * 0.5f - shape.frame.origin, to_origin) > shape.size * 0.1f) continue;
                offer(kAxes[static_cast<std::size_t>(i)], to_segment(a, b));
            }
        }
        const float pixels = shape.size * kViewRing / world_size(view, shape.frame.origin, 1.0f);
        offer(GizmoHandle::View, std::abs(length(mouse - *origin) - pixels));
        return best;
    }
    if (length(mouse - *origin) < tolerance * 1.2f)
        return shape.mode == GizmoMode::Move ? GizmoHandle::View : GizmoHandle::All;
    for (int i = 0; i < 3; ++i)
        if (shape.axis_visible[static_cast<std::size_t>(i)])
            offer(kAxes[static_cast<std::size_t>(i)],
                  to_segment(shape.frame.origin + shape.frame.axis(i) * (shape.size * 0.12f), shape.axis_end(i)));
    if (best != GizmoHandle::None) return best;
    for (int i = 0; i < 3; ++i) {
        if (!shape.plane_visible[static_cast<std::size_t>(i)]) continue;
        std::array<Vec2, 4> corners;
        bool seen = true;
        const std::array<Vec3, 4> world = shape.plane(i);
        for (std::size_t k = 0; k < 4; ++k) {
            const std::optional<Vec2> p = projector.point(world[k]);
            seen = seen && p;
            corners[k] = p.value_or(Vec2{});
        }
        if (seen && inside(corners, mouse)) return kPlanes[static_cast<std::size_t>(i)];
    }
    return best;
}

// --- Drag ---

GizmoDrag::GizmoDrag(const GizmoShape& shape, GizmoHandle handle, const View3D& view, Vec2 mouse)
    : shape_(shape), handle_(handle), start_mouse_(mouse) {
    const Vec3 origin = shape_.frame.origin;
    if (shape_.mode == GizmoMode::Rotate) {
        const Vec3 to_origin = sight(view, origin);
        turn_axis_ = is_axis(handle) ? shape_.frame.axis(axis_of(handle)) : -to_origin;
        edge_on_ = std::abs(dot(turn_axis_, to_origin)) < 0.15f;
        const std::optional<Vec3> hit = on_plane(view, mouse, turn_axis_);
        if (!edge_on_ && hit && length(*hit - origin) > shape_.size * 1e-3f) {
            start_point_ = *hit;
            return;
        }
        // Here the mouse moves along the ring as it looks on the screen.
        edge_on_ = true;
        const Vec3 near_side = origin - normalize(to_origin - turn_axis_ * dot(to_origin, turn_axis_)) * shape_.size;
        const Vec3 way = cross(turn_axis_, near_side - origin) * to_radians(1.0f);  // for one degree
        const std::optional<Vec2> a = view.world_to_screen(near_side), b = view.world_to_screen(near_side + way);
        if (a && b)
            if (const Vec2 pixels = *b - *a; dot(pixels, pixels) > 0.0f) tangent_ = pixels / dot(pixels, pixels);
        return;
    }
    if (is_axis(handle))
        start_along_ = last_ = along(view, mouse, shape_.frame.axis(axis_of(handle)), 0.0f);
    else if (handle != GizmoHandle::All)
        start_point_ =
            on_plane(view, mouse, axis_of(handle) >= 0 ? shape_.frame.axis(axis_of(handle)) : sight(view, origin))
                .value_or(origin);
}

// Metres from the origin to the point of the axis that is closest to the mouse.
float GizmoDrag::along(const View3D& view, Vec2 mouse, Vec3 axis, float fallback) const {
    const Ray ray = view.screen_to_ray(mouse);
    const Vec3 between = shape_.frame.origin - ray.origin;
    const float b = dot(axis, ray.direction), d = dot(axis, between), e = dot(ray.direction, between);
    const float denominator = 1.0f - b * b;
    if (denominator < 1e-4f) return fallback;  // the mouse points along the axis
    const float t = (b * e - d) / denominator;
    if (dot(shape_.frame.origin + axis * t - ray.origin, ray.direction) <= 0.0f) return fallback;  // behind the camera
    return t;
}

std::optional<Vec3> GizmoDrag::on_plane(const View3D& view, Vec2 mouse, Vec3 normal) const {
    const Ray ray = view.screen_to_ray(mouse);
    if (std::abs(dot(ray.direction, normal)) < 0.02f) return std::nullopt;  // almost at the horizon of the plane
    const std::optional<float> t = intersect(ray, Plane::from_point(shape_.frame.origin, normal));
    if (!t) return std::nullopt;
    return ray.at(*t);
}

GizmoChange GizmoDrag::update(const View3D& view, Vec2 mouse, const SnapSettings3D& snapping) {
    GizmoChange change;
    const GizmoFrame& frame = shape_.frame;
    const int axis = axis_of(handle_);
    if (shape_.mode == GizmoMode::Rotate) {
        float degrees = last_;
        if (edge_on_) {
            degrees = dot(mouse - start_mouse_, tangent_);
        } else if (const std::optional<Vec3> hit = on_plane(view, mouse, turn_axis_)) {
            const Vec3 from = start_point_ - frame.origin, to = *hit - frame.origin;
            const float angle = to_degrees(std::atan2(dot(cross(from, to), turn_axis_), dot(from, to)));
            degrees = last_ + std::remainder(angle - last_, 360.0f);  // more than half a turn is possible
        }
        last_ = degrees;
        if (snapping.on) degrees = snap(degrees, snapping.angle);
        change.turn = Quat::from_axis_angle(turn_axis_, degrees);
        change.amount = degrees;
        return change;
    }
    if (shape_.mode == GizmoMode::Scale) {
        float factor = 1.0f;
        if (handle_ == GizmoHandle::All) {
            factor = std::exp((mouse.x - start_mouse_.x - (mouse.y - start_mouse_.y)) / 160.0f);
        } else {
            last_ = along(view, mouse, frame.axis(axis), last_);
            if (std::abs(start_along_) > 1e-6f) factor = last_ / start_along_;
        }
        if (snapping.on) factor = snap(factor, snapping.scale);
        factor = std::max(factor, snapping.on ? snapping.scale : 0.01f);
        if (handle_ == GizmoHandle::All)
            change.scale = {factor, factor, factor};
        else
            component(change.scale, axis) = factor;
        change.amount = factor;
        return change;
    }
    if (is_axis(handle_)) {
        last_ = along(view, mouse, frame.axis(axis), last_);
        last_move_ = frame.axis(axis) * (last_ - start_along_);
    } else {
        const Vec3 normal = axis >= 0 ? frame.axis(axis) : sight(view, frame.origin);
        if (const std::optional<Vec3> hit = on_plane(view, mouse, normal)) last_move_ = *hit - start_point_;
    }
    change.move = last_move_;
    if (snapping.on && handle_ != GizmoHandle::View) {
        Vec3 local = rotate(conjugate(frame.axes), change.move);
        Vec3 origin = frame.origin;
        for (int i = 0; i < 3; ++i) {
            const bool used = is_axis(handle_) ? i == axis : i != axis;
            float& way = component(local, i);
            if (!used)
                way = 0.0f;
            else if (upright(frame.axes))
                way = snap(component(origin, i) + way, snapping.move) - component(origin, i);
            else
                way = snap(way, snapping.move);
        }
        change.move = rotate(frame.axes, local);
    }
    change.amount = length(change.move);
    return change;
}

Transform GizmoDrag::apply(const GizmoChange& change, const Transform& start) const {
    const Vec3 origin = shape_.frame.origin;
    const Quat axes = shape_.frame.axes;
    Transform result = start;
    switch (shape_.mode) {
    case GizmoMode::Move: result.position = tidy(start.position + change.move); break;
    case GizmoMode::Rotate:
        if (change.amount == 0.0f) break;
        result.position = tidy(origin + rotate(change.turn, start.position - origin));
        result.rotation = tidy(normalize(change.turn * Quat::from_euler(start.rotation)).to_euler(), 1e-3f);
        break;
    case GizmoMode::Scale:
        result.position = tidy(origin + rotate(axes, change.scale * rotate(conjugate(axes), start.position - origin)));
        result.scale = tidy(start.scale * change.scale);
        break;
    }
    return result;
}

}  // namespace maze::editor

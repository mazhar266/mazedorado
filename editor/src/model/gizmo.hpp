#pragma once
// The handles for moving, turning and scaling in the 3D scene view: where they are, which one is under the mouse, and
// what a drag means. Only calculations; the drawing is in ui/scene_panel_3d.cpp. Mouse positions are pixels of the
// view.
#include <array>
#include <vector>

#include "maze/core/math3d.hpp"
#include "maze/ecs/components.hpp"
#include "model/view_3d.hpp"

namespace maze::editor {

enum class GizmoMode { Move, Rotate, Scale };

enum class GizmoHandle {
    None,
    X,  // along or about one axis
    Y,
    Z,
    YZ,  // moves along two axes
    ZX,
    XY,
    View,  // moves in the plane of the picture, or turns about the line of sight
    All  // scales all axes
};
const char* to_string(GizmoHandle handle);  // "x", "yz", "all", ...

struct GizmoFrame {
    Vec3 origin;
    Quat axes;  // the world's, or those of the entity
    Vec3 axis(int i) const;
};

inline constexpr float kGizmoPixels = 92.0f;  // length of an axis, before the scale of the display

// Shape of the gizmo in the world for one view.
struct GizmoShape {
    GizmoMode mode = GizmoMode::Move;
    GizmoFrame frame;
    float size = 1.0f;  // metres of an axis
    std::array<bool, 3> axis_visible{};  // false: seen from its end, cannot be used
    std::array<bool, 3> plane_visible{};  // by the axis that is its normal

    static GizmoShape make(GizmoMode mode, const GizmoFrame& frame, const View3D& view, float pixels = kGizmoPixels);
    Vec3 axis_end(int axis) const { return frame.origin + frame.axis(axis) * size; }
    std::array<Vec3, 4> plane(int normal) const;  // a small square between the other two axes
    std::vector<Vec3> ring(int axis) const;  // closed
    // A place on the handle where it can be taken, for tests and scripted input.
    Vec3 grip(GizmoHandle handle, const View3D& view) const;
};
inline constexpr float kViewRing = 1.18f;  // of the ring for GizmoHandle::View, relative to the others

GizmoHandle gizmo_hit(const GizmoShape& shape, const View3D& view, Vec2 mouse, float tolerance = 8.0f);

struct GizmoChange {
    Vec3 move;
    Quat turn;  // in the world
    Vec3 scale{1.0f, 1.0f, 1.0f};
    float amount = 0.0f;  // degrees or factor, for the label
};

class GizmoDrag {
public:
    GizmoDrag() = default;
    GizmoDrag(const GizmoShape& shape, GizmoHandle handle, const View3D& view, Vec2 mouse);

    bool active() const { return handle_ != GizmoHandle::None; }
    GizmoHandle handle() const { return handle_; }
    GizmoMode mode() const { return shape_.mode; }
    // The whole change since the start. `snap`: moves land on multiples of the step when the axes are the world's;
    // otherwise the way is a multiple.
    GizmoChange update(const View3D& view, Vec2 mouse, const SnapSettings3D& snap);
    // The new place in the world of something that was at `start`.
    Transform apply(const GizmoChange& change, const Transform& start) const;

private:
    float along(const View3D& view, Vec2 mouse, Vec3 axis, float fallback) const;
    std::optional<Vec3> on_plane(const View3D& view, Vec2 mouse, Vec3 normal) const;

    GizmoShape shape_;
    GizmoHandle handle_ = GizmoHandle::None;
    Vec2 start_mouse_;
    Vec3 start_point_;
    float start_along_ = 0.0f;
    float last_ = 0.0f;  // the last usable value: metres along the axis, or degrees
    Vec3 last_move_;
    Vec3 turn_axis_;
    bool edge_on_ = false;  // the ring is seen from its edge
    Vec2 tangent_;  // then: degrees per pixel
};

}  // namespace maze::editor

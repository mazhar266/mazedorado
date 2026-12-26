#pragma once
// Geometry of the 3D scene view: the free camera, projection of lines, and the grid. No drawing.
#include <array>
#include <functional>
#include <optional>
#include <utility>

#include "maze/core/math3d.hpp"

namespace maze::editor {

// Steps of the gizmos, and whether they are used.
struct SnapSettings3D {
    bool on = true;
    float move = 0.5f;   // metres
    float angle = 15.0f;  // degrees
    float scale = 0.1f;
};

// The camera of the scene view. It turns about a point in front of it, or on the spot. Mouse distances are pixels.
class FreeCamera {
public:
    static constexpr float kFov = 60.0f;

    void set_viewport(Vec2 size) { viewport_ = size; }
    Vec2 viewport() const { return viewport_; }
    View3D view() const;

    Vec3 position() const;
    Vec3 target() const { return target_; }
    float distance() const { return distance_; }
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    Quat rotation() const { return Quat::from_euler({pitch_, yaw_, 0.0f}); }
    Vec3 forward() const { return rotate(rotation(), {0.0f, 0.0f, -1.0f}); }

    void look(Vec2 mouse);   // turns on the spot
    void orbit(Vec2 mouse);  // turns about the target
    void pan(Vec2 mouse);    // what is at the target follows the mouse
    void zoom(float steps);  // towards the target; more than 0 is closer
    // `direction`: x right, y up in the world, z backwards; as the axes of the camera.
    void fly(Vec3 direction, float seconds, bool fast);
    void change_speed(float steps);
    float speed() const { return speed_; }  // metres per second

    void place(Vec3 position, Vec3 target);
    void frame(const Aabb& box);      // shows all of it, from the present direction
    void look_along(Vec3 direction);  // for the axis buttons; the target stays
    void set_orthographic(bool on) { orthographic_ = on; }
    bool orthographic() const { return orthographic_; }

private:
    Vec3 target_;
    float distance_ = 10.0f;
    float yaw_ = 35.0f;
    float pitch_ = -25.0f;
    float speed_ = 6.0f;
    bool orthographic_ = false;
    Vec2 viewport_{1.0f, 1.0f};
};

// Many points and lines for one view. Unlike View3D it cuts lines that go behind the camera.
class Projector {
public:
    explicit Projector(const View3D& view) : matrix_(view.view_projection()), viewport_(view.viewport) {}
    std::optional<Vec2> point(Vec3 world) const;
    std::optional<std::pair<Vec2, Vec2>> line(Vec3 a, Vec3 b) const;

private:
    Vec2 on_screen(Vec4 clip) const;
    Mat4 matrix_;
    Vec2 viewport_;
};

// Metres that are `pixels` long at this place.
float world_size(const View3D& view, Vec3 at, float pixels);

// Rows of a grid through the origin: the ground, or for a straight view from the side the plane that faces it.
struct GridLine {
    Vec3 from;
    Vec3 to;
    float strength = 0.0f;  // 0 to 1; weaker far away
    int axis = -1;          // 0, 1, 2: this line is the x, y or z axis
    bool major = false;     // every tenth
};
void grid_lines(const FreeCamera& camera, const std::function<void(const GridLine&)>& line);

using LineFunction = std::function<void(Vec3 from, Vec3 to)>;
void box_lines(const Pose& pose, const Aabb& box, const LineFunction& line);
// Circle around `center` in the plane of a and b, which have length 1 and a right angle.
void circle_lines(Vec3 center, Vec3 a, Vec3 b, float radius, const LineFunction& line, float degrees = 360.0f);

Vec3 snap(Vec3 value, float step);
// Numbers without the noise of calculations, such as 14.999999: they are written into scene files.
Vec3 tidy(Vec3 value, float step = 1e-4f);

}  // namespace maze::editor

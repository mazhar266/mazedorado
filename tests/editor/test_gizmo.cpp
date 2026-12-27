// The camera of the 3D view and the calculations of the handles.
#include <doctest/doctest.h>

#include "maze/ecs/hierarchy.hpp"
#include "model/gizmo.hpp"

using namespace maze;
using namespace maze::editor;

namespace {

FreeCamera camera_at(Vec3 position, Vec3 target) {
    FreeCamera camera;
    camera.set_viewport({800, 600});
    camera.place(position, target);
    return camera;
}

bool near(Vec3 a, Vec3 b, float limit = 1e-3f) {
    INFO(a.x << ", " << a.y << ", " << a.z << " and " << b.x << ", " << b.y << ", " << b.z);
    const bool same = length(a - b) < limit;
    CHECK(same);
    return same;
}

const SnapSettings3D kFree{false, 0.5f, 15.0f, 0.1f};
const SnapSettings3D kSnap{true, 0.5f, 15.0f, 0.1f};

Vec2 screen(const View3D& view, Vec3 p) { return view.world_to_screen(p).value(); }

// Drags the handle from its grip to where `to` is on the screen.
GizmoChange drag(GizmoMode mode, GizmoHandle handle, const GizmoFrame& frame, const View3D& view, Vec3 way,
                 const SnapSettings3D& snapping) {
    const GizmoShape shape = GizmoShape::make(mode, frame, view);
    const Vec3 grip = shape.grip(handle, view);
    CHECK(gizmo_hit(shape, view, screen(view, grip)) == handle);
    GizmoDrag drag(shape, handle, view, screen(view, grip));
    return drag.update(view, screen(view, grip + way), snapping);
}

}  // namespace

TEST_CASE("the free camera") {
    FreeCamera camera = camera_at({0, 5, 10}, {0, 0, 0});
    near(camera.position(), {0, 5, 10});
    CHECK(length(screen(camera.view(), {0, 0, 0}) - Vec2{400, 300}) < 0.1f);

    camera.look({100, 0});  // turning on the spot
    near(camera.position(), {0, 5, 10});
    CHECK(camera.yaw() < 0.0f);
    camera.place({0, 5, 10}, {0, 0, 0});
    camera.orbit({50, -20});
    near(camera.target(), {0, 0, 0});
    CHECK(length(camera.position()) == doctest::Approx(std::sqrt(125.0f)));

    // What is under the mouse at the target goes along with it.
    camera.place({0, 5, 10}, {0, 0, 0});
    camera.pan({30, 40});
    CHECK(length(screen(camera.view(), {0, 0, 0}) - Vec2{430, 340}) < 0.5f);

    camera.place({0, 5, 10}, {0, 0, 0});
    camera.zoom(3);
    CHECK(camera.distance() < 8.0f);
    camera.zoom(-1e6f);
    CHECK(camera.distance() == doctest::Approx(5000.0f));

    camera.place({0, 0, 10}, {0, 0, 0});
    camera.fly({0, 0, -1}, 1.0f, false);
    near(camera.position(), {0, 0, 10.0f - camera.speed()});

    for (const Vec3 direction : {Vec3{0, -1, 0}, Vec3{1, 0, 0}, Vec3{0, 0, 1}, Vec3{0, 1, 0}}) {
        camera.look_along(direction);
        near(camera.forward(), direction);
    }
    // Both kinds of views show the target with the same size.
    camera.place({3, 4, 5}, {0, 0, 0});
    const float size = length(screen(camera.view(), {0, 0.1f, 0}) - screen(camera.view(), {0, 0, 0}));
    camera.set_orthographic(true);
    CHECK(length(screen(camera.view(), {0, 0.1f, 0}) - screen(camera.view(), {0, 0, 0})) ==
          doctest::Approx(size).epsilon(0.03));
}

TEST_CASE("looking at a box shows all of it") {
    FreeCamera camera = camera_at({5, 5, 5}, {0, 0, 0});
    for (const Vec2 viewport : {Vec2{800, 600}, Vec2{300, 900}}) {
        camera.set_viewport(viewport);
        camera.frame({{10, 0, 10}, {14, 8, 12}});
        for (const Vec3 corner : {Vec3{10, 0, 10}, Vec3{14, 8, 12}, Vec3{10, 8, 12}, Vec3{14, 0, 10}}) {
            const Vec2 p = screen(camera.view(), corner);
            CHECK(Rect{0, 0, viewport.x, viewport.y}.contains(p));
        }
    }
}

TEST_CASE("lines that go behind the camera are cut") {
    const View3D view = camera_at({0, 1, 5}, {0, 1, 0}).view();
    const Projector projector(view);
    CHECK_FALSE(projector.point({0, 1, 6}));
    CHECK_FALSE(projector.line({0, 1, 6}, {1, 1, 7}));
    const auto line = projector.line({0, 0, 0}, {0, 0, 100});
    REQUIRE(line);
    CHECK(length(line->first - screen(view, {0, 0, 0})) < 0.01f);
    CHECK(line->second.y > 600.0f);  // out of the picture at the lower edge
    CHECK(world_size(view, {0, 1, 0}, length(screen(view, {0, 1, 0}) - screen(view, {0, 2, 0}))) ==
          doctest::Approx(1.0f));
}

TEST_CASE("moving along axes and planes") {
    const View3D view = camera_at({4, 5, 8}, {0, 0, 0}).view();
    const GizmoFrame frame{{1, 0.2f, 0}, {}};
    near(drag(GizmoMode::Move, GizmoHandle::X, frame, view, {2.3f, 0, 0}, kFree).move, {2.3f, 0, 0});
    near(drag(GizmoMode::Move, GizmoHandle::Y, frame, view, {0, -1.1f, 0}, kFree).move, {0, -1.1f, 0});
    near(drag(GizmoMode::Move, GizmoHandle::ZX, frame, view, {1.5f, 0, -2}, kFree).move, {1.5f, 0, -2});
    // On the grid of the world: 0.2 + 0.4 becomes 0.5.
    near(drag(GizmoMode::Move, GizmoHandle::Y, frame, view, {0, 0.4f, 0}, kSnap).move, {0, 0.3f, 0});
    near(drag(GizmoMode::Move, GizmoHandle::X, frame, view, {1.2f, 0, 0}, kSnap).move, {1.0f, 0, 0});

    // Along the axes of a turned entity, the way is a multiple of the step.
    const GizmoFrame turned{{0, 0, 0}, Quat::from_euler({0, 90, 0})};  // its x is the world's -z
    near(drag(GizmoMode::Move, GizmoHandle::X, turned, view, {0, 0, -1.3f}, kSnap).move, {0, 0, -1.5f});
}

TEST_CASE("turning") {
    const View3D view = camera_at({4, 5, 8}, {0, 0, 0}).view();
    const GizmoFrame frame{{0, 0, 0}, {}};
    const GizmoShape shape = GizmoShape::make(GizmoMode::Rotate, frame, view);
    for (const auto& [handle, axis] :
         {std::pair{GizmoHandle::X, Vec3{1, 0, 0}}, std::pair{GizmoHandle::Y, Vec3{0, 1, 0}},
          std::pair{GizmoHandle::Z, Vec3{0, 0, 1}}}) {
        const Vec3 grip = shape.grip(handle, view);
        CHECK(gizmo_hit(shape, view, screen(view, grip)) == handle);
        GizmoDrag drag(shape, handle, view, screen(view, grip));
        // In small steps, more than half a turn.
        GizmoChange change;
        for (int degrees = 0; degrees <= 200; degrees += 10)
            change = drag.update(
                view, screen(view, rotate(Quat::from_axis_angle(axis, static_cast<float>(degrees)), grip)), kFree);
        CHECK(change.amount == doctest::Approx(200.0f).epsilon(0.01));
        near(rotate(change.turn, grip), rotate(Quat::from_axis_angle(axis, 200.0f), grip), 0.02f);
        change = drag.update(view, screen(view, rotate(Quat::from_axis_angle(axis, 187.0f), grip)), kSnap);
        CHECK(change.amount == doctest::Approx(180.0f));
    }
    // About a place beside the entity, and the angles are clean numbers.
    GizmoDrag drag(shape, GizmoHandle::Y, view, screen(view, shape.grip(GizmoHandle::Y, view)));
    GizmoChange change;
    change.turn = Quat::from_axis_angle({0, 1, 0}, 45.0f);
    change.amount = 45.0f;
    const Transform turned = drag.apply(change, {{1, 0, 0}, {0, 30, 0}, {2, 2, 2}});
    near(turned.position, {0.7071f, 0, -0.7071f});
    CHECK(turned.rotation == Vec3{0, 75, 0});
    CHECK(turned.scale == Vec3{2, 2, 2});

    // A ring that is seen from its edge can be used too.
    const View3D side = camera_at({0, 0, 8}, {0, 0, 0}).view();
    const GizmoShape flat = GizmoShape::make(GizmoMode::Rotate, frame, side);
    const Vec2 middle{400, 300};
    CHECK(gizmo_hit(flat, side, middle + Vec2{20, 0}) == GizmoHandle::Y);
    GizmoDrag edge(flat, GizmoHandle::Y, side, middle);
    CHECK(edge.update(side, middle + Vec2{10, 0}, kFree).amount > 3.0f);
}

TEST_CASE("scaling") {
    const View3D view = camera_at({4, 5, 8}, {0, 0, 0}).view();
    const GizmoFrame frame{{0, 0, 0}, Quat::from_euler({0, 90, 0})};
    const GizmoShape shape = GizmoShape::make(GizmoMode::Scale, frame, view);
    const Vec3 grip = shape.grip(GizmoHandle::X, view);
    GizmoDrag drag(shape, GizmoHandle::X, view, screen(view, grip));
    near(drag.update(view, screen(view, grip * 2.0f), kFree).scale, {2, 1, 1});
    near(drag.update(view, screen(view, grip * 1.52f), kSnap).scale, {1.5f, 1, 1});
    near(drag.update(view, screen(view, grip * -3.0f), kSnap).scale, {0.1f, 1, 1});  // never 0 or mirrored
    // Another entity of the selection goes along the axis: x of the frame is -z of the world.
    GizmoChange twice;
    twice.scale = {2, 1, 1};
    near(drag.apply(twice, {{1, 0, -3}, {}, {1, 1, 1}}).position, {1, 0, -6});

    CHECK(gizmo_hit(shape, view, screen(view, {0, 0, 0})) == GizmoHandle::All);
    GizmoDrag all(shape, GizmoHandle::All, view, {400, 300});
    const Vec3 larger = all.update(view, {480, 300}, kFree).scale;
    CHECK(larger.x > 1.3f);
    CHECK(larger == Vec3{larger.x, larger.x, larger.x});
}

TEST_CASE("handles keep their size on the screen, and those seen from the end are off") {
    for (const float distance : {2.0f, 50.0f}) {
        const View3D view = camera_at({0, 0, distance}, {0, 0, 0}).view();
        const GizmoShape shape = GizmoShape::make(GizmoMode::Move, {}, view);
        CHECK(length(screen(view, shape.axis_end(0)) - screen(view, {})) ==
              doctest::Approx(kGizmoPixels).epsilon(0.01));
        CHECK_FALSE(shape.axis_visible[2]);
        CHECK(shape.axis_visible[0]);
        CHECK(shape.plane_visible[2]);
        CHECK_FALSE(shape.plane_visible[1]);
        CHECK(gizmo_hit(shape, view, {10, 10}) == GizmoHandle::None);
    }
}

TEST_CASE("the grid is around the camera and goes through the origin") {
    FreeCamera camera = camera_at({2, 6, 8}, {0, 0, 0});
    int axes = 0, count = 0;
    grid_lines(camera, [&](const GridLine& line) {
        ++count;
        if (line.axis >= 0) ++axes;
        CHECK(line.from.y == 0.0f);
        CHECK((line.strength > 0.0f && line.strength <= 1.0f));
    });
    CHECK(axes > 4);
    CHECK(count < 1200);
    camera.set_orthographic(true);
    camera.look_along({0, 0, -1});
    grid_lines(camera, [&](const GridLine& line) { CHECK(line.from.z == 0.0f); });
}

TEST_CASE("clean numbers for files") {
    CHECK(tidy({14.99999f, -0.00001f, 0.30000001f}) == Vec3{15, 0, 0.3f});
    CHECK(tidy({123456.7f, 1.2342f, 0}, 1e-3f) == Vec3{123456.7f, 1.234f, 0});
}

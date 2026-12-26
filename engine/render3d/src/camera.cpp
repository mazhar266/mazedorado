#include "maze/render3d/camera.hpp"

#include "maze/ecs/hierarchy.hpp"
#include "maze/render3d/components.hpp"

namespace maze {

std::optional<View3D> active_camera_view_3d(const Registry& registry, Vec2 viewport, float alpha) {
    Entity best;
    registry.view<Camera3D, Transform>().each([&](Entity e, const Camera3D& camera, const Transform&) {
        if (camera.active && e.index < best.index) best = e;
    });
    if (!best || !(viewport.x > 0.0f && viewport.y > 0.0f)) return std::nullopt;
    const Camera3D& camera = registry.get<Camera3D>(best);
    const Pose pose = interpolated_pose(registry, best, alpha);
    if (camera.projection == Projection::Perspective)
        return View3D::perspective(pose, camera.fov, camera.near_plane, viewport);
    // The limits of single fields cannot say that far must be more than near.
    const float far_plane = std::max(camera.far_plane, camera.near_plane * 1.001f);
    return View3D::orthographic(pose, camera.height, camera.near_plane, far_plane, viewport);
}

}  // namespace maze

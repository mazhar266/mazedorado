#include "maze/render3d/camera.hpp"

#include <algorithm>
#include <cmath>

#include "maze/ecs/hierarchy.hpp"
#include "maze/render3d/components.hpp"

namespace maze {

std::optional<View3D> active_camera_view_3d(const Registry& registry, Vec2 viewport, float alpha, Vec2 least) {
    Entity best;
    registry.view<Camera3D, Transform>().each([&](Entity e, const Camera3D& camera, const Transform&) {
        if (camera.active && e.index < best.index) best = e;
    });
    if (!best || !(viewport.x > 0.0f && viewport.y > 0.0f)) return std::nullopt;
    const Camera3D& camera = registry.get<Camera3D>(best);
    const Pose pose = interpolated_pose(registry, best, alpha);
    const float higher =
        least.x > 0.0f && least.y > 0.0f ? std::max(1.0f, (viewport.y * least.x) / (viewport.x * least.y)) : 1.0f;
    const auto with_lens = [&](View3D view) {
        view.focus_distance = camera.focus_distance;
        view.f_stop = camera.f_stop;
        view.motion_blur = camera.motion_blur;
        return view;
    };
    if (camera.projection == Projection::Perspective) {
        float fov = camera.fov;
        if (higher > 1.0f) {
            constexpr float kMaxFov = 170.0f;  // as in the component; a very narrow window then shows less at the sides
            const float half = std::atan(std::tan(to_radians(fov) * 0.5f) * higher);
            fov = std::max(fov, std::min(to_degrees(half) * 2.0f, kMaxFov));
        }
        return with_lens(View3D::perspective(pose, fov, camera.near_plane, viewport));
    }
    // The limits of single fields cannot say that far must be more than near.
    const float far_plane = std::max(camera.far_plane, camera.near_plane * 1.001f);
    return with_lens(View3D::orthographic(pose, camera.height * higher, camera.near_plane, far_plane, viewport));
}

}  // namespace maze

#pragma once
#include <optional>

#include "maze/core/math3d.hpp"

namespace maze {

class Registry;

// View of the active Camera3D between the last two steps, or nothing without one. `viewport` is in screen units.
// `least` is the screen that is always inside the viewport, see ScreenFit::Expand: `fov` and `height` of the camera are
// for its height. A viewport that is higher in proportion shows more above and below. Empty: they are for the viewport.
std::optional<View3D> active_camera_view_3d(const Registry& registry, Vec2 viewport, float alpha, Vec2 least = {});

}  // namespace maze

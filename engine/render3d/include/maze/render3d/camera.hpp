#pragma once
#include <optional>

#include "maze/core/math3d.hpp"

namespace maze {

class Registry;

// View of the active Camera3D between the last two steps, or nothing without one. `viewport` is in screen units.
std::optional<View3D> active_camera_view_3d(const Registry& registry, Vec2 viewport, float alpha);

}  // namespace maze

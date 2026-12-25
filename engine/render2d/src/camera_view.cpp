#include "affine.hpp"
#include "maze/render2d/renderer.hpp"

namespace maze {

Vec2 CameraView::world_to_screen(Vec2 world) const {
    return turn((world - center) * zoom, sin_cos(-rotation)) + viewport * 0.5f;
}

Vec2 CameraView::screen_to_world(Vec2 screen) const {
    return turn((screen - viewport * 0.5f) / zoom, sin_cos(rotation)) + center;
}

Rect CameraView::visible_bounds() const { return turned_bounds(center, viewport / zoom, {0.5f, 0.5f}, rotation); }

}  // namespace maze

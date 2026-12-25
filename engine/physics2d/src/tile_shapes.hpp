#pragma once
// Turns the solid cells of a grid into few shapes: closed outlines for chains, and rectangles for the inside.
#include <functional>
#include <vector>

#include "maze/core/math.hpp"

namespace maze {

struct TileShapes {
    // Corners only, in cells. Going round with the solid side on the right hand (y down); holes the other way.
    std::vector<std::vector<Vec2>> outlines;
    // Cover every solid cell exactly once, in cells.
    std::vector<Rect> rectangles;
};

TileShapes make_tile_shapes(int width, int height, const std::function<bool(int column, int row)>& solid);

}  // namespace maze

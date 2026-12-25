#include "tile_shapes.hpp"

#include <cstddef>
#include <cstdint>

namespace maze {

namespace {

// Directions of cell borders: right, down, left, up. The next one is a turn to the right.
constexpr int kStepX[4] = {1, 0, -1, 0};
constexpr int kStepY[4] = {0, 1, 0, -1};

}  // namespace

TileShapes make_tile_shapes(int width, int height, const std::function<bool(int, int)>& solid) {
    TileShapes out;
    if (width <= 0 || height <= 0) return out;
    const auto w = static_cast<std::size_t>(width), h = static_cast<std::size_t>(height);
    std::vector<std::uint8_t> cells(w * h);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            cells[static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)] = solid(x, y) ? 1 : 0;
        }
    }
    const auto at = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < width && y < height &&
               cells[static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)] != 0;
    };

    // Borders by their start corner, one bit per direction: each cell adds its open sides.
    const std::size_t stride = w + 1;
    std::vector<std::uint8_t> borders(stride * (h + 1));
    const auto corner = [&](int x, int y) -> std::uint8_t& {
        return borders[static_cast<std::size_t>(y) * stride + static_cast<std::size_t>(x)];
    };
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (!at(x, y)) continue;
            if (!at(x, y - 1)) corner(x, y) |= 1u << 0;
            if (!at(x + 1, y)) corner(x + 1, y) |= 1u << 1;
            if (!at(x, y + 1)) corner(x + 1, y + 1) |= 1u << 2;
            if (!at(x - 1, y)) corner(x, y + 1) |= 1u << 3;
        }
    }
    for (int start_y = 0; start_y <= height; ++start_y) {
        for (int start_x = 0; start_x <= width; ++start_x) {
            // The top left corner of a shape or hole always starts a border to the right or down.
            while (corner(start_x, start_y) != 0) {
                int direction = 0;
                while (!(corner(start_x, start_y) & (1u << direction)))
                    ++direction;
                const int first_direction = direction;
                std::vector<Vec2> points;
                int x = start_x, y = start_y;
                do {
                    corner(x, y) = static_cast<std::uint8_t>(corner(x, y) & ~(1u << direction));
                    x += kStepX[direction];
                    y += kStepY[direction];
                    // Where two cells touch at a corner, turn right: this keeps their outlines apart.
                    int next = -1;
                    for (const int turn : {1, 0, 3}) {
                        const int candidate = (direction + turn) % 4;
                        if (corner(x, y) & (1u << candidate)) {
                            next = candidate;
                            break;
                        }
                    }
                    const bool closed = x == start_x && y == start_y && (next < 0 || next != (direction + 1) % 4);
                    if (closed) next = first_direction;
                    if (next != direction) points.push_back({static_cast<float>(x), static_cast<float>(y)});
                    if (closed) break;
                    direction = next;
                } while (direction >= 0);
                if (points.size() >= 4) out.outlines.push_back(std::move(points));
            }
        }
    }

    // Largest runs to the right, then down.
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (!at(x, y)) continue;
            int right = x + 1;
            while (at(right, y))
                ++right;
            int bottom = y + 1;
            const auto row_is_solid = [&](int row) {
                for (int i = x; i < right; ++i) {
                    if (!at(i, row)) return false;
                }
                return true;
            };
            while (row_is_solid(bottom))
                ++bottom;
            for (int row = y; row < bottom; ++row) {
                for (int i = x; i < right; ++i)
                    cells[static_cast<std::size_t>(row) * w + static_cast<std::size_t>(i)] = 0;
            }
            out.rectangles.push_back({static_cast<float>(x), static_cast<float>(y), static_cast<float>(right - x),
                                      static_cast<float>(bottom - y)});
        }
    }
    return out;
}

}  // namespace maze

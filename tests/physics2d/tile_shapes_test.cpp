#include "tile_shapes.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <random>
#include <string>

using namespace maze;

namespace {

TileShapes shapes(const std::vector<std::string>& rows) {
    return make_tile_shapes(static_cast<int>(rows[0].size()), static_cast<int>(rows.size()), [&](int x, int y) {
        return rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] == '#';
    });
}

// Positive when going round clockwise as seen on the screen.
float area(const std::vector<Vec2>& points) {
    float sum = 0.0f;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Vec2 a = points[i], b = points[(i + 1) % points.size()];
        sum += a.x * b.y - a.y * b.x;
    }
    return sum * 0.5f;
}

}  // namespace

TEST_CASE("tile shapes: outlines have only corners, holes go the other way") {
    CHECK(shapes({"..", ".."}).outlines.empty());
    CHECK(shapes({"..", ".."}).rectangles.empty());
    auto s = shapes({"###", "###"});
    REQUIRE(s.outlines.size() == 1);
    CHECK(s.outlines[0].size() == 4);
    CHECK(area(s.outlines[0]) == 6.0f);
    CHECK(s.rectangles == std::vector<Rect>{{0.0f, 0.0f, 3.0f, 2.0f}});

    s = shapes({"###", "#.#", "###"});
    REQUIRE(s.outlines.size() == 2);
    CHECK(area(s.outlines[0]) == 9.0f);
    CHECK(area(s.outlines[1]) == -1.0f);

    s = shapes({"#.", ".#"});                 // touch at a corner only: two outlines
    REQUIRE(s.outlines.size() == 2);
    CHECK(area(s.outlines[0]) == 1.0f);
    CHECK(area(s.outlines[1]) == 1.0f);
}

TEST_CASE("tile shapes: random maps are covered exactly") {
    std::mt19937 random(7);
    for (int round = 0; round < 200; ++round) {
        const int w = 1 + static_cast<int>(random() % 12), h = 1 + static_cast<int>(random() % 12);
        std::vector<std::string> rows(static_cast<std::size_t>(h), std::string(static_cast<std::size_t>(w), '.'));
        float solid = 0.0f;
        for (std::string& row : rows) {
            for (char& c : row) {
                if (random() % 100 < 55) c = '#', solid += 1.0f;
            }
        }
        const TileShapes s = shapes(rows);
        float outline_area = 0.0f, rectangle_area = 0.0f;
        for (const auto& outline : s.outlines) {
            outline_area += area(outline);
            CHECK(outline.size() % 2 == 0);
            for (std::size_t i = 0; i < outline.size(); ++i) {
                const Vec2 a = outline[i], b = outline[(i + 1) % outline.size()], c = outline[(i + 2) % outline.size()];
                CHECK((a.x == b.x) != (a.y == b.y));          // straight, and never of length zero
                CHECK((a.x == b.x) != (b.x == c.x));          // every point is a corner
            }
        }
        for (const Rect& r : s.rectangles) {
            rectangle_area += r.w * r.h;
            for (int y = static_cast<int>(r.y); y < static_cast<int>(r.y + r.h); ++y) {
                for (int x = static_cast<int>(r.x); x < static_cast<int>(r.x + r.w); ++x) {
                    CHECK(rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] == '#');
                }
            }
        }
        CHECK(outline_area == solid);
        CHECK(rectangle_area == solid);
    }
}

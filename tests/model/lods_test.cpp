// Levels of detail must be good whatever the last digits of the positions are: those differ between processors.
#include <algorithm>
#include <array>
#include <cmath>
#include <random>

#include "mesh_builder.hpp"
#include "support.hpp"

using namespace maze;

namespace {

// A capsule like the built-in one, with positions that are wrong in the last digits.
RawPart rough_capsule(std::uint32_t seed) {
    std::mt19937 random(seed);
    const auto noise = [&] { return (static_cast<float>(random() % 2001) - 1000.0f) * 1e-10f; };
    constexpr int kColumns = 48, kRings = 12;
    RawPart raw;
    raw.has_normals = raw.has_uv[0] = true;
    for (int half = 0; half < 2; ++half) {
        for (int r = 0; r <= kRings; ++r) {
            const float angle = (static_cast<float>(half * kRings + r) / (2 * kRings)) * kPi;
            for (int c = 0; c <= kColumns; ++c) {
                const float turn = static_cast<float>(c % kColumns) / kColumns * 2 * kPi;
                Vertex v;
                v.normal = normalize(
                    Vec3{std::sin(angle) * std::sin(turn), std::cos(angle), std::sin(angle) * std::cos(turn)});
                if (r == 0 && half == 0) v.normal = {0, 1, 0};
                if (r == kRings && half == 1) v.normal = {0, -1, 0};
                v.position = v.normal * 0.5f + Vec3{noise(), (half == 0 ? 0.5f : -0.5f) + noise(), noise()};
                v.uv = {static_cast<float>(c) / kColumns,
                        static_cast<float>(half * (kRings + 1) + r) / (2 * kRings + 1)};
                raw.vertices.push_back(v);
            }
        }
    }
    for (std::uint32_t r = 0; r + 1 < 2 * (kRings + 1); ++r) {
        for (std::uint32_t c = 0; c < kColumns; ++c) {
            const std::uint32_t a = r * (kColumns + 1) + c, b = a + kColumns + 1;
            const std::array<std::uint32_t, 6> square{a, b, a + 1, a + 1, b, b + 1};
            for (std::size_t t = r == 0 ? 3 : 0; t < (r == 2 * kRings ? 3u : 6u); ++t)
                raw.indices.push_back(square[t]);
        }
    }
    return raw;
}

struct Sides {
    double turned = 0, all = 0;  // area
    int empty = 0;
};
Sides sides(const MeshPart& part, const MeshLod& lod) {
    Sides result;
    for (std::size_t i = lod.first_index; i < lod.first_index + lod.index_count; i += 3) {
        const Vertex &a = part.vertices[part.indices[i]], &b = part.vertices[part.indices[i + 1]],
                     &c = part.vertices[part.indices[i + 2]];
        const Vec3 normal = cross(b.position - a.position, c.position - a.position);
        const double area = length(normal);
        result.all += area;
        const double longest = std::max(
            {length(b.position - a.position), length(c.position - a.position), length(c.position - b.position)});
        result.empty += area < 0.9e-5 * longest * longest;
        if (!(dot(normal, a.normal + b.normal + c.normal) > 0)) result.turned += area;
    }
    return result;
}

}  // namespace

TEST_CASE("no level of detail has triangles that are turned over or empty") {
    int levels = 0;
    for (std::uint32_t seed = 0; seed < 300; ++seed) {
        CAPTURE(seed);
        const MeshPart part = build_part(rough_capsule(seed));
        REQUIRE(sides(part, part.lods[0]).turned == 0);
        levels += static_cast<int>(part.lods.size());
        for (std::size_t l = 1; l < part.lods.size(); ++l) {
            CAPTURE(l);
            const Sides s = sides(part, part.lods[l]);
            CHECK(s.turned == 0);
            CHECK(s.empty == 0);
            CHECK(s.all > 0);
        }
    }
    CHECK(levels >= 300 * 5);  // and there are still enough
}

TEST_CASE("a model whose normals point the wrong way still gets levels of detail") {
    RawPart raw = rough_capsule(1);
    for (Vertex& v : raw.vertices)
        v.normal = -v.normal;
    CHECK(build_part(std::move(raw)).lods.size() >= 4);
}

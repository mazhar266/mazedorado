#include "maze/model/shapes.hpp"

#include <cmath>

#include "mesh_builder.hpp"

namespace maze {
namespace {

constexpr int kSegments = 48;  // around the y axis
constexpr int kRings = 12;     // from a pole to the equator

// `right` and `up` as seen from outside.
void add_square(RawPart& raw, Vec3 center, Vec3 right, Vec3 up) {
    const auto first = static_cast<std::uint32_t>(raw.vertices.size());
    for (const Vec2 corner : {Vec2{0, 1}, Vec2{1, 1}, Vec2{1, 0}, Vec2{0, 0}}) {
        Vertex v;
        v.position = center + right * (corner.x - 0.5f) + up * (0.5f - corner.y);
        v.normal = cross(right, up);
        v.uv = v.uv2 = corner;
        raw.vertices.push_back(v);
    }
    for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u})
        raw.indices.push_back(first + i);
}

// One ring of a shape that is round about the y axis.
struct Ring {
    float radius, y;
    Vec2 normal;  // outwards and up
    float v;
};

Vec2 direction(float u) {  // x and z; the middle of the picture is at +z
    const float angle = (u - 0.5f) * 2.0f * kPi;
    return {std::sin(angle), std::cos(angle)};
}

// Rings from top to bottom. The first and the last can be a point.
void add_round(RawPart& raw, const std::vector<Ring>& rings) {
    const auto first = static_cast<std::uint32_t>(raw.vertices.size());
    const auto at = [first](std::size_t ring, int column) {
        return first + static_cast<std::uint32_t>(ring) * (kSegments + 1) + static_cast<std::uint32_t>(column);
    };
    for (const Ring& ring : rings) {
        for (int i = 0; i <= kSegments; ++i) {
            // At a point, each triangle has its own vertex with the middle of its part of the picture.
            const float u = (static_cast<float>(i) + (ring.radius > 0.0f ? 0.0f : 0.5f)) / kSegments;
            // The last column is at the same place as the first, without an error from rounding.
            const Vec2 d = direction(ring.radius > 0.0f && i == kSegments ? 0.0f : u);
            Vertex v;
            v.position = {d.x * ring.radius, ring.y, d.y * ring.radius};
            v.normal = {d.x * ring.normal.x, ring.normal.y, d.y * ring.normal.x};
            v.uv = v.uv2 = {u, ring.v};
            raw.vertices.push_back(v);
        }
    }
    for (std::size_t r = 0; r + 1 < rings.size(); ++r) {
        for (int i = 0; i < kSegments; ++i) {
            const std::uint32_t top_left = at(r, i), top_right = at(r, i + 1);
            const std::uint32_t bottom_left = at(r + 1, i), bottom_right = at(r + 1, i + 1);
            if (rings[r + 1].radius > 0.0f)
                raw.indices.insert(raw.indices.end(),
                                   {bottom_left, bottom_right, rings[r].radius > 0.0f ? top_right : top_left});
            if (rings[r].radius > 0.0f) raw.indices.insert(raw.indices.end(), {bottom_left, top_right, top_left});
        }
    }
}

void add_disc(RawPart& raw, float y, bool up) {
    const auto center = static_cast<std::uint32_t>(raw.vertices.size());
    const float side = up ? 1.0f : -1.0f;
    for (int i = -1; i < kSegments; ++i) {
        const Vec2 d = i < 0 ? Vec2{} : direction(static_cast<float>(i) / kSegments) * 0.5f;
        Vertex v;
        v.position = {d.x, y, d.y};
        v.normal = {0.0f, side, 0.0f};
        v.uv = v.uv2 = {0.5f + d.x, 0.5f + d.y * side};
        raw.vertices.push_back(v);
    }
    for (std::uint32_t i = 0; i < kSegments; ++i) {
        const std::uint32_t a = center + 1 + i, b = center + 1 + (i + 1) % kSegments;
        raw.indices.insert(raw.indices.end(), {center, up ? a : b, up ? b : a});
    }
}

// Two half balls with a radius of 0.5 and `middle` metres between their centres. The picture is stretched evenly.
std::vector<Ring> ball_rings(float middle) {
    std::vector<Ring> rings;
    const float total = kPi * 0.5f + middle;
    for (int half = 0; half < 2; ++half) {
        // Without a part in the middle, both halves share the ring at the equator.
        for (int i = half == 1 && middle == 0.0f ? 1 : 0; i <= kRings; ++i) {
            const int steps = half * kRings + i;
            const float angle = static_cast<float>(steps) / (2 * kRings) * kPi;  // from the top
            const bool pole = steps == 0 || steps == 2 * kRings, equator = steps == kRings;
            const Vec2 normal{pole ? 0.0f : std::sin(angle), equator ? 0.0f : std::cos(angle)};
            const float center = middle * (half == 0 ? 0.5f : -0.5f);
            rings.push_back({normal.x * 0.5f, center + normal.y * 0.5f, normal,
                             (angle * 0.5f + (half == 0 ? 0.0f : middle)) / total});
        }
    }
    return rings;
}

Mesh make_shape(MeshShape shape) {
    RawPart raw;
    raw.has_normals = raw.has_uv[0] = raw.has_uv[1] = true;
    Mesh mesh;
    switch (shape) {
    case MeshShape::Model: return mesh;
    case MeshShape::Box:
        mesh.name = "box";
        add_square(raw, {0, 0, 0.5f}, {1, 0, 0}, {0, 1, 0});
        add_square(raw, {0, 0, -0.5f}, {-1, 0, 0}, {0, 1, 0});
        add_square(raw, {0.5f, 0, 0}, {0, 0, -1}, {0, 1, 0});
        add_square(raw, {-0.5f, 0, 0}, {0, 0, 1}, {0, 1, 0});
        add_square(raw, {0, 0.5f, 0}, {1, 0, 0}, {0, 0, -1});
        add_square(raw, {0, -0.5f, 0}, {1, 0, 0}, {0, 0, 1});
        break;
    case MeshShape::Sphere:
        mesh.name = "sphere";
        add_round(raw, ball_rings(0.0f));
        break;
    case MeshShape::Plane:
        mesh.name = "plane";
        add_square(raw, {}, {1, 0, 0}, {0, 0, -1});
        break;
    case MeshShape::Cylinder:
        mesh.name = "cylinder";
        add_round(raw, {{0.5f, 0.5f, {1, 0}, 0.0f}, {0.5f, -0.5f, {1, 0}, 1.0f}});
        add_disc(raw, 0.5f, true);
        add_disc(raw, -0.5f, false);
        break;
    case MeshShape::Capsule:
        mesh.name = "capsule";
        add_round(raw, ball_rings(1.0f));
        break;
    }
    mesh.parts.push_back(build_part(std::move(raw)));
    mesh.bounds = mesh.parts[0].bounds;
    return mesh;
}

}  // namespace

const Mesh& shape_mesh(MeshShape shape) {
    static const std::array<Mesh, 6> meshes = [] {
        std::array<Mesh, 6> all;
        for (std::size_t i = 0; i < all.size(); ++i)
            all[i] = make_shape(static_cast<MeshShape>(i));
        return all;
    }();
    const auto index = static_cast<std::size_t>(shape);
    return meshes[index < meshes.size() ? index : 0];
}

}  // namespace maze

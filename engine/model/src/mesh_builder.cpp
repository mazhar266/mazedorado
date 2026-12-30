#include "mesh_builder.hpp"

#include <meshoptimizer.h>

#include <algorithm>
#include <cmath>

namespace maze {
namespace {

// Both are compared and copied as bytes.
static_assert(sizeof(Vertex) == 60 && sizeof(VertexSkin) == 24);

constexpr std::size_t kMinLodTriangles = 24;
constexpr float kLodRatio = 0.5f;
constexpr float kWorthIt = 0.85f;     // a level with more triangles than this part of the one before is left out
constexpr float kMaxLodError = 0.1f;  // per level, relative to the size of the part
constexpr float kNormalWeight = 0.5f;  // how much a wrong normal counts compared to a wrong position

Vec4 any_tangent(Vec3 normal) {
    const Vec3 axis = std::abs(normal.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{0, 0, -1};
    const Vec3 t = normalize(cross(axis, normal), {1, 0, 0});
    return {t.x, t.y, t.z, 1.0f};
}

// Every triangle gets vertices of its own.
void split_triangles(RawPart& raw) {
    std::vector<Vertex> vertices(raw.indices.size());
    std::vector<VertexSkin> skin(raw.skin.empty() ? 0 : raw.indices.size());
    for (std::size_t i = 0; i < raw.indices.size(); ++i) {
        vertices[i] = raw.vertices[raw.indices[i]];
        if (!skin.empty()) skin[i] = raw.skin[raw.indices[i]];
        raw.indices[i] = static_cast<std::uint32_t>(i);
    }
    raw.vertices = std::move(vertices);
    raw.skin = std::move(skin);
}

void make_flat_normals(RawPart& raw) {
    split_triangles(raw);
    for (std::size_t i = 0; i + 2 < raw.vertices.size(); i += 3) {
        Vertex* v = &raw.vertices[i];
        const Vec3 normal =
            normalize(cross(v[1].position - v[0].position, v[2].position - v[0].position), {0.0f, 1.0f, 0.0f});
        v[0].normal = v[1].normal = v[2].normal = normal;
    }
}

void make_tangents(RawPart& raw, int uv_set) {
    if (!raw.has_uv[uv_set]) {
        for (Vertex& v : raw.vertices)
            v.tangent = any_tangent(v.normal);
        return;
    }
    const Vertex& first = raw.vertices.front();
    std::vector<Vec4> tangents(raw.indices.size());
    meshopt_generateTangents(&tangents[0].x, raw.indices.data(), raw.indices.size(), &first.position.x,
                             raw.vertices.size(), sizeof(Vertex), &first.normal.x, sizeof(Vertex),
                             uv_set == 0 ? &first.uv.x : &first.uv2.x, sizeof(Vertex), meshopt_TangentCompatible);
    split_triangles(raw);
    for (std::size_t i = 0; i < tangents.size(); ++i) {
        const Vec4 t = tangents[i];
        const bool usable = std::isfinite(t.x + t.y + t.z) && dot(t.xyz(), t.xyz()) > 0.5f;
        // The function expects v to point up. In glTF it points down, which turns the bitangent round.
        raw.vertices[i].tangent =
            usable ? Vec4{t.x, t.y, t.z, t.w > 0.0f ? -1.0f : 1.0f} : any_tangent(raw.vertices[i].normal);
    }
}

void remap(RawPart& raw, const std::vector<unsigned int>& map, std::size_t count) {
    meshopt_remapIndexBuffer(raw.indices.data(), raw.indices.data(), raw.indices.size(), map.data());
    std::vector<Vertex> vertices(count);
    meshopt_remapVertexBuffer(vertices.data(), raw.vertices.data(), raw.vertices.size(), sizeof(Vertex), map.data());
    if (!raw.skin.empty()) {
        std::vector<VertexSkin> skin(count);
        meshopt_remapVertexBuffer(skin.data(), raw.skin.data(), raw.skin.size(), sizeof(VertexSkin), map.data());
        raw.skin = std::move(skin);
    }
    raw.vertices = std::move(vertices);
}

void remove_double_vertices(RawPart& raw) {
    const meshopt_Stream streams[] = {{raw.vertices.data(), sizeof(Vertex), sizeof(Vertex)},
                                      {raw.skin.data(), sizeof(VertexSkin), sizeof(VertexSkin)}};
    std::vector<unsigned int> map(raw.vertices.size());
    const std::size_t count = meshopt_generateVertexRemapMulti(map.data(), raw.indices.data(), raw.indices.size(),
                                                               raw.vertices.size(), streams, raw.skin.empty() ? 1 : 2);
    remap(raw, map, count);
}

// Levels of detail may join vertices with different normals, which costs error, but not different UVs, because the
// picture would jump. Without this, a model with flat shading could not be made simpler at all.
std::vector<unsigned char> uv_seams(const RawPart& raw) {
    const std::size_t count = raw.vertices.size();
    std::vector<unsigned int> first(count);  // the first vertex at the same position
    meshopt_generatePositionRemap(first.data(), &raw.vertices[0].position.x, count, sizeof(Vertex));
    std::vector<unsigned char> flags(count, 0);
    for (std::size_t i = 0; i < count; ++i) {
        const Vertex &a = raw.vertices[i], &b = raw.vertices[first[i]];
        if (!(a.uv == b.uv && a.uv2 == b.uv2)) flags[first[i]] = 1;
    }
    for (std::size_t i = 0; i < count; ++i)
        if (flags[first[i]] != 0) flags[i] = 1;
    for (unsigned char& flag : flags)
        if (flag != 0) flag = meshopt_SimplifyVertex_Protect;
    return flags;
}

// Leaves out triangles without area: they show nothing, and which way they face depends on rounding.
void remove_empty_triangles(const std::vector<Vertex>& vertices, std::vector<std::uint32_t>& indices) {
    std::size_t kept = 0;
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const Vec3 a = vertices[indices[i]].position, b = vertices[indices[i + 1]].position,
                   c = vertices[indices[i + 2]].position;
        const float longest = std::max({dot(b - a, b - a), dot(c - a, c - a), dot(c - b, c - b)});
        if (!(length(cross(b - a, c - a)) > 1e-5f * longest)) continue;
        for (std::size_t k = 0; k < 3; ++k)
            indices[kept + k] = indices[i + k];
        kept += 3;
    }
    indices.resize(kept);
}

// The part of the surface whose triangles face away from the normals of their vertices. When vertices are joined, a
// triangle can turn over; then there is a hole on one side.
double turned_over(const std::vector<Vertex>& vertices, const std::vector<std::uint32_t>& indices) {
    double turned = 0, all = 0;
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const Vertex &a = vertices[indices[i]], &b = vertices[indices[i + 1]], &c = vertices[indices[i + 2]];
        const Vec3 normal = cross(b.position - a.position, c.position - a.position);
        const double area = length(normal);
        all += area;
        if (!(dot(normal, a.normal + b.normal + c.normal) > 0.0f)) turned += area;
    }
    return all > 0 ? turned / all : 0;
}

// Appends the coarser levels to the indices.
std::vector<MeshLod> make_lods(RawPart& raw) {
    const std::vector<Vertex>& vertices = raw.vertices;
    const float weights[3] = {kNormalWeight, kNormalWeight, kNormalWeight};
    const float scale = meshopt_simplifyScale(&vertices[0].position.x, vertices.size(), sizeof(Vertex));
    std::vector<MeshLod> lods{{0, static_cast<std::uint32_t>(raw.indices.size()), 0.0f}};
    if (raw.indices.size() / 3 < kMinLodTriangles * 2) return lods;
    const std::vector<unsigned char> seams = uv_seams(raw);
    // Some models have normals that point anywhere. They are not worse in a level than in the full mesh.
    const double most_turned = turned_over(vertices, raw.indices);
    std::vector<std::uint32_t> level = raw.indices;
    while (lods.size() < kMaxLods) {
        const auto triangles = static_cast<std::size_t>(static_cast<float>(level.size() / 3) * kLodRatio);
        if (triangles < kMinLodTriangles) break;
        // From the level before, which is much faster than from the full mesh. The errors add up at most.
        const auto simplify = [&](float part, float& error) {
            std::vector<std::uint32_t> result(level.size());
            const std::size_t wanted = static_cast<std::size_t>(static_cast<float>(triangles) * part) * 3;
            result.resize(meshopt_simplifyWithAttributes(
                result.data(), level.data(), level.size(), &vertices[0].position.x, vertices.size(), sizeof(Vertex),
                &vertices[0].normal.x, sizeof(Vertex), weights, 3, seams.data(), wanted, kMaxLodError,
                meshopt_SimplifyPrune | meshopt_SimplifyPermissive, &error));
            remove_empty_triangles(vertices, result);
            return result;
        };
        // If triangles turn over, a little more or less can avoid it.
        std::vector<std::uint32_t> next;
        float error = 0.0f;
        bool good = false;
        for (const float part : {1.0f, 1.15f, 0.85f, 1.3f, 0.7f, 1.5f}) {
            next = simplify(part, error);
            good = !next.empty() && static_cast<float>(next.size()) <= static_cast<float>(level.size()) * kWorthIt &&
                   turned_over(vertices, next) <= most_turned;
            if (good) break;
        }
        if (!good) break;  // the next levels would start from this one
        meshopt_optimizeVertexCache(next.data(), next.data(), next.size(), vertices.size());
        lods.push_back({static_cast<std::uint32_t>(raw.indices.size()), static_cast<std::uint32_t>(next.size()),
                        lods.back().error + error * scale});
        raw.indices.insert(raw.indices.end(), next.begin(), next.end());
        level = std::move(next);
    }
    return lods;
}

}  // namespace

MeshPart build_part(RawPart raw, int tangent_uv, bool simplify) {
    MeshPart part;
    if (raw.indices.empty()) {
        part.lods.push_back({});
        return part;
    }
    if (!raw.has_normals) make_flat_normals(raw);
    if (!raw.has_normals || !raw.has_tangents) make_tangents(raw, tangent_uv);
    remove_double_vertices(raw);

    meshopt_optimizeVertexCache(raw.indices.data(), raw.indices.data(), raw.indices.size(), raw.vertices.size());
    if (simplify) {
        part.lods = make_lods(raw);
    } else {
        part.lods = {{0, static_cast<std::uint32_t>(raw.indices.size()), 0.0f}};
    }
    std::vector<unsigned int> order(raw.vertices.size());
    const std::size_t used =
        meshopt_optimizeVertexFetchRemap(order.data(), raw.indices.data(), raw.indices.size(), raw.vertices.size());
    remap(raw, order, used);

    for (std::size_t i = 0; i < raw.vertices.size(); ++i) {
        const Vec3 position = raw.vertices[i].position;
        part.bounds.include(position);
        if (raw.skin.empty()) continue;
        for (std::size_t k = 0; k < 4; ++k) {
            if (!(raw.skin[i].weights[k] > 0.0f)) continue;
            const std::size_t joint = raw.skin[i].joints[k];
            if (joint >= part.joint_bounds.size()) part.joint_bounds.resize(joint + 1);
            part.joint_bounds[joint].include(position);
        }
    }
    part.vertices = std::move(raw.vertices);
    part.skin = std::move(raw.skin);
    part.indices = std::move(raw.indices);
    return part;
}

}  // namespace maze

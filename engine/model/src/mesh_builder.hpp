#pragma once
#include "maze/model/model.hpp"

namespace maze {

// Triangles as they are in a file. All numbers are finite, normals have length 1, and all indices are valid.
struct RawPart {
    std::vector<Vertex> vertices;
    std::vector<VertexSkin> skin;  // empty, or one per vertex
    std::vector<std::uint32_t> indices;
    bool has_normals = false;
    bool has_tangents = false;
    bool has_uv[2] = {false, false};
};

// Makes missing normals (flat) and tangents (from the UV set `tangent_uv`), removes vertices that are there twice, sorts
// for the vertex cache of the graphics card, and with `simplify` makes the levels of detail. The same input gives the
// same output.
MeshPart build_part(RawPart raw, int tangent_uv = 0, bool simplify = true);

}  // namespace maze

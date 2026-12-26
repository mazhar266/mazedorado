#include <cmath>
#include <thread>

#include "support.hpp"

using namespace maze;

TEST_CASE("built-in shapes") {
    struct Expected {
        MeshShape shape;
        Vec3 size;
        double volume;
        double area;
    };
    const double pi = 3.14159265358979;
    for (const Expected& e : {Expected{MeshShape::Box, {1, 1, 1}, 1, 6}, Expected{MeshShape::Plane, {1, 0, 1}, 0, 1},
                              Expected{MeshShape::Sphere, {1, 1, 1}, pi / 6, pi},
                              Expected{MeshShape::Cylinder, {1, 1, 1}, pi / 4, pi * 1.5},
                              Expected{MeshShape::Capsule, {1, 2, 1}, pi / 4 + pi / 6, pi * 2}}) {
        const Mesh& mesh = shape_mesh(e.shape);
        CAPTURE(mesh.name);
        REQUIRE(mesh.parts.size() == 1);
        const MeshPart& part = mesh.parts[0];
        CHECK(near(mesh.bounds.center(), {}, 1e-6f));
        CHECK(near(mesh.bounds.half_size() * 2.0f, e.size, 1e-6f));
        CHECK(&mesh == &shape_mesh(e.shape));

        for (std::size_t l = 0; l < part.lods.size(); ++l) {
            CAPTURE(l);
            double volume = 0, area = 0;
            bool outwards = true;
            const MeshLod& lod = part.lods[l];
            for (std::size_t i = lod.first_index; i < lod.first_index + lod.index_count; i += 3) {
                const Vertex &a = part.vertices[part.indices[i]], &b = part.vertices[part.indices[i + 1]],
                             &c = part.vertices[part.indices[i + 2]];
                const Vec3 normal = cross(b.position - a.position, c.position - a.position);
                volume += dot(a.position, normal) / 6;
                area += length(normal) / 2;
                outwards = outwards && dot(normal, a.normal + b.normal + c.normal) > 0;
            }
            CHECK(outwards);
            const double loss = l == 0 ? 0.01 : 0.35;
            CHECK(volume == doctest::Approx(e.volume).epsilon(loss));
            CHECK(area == doctest::Approx(e.area).epsilon(loss));
        }

        bool good = true;
        for (const Vertex& v : part.vertices) {
            good = good && std::abs(length(v.normal) - 1) < 1e-4f && std::abs(length(v.tangent.xyz()) - 1) < 1e-4f &&
                   std::abs(dot(v.normal, v.tangent.xyz())) < 0.1f && v.uv.x >= 0 && v.uv.x <= 1 && v.uv.y >= 0 &&
                   v.uv.y <= 1;
            // Not mirrored; and on the sides, the top of the picture is up.
            good = good && v.tangent.w == 1.0f;
            const bool side = std::abs(v.normal.y) < 0.5f;
            good = good && (!side || (cross(v.normal, v.tangent.xyz()) * v.tangent.w).y > 0.8f);
        }
        CHECK(good);
    }
    CHECK(shape_mesh(MeshShape::Sphere).parts[0].lods.size() >= 4);
    CHECK(shape_mesh(MeshShape::Model).parts.empty());
}

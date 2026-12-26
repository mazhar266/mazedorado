#pragma once
// Turns Collider3D into Jolt's shapes.
#include "jolt.hpp"
// First Jolt.h.
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/physics3d/components.hpp"

namespace maze {

class AssetManager;
struct Geometry;

// Jolt works best with things of 0.1 to 10 metres, and gives nonsense or stops debug builds far beyond that.
constexpr float kSmallest = 0.005f;     // half the size of a collider
constexpr float kLargest = 10'000.0f;   // half the size and offset of a collider
constexpr float kDensest = 1.0e6f;

// One collider in the space of its body, with the scale of its entity applied.
struct Form {
    JPH::RefConst<JPH::Shape> shape;      // empty: no collider
    JPH::Vec3 position = JPH::Vec3::sZero();
    JPH::Quat rotation = JPH::Quat::sIdentity();
    bool limited = false;                 // it was too large
};

// Principal moments, which Jolt would work out with less precision.
struct BodyMass {
    float mass = 0.0f;
    JPH::Vec3 inverse_inertia = JPH::Vec3::sZero();
    JPH::Quat inertia_rotation = JPH::Quat::sIdentity();
};

class ShapeMaker {
public:
    explicit ShapeMaker(AssetManager& assets) : assets_(assets) {}

    // `place`: of the entity relative to the body, with its scale. With `solid`, a mesh becomes its convex hull.
    // Warnings go to the log once for each model.
    Form make(const Collider3D& collider, const Pose& place, bool solid);
    // Changes when the model of the collider was loaded or replaced; 0 for shapes without model.
    std::uint32_t version(const Collider3D& collider);
    void clear() { cache_.clear(); }

private:
    using Key = std::tuple<std::uint32_t, std::string, bool, float>;  // index of the model's ID, node, convex, density
    struct Entry {
        std::uint32_t version = 0;
        JPH::RefConst<JPH::Shape> shape;  // without scale; empty: it failed
    };
    JPH::RefConst<JPH::Shape> from_model(const Collider3D& collider, bool convex);

    AssetManager& assets_;
    std::map<Key, Entry> cache_;
};

// All in one, relative to the body. No forms: a shape that touches nothing, with this centre of mass.
JPH::RefConst<JPH::Shape> join(const std::vector<Form>& forms, JPH::Vec3Arg empty_center);

// Of the forms together, about the centre of mass of `body_shape`. `mass` 0: from their densities.
BodyMass mass_of(const std::vector<Form>& forms, JPH::Vec3Arg center, float mass);
JPH::Vec3 center_of_mass(const std::vector<Form>& forms);

float usable_density(float density);

// A model without its materials: what colliders need of it. All parts of all meshes at and below `node`, in the rest
// pose. In model_geometry.cpp, the only file that knows the module `model`.
struct Geometry {
    std::vector<Vec3> points;
    std::vector<std::uint32_t> indices;  // triangles, front side counter-clockwise
    std::uint32_t version = 0;
    bool node_missing = false;
};
bool load_geometry(AssetManager& assets, AssetId model, std::string_view node, Geometry& out);  // false: not loaded
std::uint32_t geometry_version(AssetManager& assets, AssetId model);  // 0: not loaded

}  // namespace maze

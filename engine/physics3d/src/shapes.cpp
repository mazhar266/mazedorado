#include "shapes.hpp"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/EmptyShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

#include "maze/core/log.hpp"

namespace maze {
namespace {

// Rounded edges make contacts more stable, but must not be larger than the shape.
float edge_radius(float smallest_half) { return std::min(JPH::cDefaultConvexRadius, smallest_half * 0.5f); }

JPH::RefConst<JPH::Shape> with_density(JPH::ConvexShape* shape, float density) {
    shape->SetDensity(density);
    return shape;
}

float extent(JPH::Vec3Arg half) { return std::max({half.GetX(), half.GetY(), half.GetZ()}); }

}  // namespace

float usable_density(float density) {
    // Not 0, because Jolt needs a mass to find the centre of a body.
    return std::isfinite(density) ? std::clamp(density, 1.0e-3f, kDensest) : 1000.0f;
}

std::uint32_t ShapeMaker::version(const Collider3D& c) {
    if (c.shape != ColliderShape3D::Convex && c.shape != ColliderShape3D::Mesh) return 0;
    return c.model.empty() ? 0 : geometry_version(assets_, c.model);
}

JPH::RefConst<JPH::Shape> ShapeMaker::from_model(const Collider3D& c, bool convex) {
    if (c.model.empty()) return nullptr;
    const std::uint32_t version = geometry_version(assets_, c.model);
    if (version == 0) return nullptr;
    const float density = convex ? usable_density(c.density) : 0.0f;
    Entry& entry = cache_[Key{c.model.index(), c.node, convex, density}];
    if (entry.version == version) return entry.shape;
    entry = {version, nullptr};

    Geometry geometry;
    if (!load_geometry(assets_, c.model, c.node, geometry)) return nullptr;
    const auto warn = [&](std::string_view what) {
        log::warn("physics: collider of model '{}', node '{}': {}", c.model.str(), c.node, what);
    };
    if (geometry.node_missing) {
        warn("the model has no such node");
        return nullptr;
    }
    const bool good = std::all_of(geometry.points.begin(), geometry.points.end(), [](Vec3 p) {
        return finite(p) && std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z)}) <= 2.0f * kLargest;
    });
    if (geometry.points.empty() || !good) {
        warn(good ? "it has no triangles" : "it is too large");
        return nullptr;
    }
    JPH::Shape::ShapeResult result;
    if (convex) {
        JPH::Array<JPH::Vec3> points;
        points.reserve(geometry.points.size());
        for (const Vec3 p : geometry.points)
            points.push_back(to_jolt(p));
        JPH::AABox box;
        for (const JPH::Vec3& p : points)
            box.Encapsulate(p);
        const JPH::Vec3 half = box.GetExtent();
        JPH::ConvexHullShapeSettings settings(points, edge_radius(half.ReduceMin()));
        settings.SetDensity(density);
        // Points of one mesh are never exactly on the hull; for small models the usual millimetre is too much.
        settings.mHullTolerance = std::clamp(extent(half) * 1.0e-3f, 1.0e-5f, 1.0f);
        if (half.ReduceMin() >= settings.mHullTolerance) result = settings.Create();
        if (!result.IsValid()) {
            // Flat, or too few points: the box around it.
            const JPH::Vec3 thick = JPH::Vec3::sMax(half, JPH::Vec3::sReplicate(kSmallest));
            const auto box_shape = with_density(new JPH::BoxShape(thick, edge_radius(thick.ReduceMin())), density);
            result = JPH::RotatedTranslatedShapeSettings(box.GetCenter(), JPH::Quat::sIdentity(), box_shape).Create();
        }
    } else {
        JPH::VertexList points;
        points.reserve(geometry.points.size());
        for (const Vec3 p : geometry.points)
            points.push_back({p.x, p.y, p.z});
        JPH::IndexedTriangleList triangles;
        triangles.reserve(geometry.indices.size() / 3);
        const std::size_t count = geometry.points.size();
        for (std::size_t i = 0; i + 2 < geometry.indices.size(); i += 3) {
            const std::uint32_t a = geometry.indices[i], b = geometry.indices[i + 1], d = geometry.indices[i + 2];
            if (a < count && b < count && d < count) triangles.push_back({a, b, d, 0});
        }
        JPH::MeshShapeSettings settings(std::move(points), std::move(triangles));  // drops triangles without area
        if (!settings.mIndexedTriangles.empty()) result = settings.Create();
    }
    if (!result.IsValid()) {
        warn(result.HasError() ? std::string_view(result.GetError().c_str()) : "it has no triangles");
        return nullptr;
    }
    entry.shape = result.Get();
    return entry.shape;
}

Form ShapeMaker::make(const Collider3D& c, const Pose& place, bool solid) {
    Form form;
    if (!finite(place.position) || !finite(place.scale) || !finite(c.size) || !finite(c.offset)) return form;
    const auto limited = [&](Vec3 v, float most) {
        const Vec3 r = limit(v, most);
        form.limited |= !(r == v);
        return r;
    };
    const Vec3 offset = limited(place.scale * c.offset, kLargest);
    form.rotation = to_jolt(place.rotation);
    form.position = to_jolt(limited(place.position + rotate(place.rotation, offset), 2.0f * kLargest));

    if (c.shape == ColliderShape3D::Convex || c.shape == ColliderShape3D::Mesh) {
        const Vec3 s = place.scale;
        if (s.x == 0.0f || s.y == 0.0f || s.z == 0.0f) return form;
        const JPH::RefConst<JPH::Shape> shape = from_model(c, solid || c.shape == ColliderShape3D::Convex);
        if (!shape) return form;
        if (s == Vec3{1.0f, 1.0f, 1.0f}) {
            form.shape = shape;
            return form;
        }
        // Keep the scale away from sizes that Jolt cannot use.
        const JPH::Vec3 half = JPH::Vec3::sMax(shape->GetLocalBounds().GetExtent(), JPH::Vec3::sReplicate(1.0e-6f));
        Vec3 scale;
        const auto fit = [&](float v, float size) {
            const float most = std::max(kLargest / size, 1.0e-4f);
            const float least = std::min(kSmallest / size, 1.0f);
            const float r = std::copysign(std::clamp(std::abs(v), std::min(least, most), most), v);
            form.limited |= std::abs(v) > most;
            return r;
        };
        scale = {fit(s.x, half.GetX()), fit(s.y, half.GetY()), fit(s.z, half.GetZ())};
        form.shape = new JPH::ScaledShape(shape, shape->MakeScaleValid(to_jolt(scale)));
        return form;
    }

    const Vec3 full{std::abs(c.size.x * place.scale.x), std::abs(c.size.y * place.scale.y),
                    std::abs(c.size.z * place.scale.z)};
    if (!(full.x > 0.0f)) return form;
    if (c.shape != ColliderShape3D::Sphere && !(full.y > 0.0f)) return form;
    if (c.shape == ColliderShape3D::Box && !(full.z > 0.0f)) return form;
    const Vec3 size = c.shape == ColliderShape3D::Box      ? full
                      : c.shape == ColliderShape3D::Sphere ? Vec3{full.x, 0.0f, 0.0f}
                                                           : Vec3{full.x, full.y, 0.0f};
    Vec3 half = limited(size * 0.5f, kLargest);
    half = {std::max(half.x, kSmallest), std::max(half.y, kSmallest), std::max(half.z, kSmallest)};
    const float density = usable_density(c.density);
    switch (c.shape) {
    case ColliderShape3D::Box:
        form.shape =
            with_density(new JPH::BoxShape(to_jolt(half), edge_radius(std::min({half.x, half.y, half.z}))), density);
        break;
    case ColliderShape3D::Sphere: form.shape = with_density(new JPH::SphereShape(half.x), density); break;
    case ColliderShape3D::Capsule: {
        const float radius = std::min(half.x, half.y), straight = half.y - radius;
        form.shape = straight < kSmallest ? with_density(new JPH::SphereShape(radius), density)
                                          : with_density(new JPH::CapsuleShape(straight, radius), density);
        break;
    }
    case ColliderShape3D::Cylinder:
        form.shape =
            with_density(new JPH::CylinderShape(half.y, half.x, edge_radius(std::min(half.x, half.y))), density);
        break;
    case ColliderShape3D::Convex:
    case ColliderShape3D::Mesh: break;
    }
    return form;
}

JPH::RefConst<JPH::Shape> join(const std::vector<Form>& forms, JPH::Vec3Arg empty_center) {
    if (forms.empty()) return new JPH::EmptyShape(empty_center);
    if (forms.size() == 1) {
        const Form& f = forms.front();
        if (f.position == JPH::Vec3::sZero() && f.rotation == JPH::Quat::sIdentity()) return f.shape;
        return new JPH::RotatedTranslatedShape(f.position, f.rotation, f.shape);
    }
    JPH::StaticCompoundShapeSettings settings;
    for (const Form& f : forms)
        settings.AddShape(f.position, f.rotation, f.shape);
    const JPH::Shape::ShapeResult result = settings.Create();
    if (result.IsValid()) return result.Get();
    log::error("physics: a body could not be made of its colliders: {}", result.GetError().c_str());
    return nullptr;
}

JPH::Vec3 center_of_mass(const std::vector<Form>& forms) {
    double sum[3] = {0.0, 0.0, 0.0}, mass = 0.0;
    for (const Form& f : forms) {
        if (f.shape->MustBeStatic()) continue;
        const double m = static_cast<double>(f.shape->GetMassProperties().mMass);
        const JPH::Vec3 c = f.position + f.rotation * f.shape->GetCenterOfMass();
        for (int i = 0; i < 3; ++i)
            sum[i] += m * static_cast<double>(c[static_cast<JPH::uint>(i)]);
        mass += m;
    }
    if (!(mass > 0.0)) return JPH::Vec3::sZero();
    return {static_cast<float>(sum[0] / mass), static_cast<float>(sum[1] / mass), static_cast<float>(sum[2] / mass)};
}

namespace {

using Matrix = std::array<std::array<double, 3>, 3>;

// Jacobi's method. `a` becomes diagonal, the columns of `v` are the axes.
void find_axes(Matrix& a, Matrix& v) {
    v = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    for (int round = 0; round < 32; ++round) {
        const double off = std::abs(a[0][1]) + std::abs(a[0][2]) + std::abs(a[1][2]);
        if (!(off > 1.0e-14 * (std::abs(a[0][0]) + std::abs(a[1][1]) + std::abs(a[2][2])))) return;
        for (std::size_t p = 0; p < 2; ++p) {
            for (std::size_t q = p + 1; q < 3; ++q) {
                if (a[p][q] == 0.0) continue;
                const double theta = (a[q][q] - a[p][p]) / (2.0 * a[p][q]);
                const double t = (theta >= 0.0 ? 1.0 : -1.0) / (std::abs(theta) + std::sqrt(theta * theta + 1.0));
                const double c = 1.0 / std::sqrt(t * t + 1.0), s = t * c;
                for (std::size_t k = 0; k < 3; ++k) {
                    const double x = a[k][p], y = a[k][q];
                    a[k][p] = c * x - s * y;
                    a[k][q] = s * x + c * y;
                }
                for (std::size_t k = 0; k < 3; ++k) {
                    const double x = a[p][k], y = a[q][k];
                    a[p][k] = c * x - s * y;
                    a[q][k] = s * x + c * y;
                }
                for (std::size_t k = 0; k < 3; ++k) {
                    const double x = v[k][p], y = v[k][q];
                    v[k][p] = c * x - s * y;
                    v[k][q] = s * x + c * y;
                }
            }
        }
    }
}

}  // namespace

BodyMass mass_of(const std::vector<Form>& forms, JPH::Vec3Arg center, float wanted) {
    Matrix inertia{};
    double mass = 0.0;
    for (const Form& f : forms) {
        if (f.shape->MustBeStatic()) continue;
        const JPH::MassProperties part = f.shape->GetMassProperties();  // about its own centre of mass
        const JPH::Mat44 r = JPH::Mat44::sRotation(f.rotation);
        const JPH::Mat44 turned = r.Multiply3x3(part.mInertia).Multiply3x3RightTransposed(r);
        const JPH::Vec3 d = f.position + f.rotation * f.shape->GetCenterOfMass() - center;
        const double m = static_cast<double>(part.mMass);
        const double at[3] = {static_cast<double>(d.GetX()), static_cast<double>(d.GetY()),
                              static_cast<double>(d.GetZ())};
        const double square = at[0] * at[0] + at[1] * at[1] + at[2] * at[2];
        for (std::size_t i = 0; i < 3; ++i) {
            for (std::size_t j = 0; j < 3; ++j) {
                const double own = static_cast<double>(turned(static_cast<JPH::uint>(i), static_cast<JPH::uint>(j)));
                inertia[i][j] += own + m * ((i == j ? square : 0.0) - at[i] * at[j]);
            }
        }
        mass += m;
    }
    BodyMass out;
    if (!(mass > 0.0) || !std::isfinite(mass)) {
        out.mass = wanted > 0.0f ? wanted : 1.0f;
        out.inverse_inertia = JPH::Vec3::sReplicate(2.5f / out.mass);  // a sphere with a radius of 1 metre
        return out;
    }
    const double total = std::clamp(wanted > 0.0f ? static_cast<double>(wanted) : mass, 1.0e-3, 1.0e12);
    for (std::size_t i = 0; i < 3; ++i) {
        for (std::size_t j = i; j < 3; ++j)
            inertia[i][j] = inertia[j][i] = 0.5 * (inertia[i][j] + inertia[j][i]) * (total / mass);
    }
    Matrix axes{};
    find_axes(inertia, axes);
    out.mass = static_cast<float>(total);
    const auto axis = [&](std::size_t i) {
        return JPH::Vec3(static_cast<float>(axes[0][i]), static_cast<float>(axes[1][i]),
                         static_cast<float>(axes[2][i]));
    };
    const JPH::Vec3 x = axis(0).Normalized(), y = axis(1).Normalized();
    out.inertia_rotation =
        JPH::Mat44(JPH::Vec4(x, 0), JPH::Vec4(y, 0), JPH::Vec4(x.Cross(y).Normalized(), 0), JPH::Vec4(0, 0, 0, 1))
            .GetQuaternion()
            .Normalized();
    // At least that of a ball of the smallest size.
    const double least = 0.4 * total * static_cast<double>(kSmallest) * static_cast<double>(kSmallest);
    for (std::size_t i = 0; i < 3; ++i) {
        const double value = std::isfinite(inertia[i][i]) ? std::max(inertia[i][i], least) : total;
        out.inverse_inertia.SetComponent(static_cast<JPH::uint>(i), static_cast<float>(1.0 / value));
    }
    return out;
}

}  // namespace maze

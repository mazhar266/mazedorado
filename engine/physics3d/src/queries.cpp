// Rays, overlaps and debug lines. They see the bodies as they were after the last step.
#include <algorithm>
#include <cmath>

#include "world.hpp"
// After world.hpp, which includes Jolt.h.
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>

#include "maze/core/log.hpp"

namespace maze {

void PhysicsWorld3D::Impl::warn_bad_query() const {
    if (!warned_query) log::warn("physics: a raycast or overlap test has a value that is not a number");
    warned_query = true;
}

bool PhysicsWorld3D::Impl::alive(Entity e) const {
    return !registry.destroy_queued(e) && (registry.has<Collider3D>(e) || registry.has<CharacterController3D>(e));
}

std::optional<PhysicsWorld3D::Impl::Found> PhysicsWorld3D::Impl::visible(const JPH::Body& body,
                                                                         const JPH::SubShapeID& id, std::uint64_t mask,
                                                                         const QueryFilter3D& filter) const {
    const Owner& owner = *owner_of(body);
    Found found{owner.entity, nullptr};
    std::uint64_t in = 0;
    switch (owner.kind) {
    case Owner::Kind::Sensor:
        if (!filter.sensors) return std::nullopt;
        in = static_cast<const SensorRecord&>(owner).layers.in;
        break;
    case Owner::Kind::Character: in = static_cast<const CharacterRecord&>(owner).layers.in; break;
    case Owner::Kind::Body:
        found.solid = solid_of(static_cast<const BodyRecord&>(owner), id);
        if (!found.solid) return std::nullopt;
        found.entity = found.solid->entity;
        in = found.solid->layers.in;
        break;
    }
    if ((in & mask) == 0 || (filter.ignore && found.entity == filter.ignore) || !alive(found.entity))
        return std::nullopt;
    return found;
}

namespace {

// The part of a way that is inside the world, so that Jolt gets no huge numbers.
struct Way {
    Vec3 from, to;
    float skipped = 0.0f;  // length before `from`
};
std::optional<Way> cut(Vec3 from, Vec3 to) {
    const double edge = static_cast<double>(kQueryEdge);
    const double start[3] = {from.x, from.y, from.z};
    const double way[3] = {static_cast<double>(to.x) - start[0], static_cast<double>(to.y) - start[1],
                           static_cast<double>(to.z) - start[2]};
    double enter = 0.0, leave = 1.0;
    int enter_axis = 0, leave_axis = 0;
    for (int i = 0; i < 3; ++i) {
        if (way[i] == 0.0) {
            if (std::abs(start[i]) > edge) return std::nullopt;
            continue;
        }
        const double side = way[i] > 0.0 ? edge : -edge;
        const double a = (-side - start[i]) / way[i], b = (side - start[i]) / way[i];
        if (a > enter) enter = a, enter_axis = i;
        if (b < leave) leave = b, leave_axis = i;
    }
    if (enter > leave) return std::nullopt;
    // On the axis that was cut the place is known exactly.
    const auto at = [&](double t, int axis, double sign) {
        double p[3] = {start[0] + way[0] * t, start[1] + way[1] * t, start[2] + way[2] * t};
        p[axis] = way[axis] > 0.0 ? sign * edge : -sign * edge;
        for (double& v : p)
            v = std::clamp(v, -edge, edge);
        return Vec3{static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])};
    };
    Way out{from, to, 0.0f};
    if (enter > 0.0) {
        out.from = at(enter, enter_axis, -1.0);
        out.skipped = static_cast<float>(std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]) * enter);
    }
    if (leave < 1.0) out.to = at(leave, leave_axis, 1.0);
    return out;
}

// The closest hit that the filter accepts; at the same distance the lower entity.
template <class Collector> class Closest final : public Collector {
public:
    using Hit = typename Collector::ResultType;
    using Found = PhysicsWorld3D::Impl::Found;
    Closest(const PhysicsWorld3D::Impl& world, const QueryFilter3D& filter, JPH::BodyID Hit::*body)
        : world_(world), filter_(filter), mask_(world.layers.mask_of(filter.layers)), body_(body) {}
    void AddHit(const Hit& hit) override {
        const float order = hit.GetEarlyOutFraction();
        if (found && order > found_order_) return;
        const JPH::Body* body = world_.body_of(hit.*body_);
        if (!body) return;
        const std::optional<Found> now = world_.visible(*body, hit.mSubShapeID2, mask_, filter_);
        if (!now || (found && order == found_order_ && !before(now->entity, found->entity))) return;
        found = now;
        best = hit;
        found_order_ = order;
        this->UpdateEarlyOutFraction(order);
    }

    std::optional<Found> found;
    Hit best;

private:
    const PhysicsWorld3D::Impl& world_;
    const QueryFilter3D& filter_;
    std::uint64_t mask_;
    JPH::BodyID Hit::*body_;
    float found_order_ = 0.0f;
};

}  // namespace

std::optional<RayHit3D> PhysicsWorld3D::raycast(Vec3 from, Vec3 to, const QueryFilter3D& filter) const {
    if (!finite(from) || !finite(to)) {
        impl_->warn_bad_query();
        return std::nullopt;
    }
    const std::optional<Way> way = cut(from, to);
    if (!way) return std::nullopt;
    const Vec3 inside = way->to - way->from;
    const float n = length(inside);
    if (!(n > 1.0e-6f)) return std::nullopt;
    const JPH::RRayCast ray(to_jolt(way->from), to_jolt(inside));
    JPH::RayCastSettings settings;
    settings.mTreatConvexAsSolid = false;
    settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
    Closest<JPH::CastRayCollector> closest(*impl_, filter, &JPH::RayCastResult::mBodyID);
    impl_->system->GetNarrowPhaseQueryNoLock().CastRay(ray, settings, closest);
    if (!closest.found) return std::nullopt;
    RayHit3D hit;
    hit.entity = closest.found->entity;
    const JPH::Vec3 point = ray.GetPointOnRay(closest.best.mFraction);
    JPH::Vec3 normal =
        impl_->body_of(closest.best.mBodyID)->GetWorldSpaceSurfaceNormal(closest.best.mSubShapeID2, point);
    if (normal.Dot(ray.mDirection) > 0.0f) normal = -normal;  // the back of a triangle
    hit.point = from_jolt(point);
    hit.normal = from_jolt(normal);
    hit.distance = way->skipped + closest.best.mFraction * n;
    return hit;
}

std::optional<RayHit3D> PhysicsWorld3D::sphere_cast(Vec3 from, Vec3 to, float radius,
                                                    const QueryFilter3D& filter) const {
    if (!finite(from) || !finite(to) || !std::isfinite(radius)) {
        impl_->warn_bad_query();
        return std::nullopt;
    }
    const std::optional<Way> way = cut(from, to);
    if (!way) return std::nullopt;
    const Vec3 inside = way->to - way->from;
    const float n = length(inside);
    JPH::SphereShape sphere(std::clamp(std::abs(radius), 1.0e-4f, kLargest));
    sphere.SetEmbedded();
    const JPH::RShapeCast cast(&sphere, JPH::Vec3::sOne(), JPH::Mat44::sTranslation(to_jolt(way->from)),
                               to_jolt(inside));
    JPH::ShapeCastSettings settings;
    settings.SetBackFaceMode(JPH::EBackFaceMode::CollideWithBackFaces);
    settings.mReturnDeepestPoint = true;
    Closest<JPH::CastShapeCollector> closest(*impl_, filter, &JPH::ShapeCastResult::mBodyID2);
    impl_->system->GetNarrowPhaseQueryNoLock().CastShape(cast, settings, to_jolt(way->from), closest);
    if (!closest.found) return std::nullopt;
    RayHit3D hit;
    hit.entity = closest.found->entity;
    hit.point = way->from + from_jolt(closest.best.mContactPointOn2);
    hit.normal = from_jolt((-closest.best.mPenetrationAxis).NormalizedOr(JPH::Vec3::sAxisY()));
    hit.distance = way->skipped + closest.best.mFraction * n;
    return hit;
}

std::vector<Entity> PhysicsWorld3D::Impl::overlap(const JPH::Shape& shape, JPH::Vec3Arg position, JPH::QuatArg rotation,
                                                  const QueryFilter3D& filter) const {
    const std::uint64_t mask = layers.mask_of(filter.layers);
    const JPH::Mat44 at = JPH::Mat44::sRotationTranslation(rotation, position);
    JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> near;
    system->GetBroadPhaseQuery().CollideAABox(shape.GetWorldSpaceBounds(at, JPH::Vec3::sOne()), near);
    std::vector<Entity> out;
    const auto test = [&](Entity e, std::uint64_t in, const JPH::Shape& other, JPH::Vec3Arg p, JPH::QuatArg q) {
        if ((in & mask) == 0 || (filter.ignore && e == filter.ignore) || !alive(e)) return;
        JPH::CollideShapeSettings settings;
        settings.mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces;
        JPH::AnyHitCollisionCollector<JPH::CollideShapeCollector> hit;
        const JPH::Mat44 there = JPH::Mat44::sRotationTranslation(q, p + q * other.GetCenterOfMass());
        JPH::CollisionDispatch::sCollideShapeVsShape(&shape, &other, JPH::Vec3::sOne(), JPH::Vec3::sOne(), at, there,
                                                     {}, {}, settings, hit);
        if (hit.HadHit()) out.push_back(e);
    };
    for (const JPH::BodyID& id : near.mHits) {
        const JPH::Body* body = body_of(id);
        if (!body) continue;
        const Owner& owner = *owner_of(*body);
        const JPH::Vec3 p = body->GetPosition();
        const JPH::Quat q = body->GetRotation();
        if (owner.kind == Owner::Kind::Body) {
            for (const Solid& solid : static_cast<const BodyRecord&>(owner).solids) {
                test(solid.entity, solid.layers.in, *solid.form.shape, p + q * solid.form.position,
                     (q * solid.form.rotation).Normalized());
            }
        } else if (owner.kind == Owner::Kind::Character) {
            test(owner.entity, static_cast<const CharacterRecord&>(owner).layers.in, *body->GetShape(), p, q);
        } else if (filter.sensors) {
            test(owner.entity, static_cast<const SensorRecord&>(owner).layers.in, *body->GetShape(), p, q);
        }
    }
    std::sort(out.begin(), out.end(), [](Entity a, Entity b) { return before(a, b); });
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

// Neighbours that only touch the edge do not count.
constexpr float kEdge = 0.001f;

std::vector<Entity> PhysicsWorld3D::overlap_box(Vec3 center, Vec3 size, Vec3 rotation,
                                                const QueryFilter3D& filter) const {
    if (!finite(center) || !finite(size) || !finite(rotation)) {
        impl_->warn_bad_query();
        return {};
    }
    if (!(limit(center, 1.0e6f) == center)) return {};  // far outside the world
    const auto half = [](float full) { return std::clamp(std::abs(full) * 0.5f - kEdge, 1.0e-4f, 1.0e6f); };
    JPH::BoxShape box({half(size.x), half(size.y), half(size.z)}, 0.0f);
    box.SetEmbedded();
    const Quat q = exact_pose({{}, rotation, {1.0f, 1.0f, 1.0f}}).rotation;
    return impl_->overlap(box, to_jolt(center), to_jolt(q), filter);
}

std::vector<Entity> PhysicsWorld3D::overlap_sphere(Vec3 center, float radius, const QueryFilter3D& filter) const {
    if (!finite(center) || !std::isfinite(radius)) {
        impl_->warn_bad_query();
        return {};
    }
    if (!(limit(center, 1.0e6f) == center)) return {};
    JPH::SphereShape sphere(std::clamp(std::abs(radius) - kEdge, 1.0e-4f, 2.0e6f));
    sphere.SetEmbedded();
    return impl_->overlap(sphere, to_jolt(center), JPH::Quat::sIdentity(), filter);
}

// --- Debug lines ---------------------------------------------------------------

namespace {

class Pen {
public:
    Pen(const std::function<void(Vec3, Vec3, Color)>& line, Color color) : line_(line), color_(color) {}

    void shape(const JPH::Shape& s, JPH::Mat44Arg center) const {
        switch (s.GetSubType()) {
        case JPH::EShapeSubType::RotatedTranslated: {
            const auto& r = static_cast<const JPH::RotatedTranslatedShape&>(s);
            return shape(*r.GetInnerShape(), center * JPH::Mat44::sRotation(r.GetRotation()));
        }
        case JPH::EShapeSubType::Box: {
            const JPH::Vec3 h = static_cast<const JPH::BoxShape&>(s).GetHalfExtent();
            for (int i = 0; i < 4; ++i) {
                const float a = (i & 1) != 0 ? 1.0f : -1.0f, b = (i & 2) != 0 ? 1.0f : -1.0f;
                draw(center, JPH::Vec3(-1, a, b) * h, JPH::Vec3(1, a, b) * h);
                draw(center, JPH::Vec3(a, -1, b) * h, JPH::Vec3(a, 1, b) * h);
                draw(center, JPH::Vec3(a, b, -1) * h, JPH::Vec3(a, b, 1) * h);
            }
            return;
        }
        case JPH::EShapeSubType::Sphere: return round(center, static_cast<const JPH::SphereShape&>(s).GetRadius(), 0);
        case JPH::EShapeSubType::Capsule: {
            const auto& c = static_cast<const JPH::CapsuleShape&>(s);
            return round(center, c.GetRadius(), c.GetHalfHeightOfCylinder());
        }
        case JPH::EShapeSubType::Cylinder: {
            const auto& c = static_cast<const JPH::CylinderShape&>(s);
            const JPH::Vec3 up(0, c.GetHalfHeight(), 0);
            for (const JPH::Vec3 at : {up, -up})
                arc(center, at, JPH::Vec3(c.GetRadius(), 0, 0), JPH::Vec3(0, 0, c.GetRadius()), 360.0f);
            for (const JPH::Vec3 side :
                 {JPH::Vec3::sAxisX(), -JPH::Vec3::sAxisX(), JPH::Vec3::sAxisZ(), -JPH::Vec3::sAxisZ()})
                draw(center, side * c.GetRadius() - up, side * c.GetRadius() + up);
            return;
        }
        case JPH::EShapeSubType::Scaled: {
            const auto& scaled = static_cast<const JPH::ScaledShape&>(s);
            return shape(*scaled.GetInnerShape(), center * JPH::Mat44::sScale(scaled.GetScale()));
        }
        case JPH::EShapeSubType::ConvexHull: {
            const auto& hull = static_cast<const JPH::ConvexHullShape&>(s);
            JPH::Array<JPH::uint> corners;
            for (JPH::uint f = 0; f < hull.GetNumFaces(); ++f) {
                corners.resize(hull.GetNumVerticesInFace(f));
                hull.GetFaceVertices(f, static_cast<JPH::uint>(corners.size()), corners.data());
                for (std::size_t i = 0; i < corners.size(); ++i) {
                    const JPH::uint a = corners[i], b = corners[(i + 1) % corners.size()];
                    if (a < b) draw(center, hull.GetPoint(a), hull.GetPoint(b));  // the neighbour has it from b to a
                }
            }
            return;
        }
        default: break;
        }
        // A mesh.
        JPH::Shape::GetTrianglesContext context;
        JPH::AABox everything = JPH::AABox::sBiggest();
        s.GetTrianglesStart(context, everything, JPH::Vec3::sZero(), JPH::Quat::sIdentity(), JPH::Vec3::sOne());
        constexpr int kAtOnce = 256;
        static_assert(kAtOnce >= JPH::Shape::cGetTrianglesMinTrianglesRequested);
        std::vector<JPH::Float3> points(3 * kAtOnce);
        while (const int count = s.GetTrianglesNext(context, kAtOnce, points.data())) {
            for (std::size_t i = 0; i < static_cast<std::size_t>(count) * 3; i += 3) {
                const JPH::Vec3 a(points[i]), b(points[i + 1]), c(points[i + 2]);
                draw(center, a, b);
                draw(center, b, c);
                draw(center, c, a);
            }
        }
    }

private:
    void draw(JPH::Mat44Arg m, JPH::Vec3Arg a, JPH::Vec3Arg b) const {
        line_(from_jolt(m * a), from_jolt(m * b), color_);
    }
    void arc(JPH::Mat44Arg m, JPH::Vec3Arg at, JPH::Vec3Arg x, JPH::Vec3Arg y, float degrees) const {
        const int steps = static_cast<int>(degrees / 15.0f);
        JPH::Vec3 last = at + x;
        for (int i = 1; i <= steps; ++i) {
            const float angle = to_radians(degrees * static_cast<float>(i) / static_cast<float>(steps));
            const JPH::Vec3 next = at + std::cos(angle) * x + std::sin(angle) * y;
            draw(m, last, next);
            last = next;
        }
    }
    void round(JPH::Mat44Arg m, float radius, float half) const {
        const JPH::Vec3 x(radius, 0, 0), y(0, radius, 0), z(0, 0, radius), up(0, half, 0);
        arc(m, up, x, z, 360.0f);
        if (half > 0.0f) arc(m, -up, x, z, 360.0f);
        for (const JPH::Vec3 side : {x, z}) {
            arc(m, up, side, y, 180.0f);
            arc(m, -up, side, -y, 180.0f);
            if (half <= 0.0f) continue;
            draw(m, side - up, side + up);
            draw(m, -side - up, -side + up);
        }
    }

    const std::function<void(Vec3, Vec3, Color)>& line_;
    Color color_;
};

}  // namespace

void PhysicsWorld3D::debug_lines(const std::function<void(Vec3 from, Vec3 to, Color)>& line) const {
    if (!line) return;
    const Color kStatic{120, 220, 120, 255}, kKinematic{120, 160, 255, 255}, kDynamic{255, 200, 90, 255};
    const Color kSleeping{150, 150, 150, 255}, kSensor{255, 110, 220, 255};
    std::vector<const Owner*> order;
    for (const auto& [e, r] : impl_->bodies)
        order.push_back(r.get());
    for (const auto& [e, r] : impl_->sensors)
        order.push_back(r.get());
    for (const auto& [e, r] : impl_->characters)
        order.push_back(r.get());
    std::sort(order.begin(), order.end(), [](const Owner* a, const Owner* b) {
        return a->entity != b->entity ? before(a->entity, b->entity) : a->kind < b->kind;
    });
    for (const Owner* owner : order) {
        const JPH::Body* body = impl_->body_of(owner->id);
        if (!body) continue;
        if (owner->kind != Owner::Kind::Body) {
            Pen(line, owner->kind == Owner::Kind::Sensor ? kSensor : kKinematic)
                .shape(*body->GetShape(), body->GetCenterOfMassTransform());
            continue;
        }
        const auto& r = static_cast<const BodyRecord&>(*owner);
        const Color color = r.rigid.type == BodyType3D::Static      ? kStatic
                            : r.rigid.type == BodyType3D::Kinematic ? kKinematic
                            : body->IsActive()                      ? kDynamic
                                                                    : kSleeping;
        for (const Solid& solid : r.solids) {
            const JPH::Vec3 at = solid.form.position + solid.form.rotation * solid.form.shape->GetCenterOfMass();
            Pen(line, color)
                .shape(*solid.form.shape,
                       body->GetWorldTransform() * JPH::Mat44::sRotationTranslation(solid.form.rotation, at));
        }
    }
}

}  // namespace maze

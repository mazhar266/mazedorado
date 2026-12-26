// CharacterController3D: a CharacterVirtual of Jolt, which moves by casting its shape, and inside it a kinematic body, so
// that bodies, sensors and queries find it.
#include <algorithm>
#include <cmath>

#include "world.hpp"
// After world.hpp, which includes Jolt.h.
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>

namespace maze {
namespace {

// The feet are at the origin. Jolt keeps the distance `padding` to everything, so the shape is smaller by it.
JPH::RefConst<JPH::Shape> capsule(float radius, float height, float padding) {
    const float inner = radius - padding, straight = height * 0.5f - radius;
    const JPH::RefConst<JPH::Shape> shape = straight < 1.0e-3f
                                                ? JPH::RefConst<JPH::Shape>(new JPH::SphereShape(inner))
                                                : JPH::RefConst<JPH::Shape>(new JPH::CapsuleShape(straight, inner));
    // Jolt itself adds the padding below the feet.
    return new JPH::RotatedTranslatedShape({0.0f, height * 0.5f - padding, 0.0f}, JPH::Quat::sIdentity(), shape);
}

// What a character can collide with.
class Surroundings final : public JPH::BroadPhaseLayerFilter,
                           public JPH::ObjectLayerFilter,
                           public JPH::BodyFilter,
                           public JPH::ShapeFilter {
public:
    Surroundings(PhysicsWorld3D::Impl& world, const CharacterRecord& self) : world_(world), self_(self) {}
    bool ShouldCollide(JPH::BroadPhaseLayer layer) const override {
        return layer != JPH::BroadPhaseLayer(static_cast<JPH::uint8>(LayerKind::Sensor));
    }
    bool ShouldCollide(JPH::ObjectLayer layer) const override {
        return kind_of(layer) != LayerKind::Sensor && accept(self_.layers, world_.layers.set_of(layer));
    }
    bool ShouldCollide(const JPH::BodyID& id) const override { return id != self_.id; }
    bool ShouldCollideLocked(const JPH::Body& body) const override {
        const Owner& owner = *owner_of(body);
        if (owner.kind != Owner::Kind::Body || static_cast<const BodyRecord&>(owner).component) return true;
        return world_.frame(owner.entity).character != self_.entity;
    }
    bool ShouldCollide(const JPH::Shape* shape, const JPH::SubShapeID& id) const override {
        const JPH::Body* body = world_.body_of(mBodyID2);
        if (!body || shape == body->GetShape()) return true;
        const Owner& owner = *owner_of(*body);
        if (owner.kind != Owner::Kind::Body || !static_cast<const BodyRecord&>(owner).mixed) return true;
        const Solid* solid = solid_of(static_cast<const BodyRecord&>(owner), id);
        return !solid || accept(self_.layers, solid->layers);
    }
    bool ShouldCollide(const JPH::Shape*, const JPH::SubShapeID&, const JPH::Shape* shape,
                       const JPH::SubShapeID& id) const override {
        return ShouldCollide(shape, id);
    }

private:
    PhysicsWorld3D::Impl& world_;
    const CharacterRecord& self_;
};

// Collects what the character touches during one step.
class TouchCollector final : public JPH::CharacterContactListener {
public:
    TouchCollector(PhysicsWorld3D::Impl& world, CharacterRecord& self) : world_(world), self_(self) {}
    void OnContactAdded(const JPH::CharacterVirtual*, const JPH::CharacterContact& contact,
                        JPH::CharacterContactSettings& settings) override {
        note(contact, settings);
    }
    void OnContactPersisted(const JPH::CharacterVirtual*, const JPH::CharacterContact& contact,
                            JPH::CharacterContactSettings& settings) override {
        note(contact, settings);
    }

    std::vector<Touch> touches;

private:
    void note(const JPH::CharacterContact& contact, JPH::CharacterContactSettings& settings) {
        const JPH::Body* body = world_.body_of(contact.mBodyB);
        if (!body) return;
        const Owner& owner = *owner_of(*body);
        Entity other = owner.entity;
        if (owner.kind == Owner::Kind::Body) {
            const auto& r = static_cast<const BodyRecord&>(owner);
            if (const Solid* solid = solid_of(r, contact.mSubShapeIDB)) other = solid->entity;
            // Something light that flies against it does not take it along.
            settings.mCanPushCharacter = r.rigid.type != BodyType3D::Dynamic || r.mass >= 0.25f * self_.body->GetMass();
        }
        Touch t;
        t.pair = make_pair_of(self_.entity, other);
        // Jolt's normal points to the character.
        const Vec3 normal = from_jolt(contact.mContactNormal);
        t.normal = t.pair.first == self_.entity ? -normal : normal;
        t.point = from_jolt(contact.mPosition);
        t.speed = std::max(0.0f, (contact.mLinearVelocity - self_.moving).Dot(contact.mContactNormal));
        touches.push_back(t);
    }

    PhysicsWorld3D::Impl& world_;
    CharacterRecord& self_;
};

constexpr float kUpwards = 1.0e-3f;  // a velocity of more than this leaves the ground

JPH::Vec3 flat(JPH::Vec3Arg v) { return {v.GetX(), 0.0f, v.GetZ()}; }

// `want` without what the surroundings took away. `expected` is how far it should have come, `got` how far it came.
JPH::Vec3 left_over(JPH::Vec3Arg want, JPH::Vec3Arg expected, JPH::Vec3Arg got) {
    const float length = expected.Length();
    if ((got - expected).Length() <= 0.02f * length + 1.0e-3f) return want;
    if (length < 1.0e-6f || got.Dot(expected) <= 0.0f) return JPH::Vec3::sZero();
    const float most = want.Length();
    const JPH::Vec3 left = got * (most / length);
    const float n = left.Length();
    return n > most ? left * (most / n) : left;
}

float radius_of(const CharacterController3D& c, Vec3 scale) {
    const float s = std::max(std::abs(scale.x), std::abs(scale.z));
    return sane(sane(c.radius, 0.0f, 100.0f, 0.3f) * s, 0.01f, 100.0f, 0.3f);
}
float height_of(const CharacterController3D& c, Vec3 scale, float radius) {
    return std::max(sane(sane(c.height, 0.0f, 1000.0f, 1.8f) * std::abs(scale.y), 0.02f, 1000.0f, 1.8f), 2.0f * radius);
}
float slope_of(const CharacterController3D& c) {
    return to_radians(sane(c.max_slope, 1.0f, 89.0f, 50.0f));  // Jolt takes 0 as "no limit"
}
float mass_of(const CharacterController3D& c) { return sane(c.mass, 1.0e-3f, 1.0e6f, 70.0f); }

}  // namespace

void PhysicsWorld3D::Impl::drop_character(Entity e) {
    const CharacterRecord& r = *characters.at(e);
    for (const Pair& pair : r.touching)
        leave(pair);
    if (const JPH::Body* body = body_of(r.id)) wake_around(*body);
    dropped.insert(r.id.GetIndexAndSequenceNumber());
    characters.erase(e);
}

void PhysicsWorld3D::Impl::sync_characters() {
    character_order.clear();
    for (const Entity e : registry.view<CharacterController3D, Transform>().entities()) {
        const CharacterController3D& now = registry.get<CharacterController3D>(e);
        clean(e, registry.get<Transform>(e));
        const auto old = characters.find(e);
        const Pose place = usable(e, frame(e).world, old != characters.end() ? old->second->place : Pose{});
        const float radius = radius_of(now, place.scale), height = height_of(now, place.scale, radius);
        // Jolt cannot change the padding, and the one it has would be too much.
        if (old != characters.end() && old->second->padding > 0.5f * radius) drop_character(e);
        std::unique_ptr<CharacterRecord>& slot = characters[e];
        const LayerSet set = layers.set_of(now.layer, now.collides_with);
        const JPH::ObjectLayer layer = layers.layer_of(LayerKind::Moving, set);
        if (!slot) {
            slot = std::make_unique<CharacterRecord>();
            CharacterRecord& r = *slot;
            r.entity = e;
            r.radius = radius;
            r.height = height;
            r.padding = std::min(0.02f, 0.1f * radius);
            JPH::CharacterVirtualSettings settings;
            settings.mID = JPH::CharacterID(++created);
            settings.mShape = capsule(radius, height, r.padding);
            settings.mInnerBodyShape = settings.mShape;
            settings.mInnerBodyLayer = layer;
            settings.mCharacterPadding = r.padding;
            settings.mPredictiveContactDistance = std::min(0.1f, radius);
            settings.mMaxSlopeAngle = slope_of(now);
            settings.mEnhancedInternalEdgeRemoval = true;
            settings.mMass = mass_of(now);
            r.body = new JPH::CharacterVirtual(&settings, to_jolt(place.position), JPH::Quat::sIdentity(),
                                               reinterpret_cast<JPH::uint64>(static_cast<Owner*>(&r)), system.get());
            r.id = r.body->GetInnerBodyID();
            ++added;
            r.place = place;
        }
        CharacterRecord& r = *slot;
        r.seen = sync_count;
        character_order.push_back(&r);
        r.settings = now;
        r.body->SetMaxSlopeAngle(slope_of(now));
        r.body->SetMass(mass_of(now));
        r.body->SetMaxStrength(sane(now.push_force, 0.0f, 1.0e9f, 0.0f));
        if (!r.id.IsInvalid() && !(set == r.layers)) bodies_of_jolt().SetObjectLayer(r.id, layer);
        r.layers = set;
        Surroundings around(*this, r);
        const bool moved = !(place.position == r.place.position);
        r.place = place;
        if (moved) {
            r.body->SetPosition(to_jolt(place.position));
            r.body->RefreshContacts(around, around, around, around, *memory);
            r.grounded = r.body->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
        }
        if (radius != r.radius || height != r.height) {
            const JPH::RefConst<JPH::Shape> shape = capsule(radius, height, r.padding);
            // It can always become smaller, but larger only when there is room.
            const bool smaller = radius <= r.radius && height <= r.height;
            const float most = smaller ? FLT_MAX : 0.5f * r.padding;
            if (r.body->SetShape(shape, most, around, around, around, around, *memory)) {
                r.body->SetInnerBodyShape(shape);
                r.radius = radius;
                r.height = height;
            }
        }
    }
}

void PhysicsWorld3D::Impl::move_characters(float dt) {
    for (const Push& p : pushes) {
        CharacterController3D* c = registry.try_get<CharacterController3D>(p.entity);
        if (c && !p.impulse) c->velocity = shorter(c->velocity, kFastest) + p.linear * (dt / mass_of(*c));
    }
    const int parts = std::clamp(static_cast<int>(std::ceil(dt * 60.0f - 0.01f)), 1, 60);
    for (CharacterRecord* r : character_order) {
        TouchCollector touched(*this, *r);
        r->body->SetListener(&touched);
        for (int i = 0; i < parts; ++i)
            move_character(*r, dt / static_cast<float>(parts));
        r->body->SetListener(nullptr);

        std::vector<Pair> now;
        for (const Touch& t : touched.touches) {
            const auto at = std::lower_bound(now.begin(), now.end(), t.pair,
                                             [](const Pair& a, const Pair& b) { return before(a, b); });
            if (at != now.end() && *at == t.pair) continue;
            now.insert(at, t.pair);
            if (!std::binary_search(r->touching.begin(), r->touching.end(), t.pair,
                                    [](const Pair& a, const Pair& b) { return before(a, b); }))
                touch(t);
        }
        for (const Pair& pair : r->touching) {
            if (!std::binary_search(now.begin(), now.end(), pair,
                                    [](const Pair& a, const Pair& b) { return before(a, b); }))
                leave(pair);
        }
        r->touching = std::move(now);
    }
}

// Is there ground to walk on below its middle? On the way down a step the capsule touches only the edge, with a normal
// that looks like that of a steep slope.
bool PhysicsWorld3D::Impl::ground_below(const CharacterRecord& r, float distance) {
    const Surroundings around(*this, r);
    const float start = std::min(0.5f * r.radius, 0.1f);
    const JPH::RRayCast ray(r.body->GetPosition() + JPH::Vec3(0.0f, start, 0.0f),
                            JPH::Vec3(0.0f, -(start + distance), 0.0f));
    JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> hit;
    system->GetNarrowPhaseQueryNoLock().CastRay(ray, {}, hit, around, around, around, around);
    if (!hit.HadHit()) return false;
    const JPH::Body* body = body_of(hit.mHit.mBodyID);
    return body && !r.body->IsSlopeTooSteep(
                       body->GetWorldSpaceSurfaceNormal(hit.mHit.mSubShapeID2, ray.GetPointOnRay(hit.mHit.mFraction)));
}

void PhysicsWorld3D::Impl::move_character(CharacterRecord& r, float dt) {
    using State = JPH::CharacterVirtual::EGroundState;
    CharacterController3D& c = registry.get<CharacterController3D>(r.entity);
    JPH::CharacterVirtual& body = *r.body;
    const float g = sane(gravity.y * sane(c.gravity_scale, -1.0e4f, 1.0e4f, 0.0f), -kFastest, kFastest, 0.0f);
    if (!finite(c.velocity)) warn_once(r.entity, "the velocity is not a number; it was set to 0");
    const JPH::Vec3 velocity = to_jolt(shorter(c.velocity, kFastest));
    const JPH::Vec3 walk = flat(velocity);

    body.UpdateGroundVelocity();
    const bool was_on_ground = r.grounded;
    const bool walks = was_on_ground && velocity.GetY() <= kUpwards && g <= 0.0f;
    const JPH::Vec3 ground = was_on_ground ? body.GetGroundVelocity() : JPH::Vec3::sZero();

    JPH::Vec3 along = walk;  // the same speed uphill and downhill
    float fall = 0.0f;
    if (walks) {
        // On the edge of a step the normal can be too steep; there it goes straight on.
        JPH::Vec3 up = body.GetGroundNormal();
        if (body.IsSlopeTooSteep(up)) up = JPH::Vec3::sAxisY();
        if (up.GetY() > 0.01f) {
            const JPH::Vec3 slope(walk.GetX(), -up.Dot(walk) / up.GetY(), walk.GetZ());
            const float n = slope.Length();
            if (n > 0.0f) along = slope * (walk.Length() / n);
        }
        // Along the normal and not straight down, so that it does not slide when it stands on a slope.
        r.moving = ground + along - up * std::max(-g * dt, 0.1f);
    } else {
        if (was_on_ground) r.carried = flat(ground);  // it jumps: the platform's speed goes with it
        fall = velocity.GetY() + (was_on_ground ? ground.GetY() : 0.0f) + g * dt;
        r.moving = walk + r.carried + JPH::Vec3(0.0f, fall, 0.0f);
    }
    r.moving = to_jolt(shorter(from_jolt(r.moving), kFastest));

    const float step_height = sane(c.step_height, 0.0f, r.height, 0.0f);
    JPH::CharacterVirtual::ExtendedUpdateSettings settings;
    settings.mStickToFloorStepDown = JPH::Vec3::sZero();
    settings.mWalkStairsStepUp = JPH::Vec3::sZero();
    if (walks) {
        const float drop = walk.Length() * dt * JPH::Tan(slope_of(c));
        settings.mStickToFloorStepDown = {0.0f, -std::min(std::max(step_height, drop) + r.padding, r.height), 0.0f};
        settings.mWalkStairsStepUp = {0.0f, step_height, 0.0f};
        settings.mWalkStairsStepForwardTest = 0.5f * r.radius;
    }
    const JPH::Vec3 start = body.GetPosition();
    body.SetLinearVelocity(r.moving);
    Surroundings around(*this, r);
    body.ExtendedUpdate(dt, {0.0f, g, 0.0f}, settings, around, around, around, around, *memory);
    // Jolt does this only when it did not move up, but over the top of a hill it does.
    if (walks && !body.IsSupported())
        body.StickToFloor(settings.mStickToFloorStepDown, around, around, around, around, *memory);
    JPH::Vec3 end = body.GetPosition();
    if (!finite(from_jolt(end)) || !(limit(from_jolt(end), kFarthest) == from_jolt(end))) {
        warn_once(r.entity, "it moved too far away; it stays at the edge of the world");
        end = finite(from_jolt(end)) ? to_jolt(limit(from_jolt(end), kFarthest)) : start;
        body.SetPosition(end);
    }

    // What is left of the velocities.
    const JPH::Vec3 moved = (end - start) / dt;
    const State state = body.GetGroundState();
    c.on_ground = state == State::OnGround && (walks || fall <= kUpwards);
    if (walks && state == State::OnSteepGround) c.on_ground = ground_below(r, -settings.mStickToFloorStepDown.GetY());
    r.grounded = c.on_ground;
    if (walks) {
        const JPH::Vec3 left = left_over(walk, flat(along), flat(moved - ground));
        // Over an edge: the speed of a platform goes with it.
        const float y = c.on_ground ? 0.0f : std::min(ground.GetY(), 0.0f);
        r.carried = c.on_ground ? JPH::Vec3::sZero() : flat(ground);
        c.velocity = {left.GetX(), y, left.GetZ()};
        return;
    }
    const JPH::Vec3 left = left_over(walk, walk, flat(moved) - r.carried);
    float y = fall;
    if (fall > 0.0f && moved.GetY() < 0.98f * fall - 1.0e-3f) y = std::max(moved.GetY(), 0.0f);
    if (fall < 0.0f && moved.GetY() > 0.98f * fall + 1.0e-3f) y = std::min(moved.GetY(), 0.0f);
    if (c.on_ground) y = 0.0f;
    if (c.on_ground)
        r.carried = JPH::Vec3::sZero();
    else if (state == State::OnSteepGround)
        r.carried = flat(moved) - left;  // it slides down, faster and faster
    else
        r.carried = left_over(r.carried, r.carried, flat(moved) - walk);
    c.velocity = {left.GetX(), y, left.GetZ()};
}

}  // namespace maze

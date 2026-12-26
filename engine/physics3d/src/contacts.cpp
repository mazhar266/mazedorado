// Contacts between colliders, and sensors.
#include <algorithm>
#include <cmath>

#include "world.hpp"
// After world.hpp, which includes Jolt.h.
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Physics/Collision/ShapeCast.h>

#include "maze/core/log.hpp"

namespace maze {

bool before(Entity a, Entity b) { return a.index != b.index ? a.index < b.index : a.generation < b.generation; }
bool before(const Pair& a, const Pair& b) {
    return a.first != b.first ? before(a.first, b.first) : before(a.second, b.second);
}
Pair make_pair_of(Entity a, Entity b) { return before(a, b) ? Pair{a, b} : Pair{b, a}; }

namespace {
std::size_t mix(std::size_t a, std::size_t b) { return a ^ (b + 0x9e3779b97f4a7c15ull + (a << 6) + (a >> 2)); }

ContactKey key_of(const JPH::SubShapeIDPair& pair) {
    return {pair.GetBody1ID().GetIndexAndSequenceNumber(), pair.GetSubShapeID1().GetValue(),
            pair.GetBody2ID().GetIndexAndSequenceNumber(), pair.GetSubShapeID2().GetValue()};
}

struct Side {
    Entity entity;
    float friction = 0.0f;  // of a character: it has its own way to move
    float restitution = 0.0f;
};
Side side_of(const JPH::Body& body, const JPH::SubShapeID& id) {
    const Owner& owner = *owner_of(body);
    Side side{owner.entity};
    if (owner.kind != Owner::Kind::Body) return side;
    if (const Solid* solid = solid_of(static_cast<const BodyRecord&>(owner), id))
        side = {solid->entity, solid->friction, solid->restitution};
    return side;
}
void mix_materials(const Side& a, const Side& b, JPH::ContactSettings& settings) {
    settings.mCombinedFriction = std::sqrt(a.friction * b.friction);
    settings.mCombinedRestitution = std::max(a.restitution, b.restitution);
}

LayerSet layers_of(const JPH::Body& body, const JPH::Shape* shape, const JPH::SubShapeID& id, LayerSet all) {
    const Owner& owner = *owner_of(body);
    if (owner.kind != Owner::Kind::Body || shape == body.GetShape()) return all;
    const Solid* solid = solid_of(static_cast<const BodyRecord&>(owner), id);
    return solid ? solid->layers : all;
}
}  // namespace

std::size_t PairHash::operator()(const Pair& p) const noexcept {
    return mix(std::hash<Entity>{}(p.first), std::hash<Entity>{}(p.second));
}
std::size_t ContactKeyHash::operator()(const ContactKey& k) const noexcept {
    return mix(mix(k.body1, k.shape1), mix(k.body2, k.shape2));
}

// --- During the step, on any thread --------------------------------------------

void ContactCollector::OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold,
                                      JPH::ContactSettings& settings) {
    const Side one = side_of(a, manifold.mSubShapeID1), two = side_of(b, manifold.mSubShapeID2);
    mix_materials(one, two, settings);
    ContactNews n;
    n.key = key_of(JPH::SubShapeIDPair(a.GetID(), manifold.mSubShapeID1, b.GetID(), manifold.mSubShapeID2));
    n.added = true;
    n.touch.pair = make_pair_of(one.entity, two.entity);
    JPH::Vec3 point = JPH::Vec3::sZero();
    const JPH::uint count = manifold.mRelativeContactPointsOn1.size();
    for (JPH::uint i = 0; i < count; ++i)
        point += manifold.GetWorldSpaceContactPointOn1(i) + manifold.GetWorldSpaceContactPointOn2(i);
    if (count > 0) point /= 2.0f * static_cast<float>(count);
    const JPH::Vec3 normal = manifold.mWorldSpaceNormal;  // from a to b
    n.touch.point = from_jolt(point);
    n.touch.normal = from_jolt(n.touch.pair.first == one.entity ? normal : -normal);
    n.touch.speed = std::max(0.0f, (a.GetPointVelocity(point) - b.GetPointVelocity(point)).Dot(normal));
    const std::lock_guard lock(mutex_);
    news.push_back(n);
}

void ContactCollector::OnContactPersisted(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold,
                                          JPH::ContactSettings& settings) {
    mix_materials(side_of(a, manifold.mSubShapeID1), side_of(b, manifold.mSubShapeID2), settings);
}

void ContactCollector::OnContactRemoved(const JPH::SubShapeIDPair& pair) {
    ContactNews n;
    n.key = key_of(pair);
    const std::lock_guard lock(mutex_);
    news.push_back(n);
}

bool ContactCollector::ShouldCollide(const JPH::Body& a, const JPH::Shape* shape_a, const JPH::SubShapeID& id_a,
                                     const JPH::Body& b, const JPH::Shape* shape_b, const JPH::SubShapeID& id_b) const {
    // Whole bodies were compared already.
    constexpr LayerSet kAny{~std::uint64_t{0}, ~std::uint64_t{0}};
    const auto one = [&](const JPH::Body& body) {
        const Owner& owner = *owner_of(body);
        if (owner.kind == Owner::Kind::Character) return static_cast<const CharacterRecord&>(owner).layers;
        const auto& r = static_cast<const BodyRecord&>(owner);
        return r.solids.size() == 1 ? r.solids.front().layers : kAny;
    };
    return accept(layers_of(a, shape_a, id_a, one(a)), layers_of(b, shape_b, id_b, one(b)));
}

// --- Contacts ------------------------------------------------------------------

PhysicsWorld3D::Impl::PairState& PhysicsWorld3D::Impl::change(const Pair& pair) {
    PairState& state = pairs[pair];
    if (!state.changed) {
        state.changed = true;
        changes.push_back(pair);
    }
    return state;
}

void PhysicsWorld3D::Impl::touch(const Touch& t) {
    PairState& state = change(t.pair);
    if (state.touching++ > 0) return;
    state.point = t.point;
    state.normal = t.normal;
    state.speed = t.speed;
}

void PhysicsWorld3D::Impl::leave(const Pair& pair) { --change(pair).touching; }

// Jolt says that contacts end when a body goes to sleep, but for a game nothing changed. They are kept in `sleeping`
// until one of the bodies is awake for a whole step without touching the other one again.
void PhysicsWorld3D::Impl::note_sleeping() {
    woken.clear();
    for (const ContactKey& key : sleeping) {
        const JPH::Body* a = body_of(JPH::BodyID(key.body1));
        const JPH::Body* b = body_of(JPH::BodyID(key.body2));
        if (!a || !b || a->IsActive() || b->IsActive()) woken.push_back(key);
    }
}

void PhysicsWorld3D::Impl::collect_contacts() {
    if (!dropped.empty()) {
        std::vector<ContactKey> ended;
        for (const auto& [key, pair] : touches) {
            if (dropped.contains(key.body1) || dropped.contains(key.body2)) ended.push_back(key);
        }
        for (const ContactKey& key : ended) {
            leave(touches.at(key));
            touches.erase(key);
        }
        dropped.clear();
    }
    // Threads report in any order. For one key, the last news counts.
    std::vector<ContactNews>& news = collector.news;
    std::stable_sort(news.begin(), news.end(),
                     [](const ContactNews& a, const ContactNews& b) { return a.key < b.key; });
    std::vector<ContactKey> again;  // touched in this step
    std::vector<ContactKey> asleep;
    for (std::size_t i = 0; i < news.size(); ++i) {
        const ContactNews& n = news[i];
        if (n.added) {
            again.push_back(n.key);
            if (touches.try_emplace(n.key, n.touch.pair).second) touch(n.touch);
        }
        if (i + 1 < news.size() && news[i + 1].key == n.key) continue;
        if (n.added) continue;
        const auto it = touches.find(n.key);
        if (it == touches.end()) continue;
        const JPH::Body* a = body_of(JPH::BodyID(n.key.body1));
        const JPH::Body* b = body_of(JPH::BodyID(n.key.body2));
        if (a && b && !a->IsActive() && !b->IsActive()) {
            asleep.push_back(n.key);
        } else {
            leave(it->second);
            touches.erase(it);
        }
    }
    news.clear();
    if (!sleeping.empty() || !asleep.empty()) {
        const auto contains = [](const std::vector<ContactKey>& keys, const ContactKey& key) {
            return std::binary_search(keys.begin(), keys.end(), key);
        };
        again.erase(std::unique(again.begin(), again.end()), again.end());
        std::vector<ContactKey> still;
        for (const ContactKey& key : sleeping) {  // sorted, like all of these
            const auto it = touches.find(key);
            if (it == touches.end() || contains(again, key) || contains(asleep, key)) continue;
            if (!contains(woken, key)) {
                still.push_back(key);
                continue;
            }
            leave(it->second);
            touches.erase(it);
        }
        still.insert(still.end(), asleep.begin(), asleep.end());
        std::sort(still.begin(), still.end());
        sleeping = std::move(still);
    }

    std::sort(changes.begin(), changes.end(), [](const Pair& a, const Pair& b) { return before(a, b); });
    for (const Pair& pair : changes) {
        const auto it = pairs.find(pair);
        PairState& state = it->second;
        state.changed = false;
        const bool touching = state.touching > 0;
        if (touching != state.reported) {
            state.reported = touching;
            ContactEvent3D event;
            event.kind = touching ? ContactEvent3D::Kind::Begin : ContactEvent3D::Kind::End;
            event.a = pair.first;
            event.b = pair.second;
            if (touching) {
                event.point = state.point;
                event.normal = state.normal;
                event.speed = state.speed;
            }
            events.push_back(event);
        }
        if (!touching) pairs.erase(it);
    }
    changes.clear();
}

// --- Sensors -------------------------------------------------------------------

namespace {
ContactEvent3D sensor_event(ContactEvent3D::Kind kind, Entity sensor, Entity other) {
    ContactEvent3D event;
    event.kind = kind;
    event.a = sensor;
    event.b = other;
    event.sensor = true;
    return event;
}

JPH::Mat44 center_transform(const JPH::Shape& shape, JPH::Vec3Arg position, JPH::QuatArg rotation) {
    return JPH::Mat44::sRotationTranslation(rotation, position + rotation * shape.GetCenterOfMass());
}
}  // namespace

void PhysicsWorld3D::Impl::end_sensor(SensorRecord& r) {
    for (const Entity other : r.inside)
        late_ends.push_back(sensor_event(ContactEvent3D::Kind::End, r.entity, other));
    r.inside.clear();
}

bool PhysicsWorld3D::Impl::make_sensor(SensorRecord& r) {
    drop_body(r);
    const Collider3D& c = r.part.collider;
    r.form = shapes.make(c, r.part.place, true);
    r.layers = layers.set_of(c.layer, c.collides_with);
    if (!r.form.shape) {
        const bool from_model = c.shape == ColliderShape3D::Convex || c.shape == ColliderShape3D::Mesh;
        if (!from_model || c.model.empty() || r.part.version != 0)
            warn_once(r.entity, "the collider has no size or no model and is ignored");
        return false;
    }
    if (r.form.limited) warn_once(r.entity, "the collider is too large; it was limited");
    return true;
}

void PhysicsWorld3D::Impl::sync_sensors() {
    sensor_order.clear();
    for (const Entity e : registry.view<Collider3D, Transform>().entities()) {
        const Collider3D& c = registry.get<Collider3D>(e);
        if (!c.sensor) continue;
        clean(e, registry.get<Transform>(e));
        const Frame f = frame(e);
        std::unique_ptr<SensorRecord>& slot = sensors[e];
        const bool fresh = !slot;
        if (fresh) {
            slot = std::make_unique<SensorRecord>();
            slot->entity = e;
        }
        SensorRecord& r = *slot;
        const Entity base = f.body ? f.body : e;
        const std::uint32_t version = shapes.version(c);
        if (fresh || base != r.base || !(r.part.collider == c) || !(r.part.place == f.relative) ||
            r.part.version != version) {
            r.part = {e, c, f.relative, version};
            r.base = base;
            if (!make_sensor(r)) end_sensor(r);
        }
        if (r.form.shape) sensor_order.push_back(&r);
    }
    place_sensors(true);
}

// `start`: of a step.
void PhysicsWorld3D::Impl::place_sensors(bool start) {
    for (SensorRecord* r : sensor_order) {
        JPH::Vec3 position;
        JPH::Quat rotation;
        const auto it = bodies.find(r->base);
        if (it != bodies.end() && !it->second->id.IsInvalid()) {
            const JPH::Body& body = *body_of(it->second->id);
            position = body.GetPosition();
            rotation = body.GetRotation();
        } else {
            const Pose place = frame(r->base).world;
            if (!finite(place.position) || !std::isfinite(dot(place.rotation, place.rotation))) {
                warn_once(r->entity, "its place in the world is not a number; it stays where it was");
                position = r->position - r->rotation * r->form.rotation.Conjugated() * r->form.position;
                rotation = r->rotation * r->form.rotation.Conjugated();
            } else {
                position = to_jolt(limit(place.position, kFarthest));
                rotation = to_jolt(place.rotation);
            }
        }
        position += rotation * r->form.position;
        rotation = (rotation * r->form.rotation).Normalized();
        const bool moved = position != r->position || rotation != r->rotation;
        r->position = position;
        r->rotation = rotation;
        if (start) {
            r->before = position;
            r->rotation_before = rotation;
        }
        if (r->id.IsInvalid()) {
            // Only for queries: the simulation does not know it.
            JPH::BodyCreationSettings settings(r->form.shape, position, rotation, JPH::EMotionType::Kinematic,
                                               layers.layer_of(LayerKind::Sensor, r->layers));
            settings.mUserData = reinterpret_cast<JPH::uint64>(static_cast<Owner*>(r));
            settings.mIsSensor = true;
            settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
            settings.mMassPropertiesOverride.mMass = 1.0f;
            settings.mMassPropertiesOverride.mInertia = JPH::Mat44::sIdentity();
            r->id = bodies_of_jolt().CreateAndAddBody(settings, JPH::EActivation::DontActivate);
            ++created;
            ++added;
        } else if (moved) {
            bodies_of_jolt().SetPositionAndRotation(r->id, position, rotation, JPH::EActivation::DontActivate);
        }
    }
}

std::vector<Entity> PhysicsWorld3D::Impl::find_inside(const SensorRecord& r) {
    const JPH::Shape& shape = *r.form.shape;
    const JPH::Mat44 now = center_transform(shape, r.position, r.rotation);
    const JPH::Mat44 start = center_transform(shape, r.before, r.rotation_before);
    // A fast sensor finds everything on its way.
    bool swept = false;
    if (const auto it = bodies.find(r.base); it != bodies.end()) {
        const RigidBody3D& rigid = it->second->rigid;
        swept = rigid.continuous && rigid.type != BodyType3D::Static && r.position != r.before;
    }
    JPH::AABox area = shape.GetWorldSpaceBounds(now, JPH::Vec3::sOne());
    if (swept) area.Encapsulate(shape.GetWorldSpaceBounds(start, JPH::Vec3::sOne()));

    JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> near;
    system->GetBroadPhaseQuery().CollideAABox(area, near, {}, JPH::ObjectLayerFilter());
    struct Hit {
        float distance;
        Entity entity;
    };
    std::vector<Hit> hits;
    const Frame own = frame(r.entity);
    const auto test = [&](Entity e, const JPH::Shape& other, JPH::Vec3Arg position, JPH::QuatArg rotation) {
        const JPH::Mat44 there = center_transform(other, position, rotation);
        if (swept) {
            JPH::ShapeCastSettings settings;
            settings.SetBackFaceMode(JPH::EBackFaceMode::CollideWithBackFaces);
            JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> hit;
            const JPH::ShapeCast cast(&shape, JPH::Vec3::sOne(), start, r.position - r.before);
            JPH::CollisionDispatch::sCastShapeVsShapeWorldSpace(cast, settings, &other, JPH::Vec3::sOne(), {}, there,
                                                                {}, {}, hit);
            if (hit.HadHit()) return hits.push_back({hit.mHit.mFraction, e});
        }
        JPH::CollideShapeSettings settings;
        settings.mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces;
        JPH::AnyHitCollisionCollector<JPH::CollideShapeCollector> hit;
        JPH::CollisionDispatch::sCollideShapeVsShape(&shape, &other, JPH::Vec3::sOne(), JPH::Vec3::sOne(), now, there,
                                                     {}, {}, settings, hit);
        if (hit.HadHit()) hits.push_back({1.0f, e});
    };
    for (const JPH::BodyID& id : near.mHits) {
        const JPH::Body* body = body_of(id);
        if (!body) continue;
        const Owner& owner = *owner_of(*body);
        if (owner.kind == Owner::Kind::Sensor) continue;
        if (owner.entity == r.base || owner.entity == own.body || owner.entity == own.character) continue;
        const JPH::Vec3 position = body->GetPosition();
        const JPH::Quat rotation = body->GetRotation();
        if (owner.kind == Owner::Kind::Character) {
            const auto& character = static_cast<const CharacterRecord&>(owner);
            if (accept(r.layers, character.layers)) test(owner.entity, *body->GetShape(), position, rotation);
            continue;
        }
        for (const Solid& solid : static_cast<const BodyRecord&>(owner).solids) {
            if (!accept(r.layers, solid.layers)) continue;
            test(solid.entity, *solid.form.shape, position + rotation * solid.form.position,
                 (rotation * solid.form.rotation).Normalized());
        }
    }
    // Nearest to the start first: what a fast sensor reached first is reported first.
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
        return a.distance != b.distance ? a.distance < b.distance : before(a.entity, b.entity);
    });
    std::vector<Entity> out;
    for (const Hit& hit : hits) {
        if (std::find(out.begin(), out.end(), hit.entity) == out.end()) out.push_back(hit.entity);
    }
    return out;
}

void PhysicsWorld3D::Impl::collect_sensors() {
    place_sensors(false);
    const auto less = [](Entity a, Entity b) { return before(a, b); };
    std::vector<ContactEvent3D> begins;
    for (SensorRecord* r : sensor_order) {
        std::vector<Entity> found = find_inside(*r);
        std::vector<Entity> sorted = found;
        std::sort(sorted.begin(), sorted.end(), less);
        for (const Entity other : r->inside) {
            if (!std::binary_search(sorted.begin(), sorted.end(), other, less))
                events.push_back(sensor_event(ContactEvent3D::Kind::End, r->entity, other));
        }
        for (const Entity other : found) {
            if (!std::binary_search(r->inside.begin(), r->inside.end(), other, less))
                begins.push_back(sensor_event(ContactEvent3D::Kind::Begin, r->entity, other));
        }
        r->inside = std::move(sorted);
    }
    events.insert(events.end(), begins.begin(), begins.end());
}

}  // namespace maze

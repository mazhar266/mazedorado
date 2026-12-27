#include "world.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/CompoundShape.h>

#include <algorithm>
#include <cmath>

#include "maze/core/log.hpp"
#include "maze/core/profiler.hpp"
#include "maze/ecs/components.hpp"

namespace maze {
namespace {

// What Jolt can hold at the same time. Memory that is not used is only reserved.
constexpr JPH::uint kMostBodies = 65'536;
constexpr JPH::uint kMostBodyPairs = 65'536;
constexpr JPH::uint kMostContacts = 65'536;  // about 500 bytes each

bool good(const Pose& p) {
    return finite(p.position) && finite(p.scale) && std::isfinite(dot(p.rotation, p.rotation)) &&
           dot(p.rotation, p.rotation) > 0.0f;
}

JPH::EMotionType motion_of(BodyType3D type) {
    switch (type) {
    case BodyType3D::Static: return JPH::EMotionType::Static;
    case BodyType3D::Kinematic: return JPH::EMotionType::Kinematic;
    case BodyType3D::Dynamic: break;
    }
    return JPH::EMotionType::Dynamic;
}

JPH::EAllowedDOFs freedom_of(const RigidBody3D& b) {
    auto free = JPH::EAllowedDOFs::All;
    if (b.lock_rotation_x) free &= ~JPH::EAllowedDOFs::RotationX;
    if (b.lock_rotation_y) free &= ~JPH::EAllowedDOFs::RotationY;
    if (b.lock_rotation_z) free &= ~JPH::EAllowedDOFs::RotationZ;
    return free;
}

JPH::Vec3 radians(Vec3 degrees) { return to_jolt(degrees * (kPi / 180.0f)); }

JPH::EMotionQuality quality_of(const BodyRecord& r) {
    return r.rigid.continuous && !r.solids.empty() ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;
}

// The entities of all records that `wanted` accepts, in a fixed order.
template <class Map, class F> std::vector<Entity> find_all(const Map& map, F&& wanted) {
    std::vector<Entity> keys;
    for (const auto& [e, record] : map) {
        if (wanted(e, *record)) keys.push_back(e);
    }
    std::sort(keys.begin(), keys.end(), [](Entity a, Entity b) { return before(a, b); });
    return keys;
}

}  // namespace

// --- Layers ------------------------------------------------------------------

std::uint64_t LayerTable::bit(const std::string& name) {
    if (const auto it = bits_.find(name); it != bits_.end()) return it->second;
    if (bits_.size() >= 64) {
        if (!too_many_) log::error("physics: more than 64 collision layers; '{}' acts like the last one", name);
        too_many_ = true;
        return std::uint64_t{1} << 63;
    }
    const std::uint64_t bit = std::uint64_t{1} << bits_.size();
    bits_[name] = bit;
    return bit;
}

LayerSet LayerTable::set_of(const std::string& layer, const std::vector<std::string>& collides_with) {
    LayerSet set{bit(layer), collides_with.empty() ? ~std::uint64_t{0} : 0};
    for (const std::string& name : collides_with)
        set.with |= bit(name);
    return set;
}

std::uint64_t LayerTable::mask_of(const std::vector<std::string>& names) const {
    std::uint64_t mask = names.empty() ? ~std::uint64_t{0} : 0;
    for (const std::string& name : names) {
        if (const auto it = bits_.find(name); it != bits_.end()) mask |= it->second;
    }
    return mask;
}

JPH::ObjectLayer LayerTable::layer_of(LayerKind kind, LayerSet set) {
    const auto [it, fresh] = index_.try_emplace(set, static_cast<JPH::ObjectLayer>(sets_.size()));
    if (fresh) sets_.push_back(set);
    return it->second * kLayerKinds + static_cast<JPH::ObjectLayer>(kind);
}

bool LayerTable::ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const {
    const LayerKind first = kind_of(a), second = kind_of(JPH::ObjectLayer{b.GetValue()});
    if (first == LayerKind::Sensor || second == LayerKind::Sensor) return false;
    return first == LayerKind::Moving || second == LayerKind::Moving;
}

bool LayerTable::ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const {
    const LayerKind first = kind_of(a), second = kind_of(b);
    if (first == LayerKind::Sensor || second == LayerKind::Sensor) return false;
    if (first == LayerKind::Static && second == LayerKind::Static) return false;
    return accept(set_of(a), set_of(b));
}

const Solid* solid_of(const BodyRecord& r, const JPH::SubShapeID& id) {
    if (r.solids.size() == 1) return &r.solids.front();
    if (r.solids.empty()) return nullptr;
    JPH::SubShapeID rest;
    const auto index = static_cast<const JPH::CompoundShape*>(r.shape.GetPtr())->GetSubShapeIndexFromID(id, rest);
    return index < r.solids.size() ? &r.solids[index] : nullptr;
}

// --- Life --------------------------------------------------------------------

PhysicsWorld3D::Impl::Impl(Registry& r, AssetManager& a, JobSystem& j, Vec3 g)
    : registry(r), assets(a), engine_jobs(j), gravity(sane(g, kFastest)), jobs(j), shapes(a) {
    if (!(gravity == g)) log::error("physics: the gravity is too large or not a number; it was limited");
    memory = std::make_unique<JPH::TempAllocatorImplWithMallocFallback>(48u << 20);
    create_system();
}

PhysicsWorld3D::Impl::~Impl() {
    characters.clear();  // they remove their body from the system
}

void PhysicsWorld3D::Impl::create_system() {
    system = std::make_unique<JPH::PhysicsSystem>();
    system->Init(kMostBodies, 0, kMostBodyPairs, kMostContacts, layers, layers, layers);
    system->SetContactListener(&collector);
    system->SetGravity(to_jolt(gravity));
    created = 0;
    added = 0;
}

void PhysicsWorld3D::Impl::warn_once(Entity e, std::string_view what) {
    if (warned.insert(e).second) log::warn("physics: entity {}: {}", e.index, what);
}

// --- Places ------------------------------------------------------------------

const Pose& PhysicsWorld3D::Impl::local_pose(Entity e, const Transform& t) {
    if (e.index >= poses.size()) poses.resize(std::size_t{e.index} + 1);
    CachedPose& c = poses[e.index];
    if (!c.valid || !(c.transform == t)) c = {t, exact_pose(t), true};
    return c.pose;
}

void PhysicsWorld3D::Impl::remember_pose(Entity e, const Transform& t, const Pose& pose) {
    if (e.index >= poses.size()) poses.resize(std::size_t{e.index} + 1);
    poses[e.index] = {t, pose, true};
}

const PhysicsWorld3D::Impl::Frame& PhysicsWorld3D::Impl::frame(Entity e) {
    // The chain up to an entity that is already known, then down again.
    std::vector<Entity> chain;
    std::size_t largest = e.index;
    Entity up = registry.parent(e);
    while (up && (up.index >= frames.size() || frames[up.index].stamp != stamp)) {
        chain.push_back(up);
        largest = std::max<std::size_t>(largest, up.index);
        up = registry.parent(up);
    }
    if (largest >= frames.size()) frames.resize(largest + 1);
    if (frames[e.index].stamp == stamp) return frames[e.index];
    const Frame* above = up ? &frames[up.index] : nullptr;
    for (std::size_t i = chain.size() + 1; i-- > 0;) {
        const Entity now = i == 0 ? e : chain[i - 1];
        const Transform* t = registry.try_get<Transform>(now);
        const Pose local = t ? local_pose(now, *t) : Pose{};
        Frame f;
        f.stamp = stamp;
        f.depth = above ? above->depth + 1 : 0;
        f.world = above ? combine(above->world, local) : local;
        if (above) {
            f.body = above->body;
            f.character = above->character;
        }
        if (t && registry.has<CharacterController3D>(now)) {
            f.character = now;
            f.body = {};
        } else if (t && registry.has<RigidBody3D>(now)) {
            f.body = now;
        }
        f.relative = f.body && f.body != now ? combine(above->relative, local) : Pose{{}, {}, f.world.scale};
        frames[now.index] = f;
        above = &frames[now.index];
    }
    return frames[e.index];
}

// Replaces what is not a number by the last good value.
bool PhysicsWorld3D::Impl::clean(Entity e, Transform& t) {
    if (finite(t.position) && finite(t.rotation) && finite(t.scale)) return true;
    Transform last;
    if (e.index < poses.size() && poses[e.index].valid && bodies.contains(e)) last = poses[e.index].transform;
    if (!finite(t.position)) t.position = last.position;
    if (!finite(t.rotation)) t.rotation = last.rotation;
    if (!finite(t.scale)) t.scale = last.scale;
    warn_once(e, "the position, rotation or scale is not a number; it was put back");
    return false;
}

Pose PhysicsWorld3D::Impl::usable(Entity e, const Pose& world, const Pose& last) {
    if (!good(world)) {
        warn_once(e, "its place in the world is not a number or too large; it stays where it was");
        return last;
    }
    const Vec3 position = limit(world.position, kFarthest);
    if (position == world.position) return world;
    warn_once(e, "it is too far away; the place was limited");
    Pose near = world;
    near.position = position;
    if (!registry.parent(e)) {
        Transform& t = registry.get<Transform>(e);
        t.position = position;
        remember_pose(e, t, near);
    }
    return near;
}

RigidBody3D PhysicsWorld3D::Impl::usable(const RigidBody3D& b) {
    RigidBody3D r = b;
    r.mass = sane(b.mass, 0.0f, 1.0e12f, 0.0f);
    r.velocity = shorter(b.velocity, kFastest);
    r.angular_velocity = shorter(b.angular_velocity, kFastestTurn);
    r.linear_damping = sane(b.linear_damping, 0.0f, 1.0e6f, 0.0f);
    r.angular_damping = sane(b.angular_damping, 0.0f, 1.0e6f, 0.0f);
    r.gravity_scale = sane(b.gravity_scale, -1.0e4f, 1.0e4f, 0.0f);
    return r;
}

// --- Components to Jolt ------------------------------------------------------

// Bodies that sleep do not notice when the game adds, moves or changes something that touches them.
void PhysicsWorld3D::Impl::wake_around(const JPH::Body& body) {
    JPH::AABox box = body.GetWorldSpaceBounds();
    if (!box.IsValid()) return;
    box.ExpandBy(JPH::Vec3::sReplicate(0.05f));
    const JPH::SpecifiedBroadPhaseLayerFilter moving(JPH::BroadPhaseLayer(static_cast<JPH::uint8>(LayerKind::Moving)));
    bodies_of_jolt().ActivateBodiesInAABox(box, moving, JPH::ObjectLayerFilter());
}

void PhysicsWorld3D::Impl::drop_body(Owner& r) {
    if (r.id.IsInvalid()) return;
    if (r.kind == Owner::Kind::Body) {
        if (const JPH::Body* body = body_of(r.id)) wake_around(*body);
        if (static_cast<BodyRecord&>(r).mixed) --mixed_bodies;
    }
    bodies_of_jolt().RemoveBody(r.id);
    bodies_of_jolt().DestroyBody(r.id);
    dropped.insert(r.id.GetIndexAndSequenceNumber());
    r.id = JPH::BodyID();
}

void PhysicsWorld3D::Impl::make_body(BodyRecord& r, const Pose& place) {
    drop_body(r);
    r.solids.clear();
    r.mixed = false;
    r.mass = 0.0f;
    r.place = place;
    r.turned = to_jolt(place.rotation);
    const bool dynamic = r.rigid.type == BodyType3D::Dynamic;

    std::vector<Form> forms, areas;
    LayerSet all;
    for (const Part& part : r.parts) {
        const Collider3D& c = part.collider;
        Form form = shapes.make(c, part.place, dynamic || c.sensor);
        if (!form.shape) {
            const bool from_model = c.shape == ColliderShape3D::Convex || c.shape == ColliderShape3D::Mesh;
            if (!from_model || c.model.empty() || part.version != 0)
                warn_once(part.entity, "the collider has no size or no model and is ignored");
            continue;
        }
        if (form.limited) warn_once(part.entity, "the collider is too large; it was limited");
        if (c.sensor) {
            areas.push_back(form);
            continue;
        }
        if (dynamic && c.shape == ColliderShape3D::Mesh)
            warn_once(part.entity, "a mesh cannot move by physics; it uses the convex form of the model");
        Solid& solid = r.solids.emplace_back();
        solid.entity = part.entity;
        solid.form = form;
        solid.layers = layers.set_of(c.layer, c.collides_with);
        solid.friction = sane(c.friction, 0.0f, 1.0e6f, 0.0f);
        solid.restitution = sane(c.restitution, 0.0f, 1.0f, 0.0f);
        r.mixed |= !(solid.layers == r.solids.front().layers);
        all.in |= solid.layers.in;
        all.with |= solid.layers.with;
        forms.push_back(std::move(form));
    }
    if (forms.empty() && (areas.empty() || r.rigid.type == BodyType3D::Static)) return;
    r.shape = join(forms, center_of_mass(areas));
    if (!r.shape) return;

    const LayerKind kind = r.rigid.type == BodyType3D::Static ? LayerKind::Static : LayerKind::Moving;
    JPH::BodyCreationSettings settings(r.shape, to_jolt(place.position), r.turned, motion_of(r.rigid.type),
                                       layers.layer_of(kind, all));
    settings.mUserData = reinterpret_cast<JPH::uint64>(static_cast<Owner*>(&r));
    settings.mAllowedDOFs = freedom_of(r.rigid);
    settings.mMotionQuality = quality_of(r);
    settings.mLinearVelocity = to_jolt(shorter(r.rigid.velocity, kFastest, 1.0f));
    settings.mAngularVelocity = radians(shorter(r.rigid.angular_velocity, kFastestTurn, 1.0f));
    settings.mLinearDamping = r.rigid.linear_damping;
    settings.mAngularDamping = r.rigid.angular_damping;
    settings.mGravityFactor = r.rigid.gravity_scale;
    settings.mMaxLinearVelocity = kFastest * 1.001f;  // more than what is set, because of rounding
    settings.mMaxAngularVelocity = to_radians(kFastestTurn) * 1.001f;
    settings.mUseManifoldReduction = r.solids.size() < 2;  // else contacts of different colliders become one
    settings.mEnhancedInternalEdgeRemoval = dynamic;       // do not catch on the edges between triangles or boxes
    settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
    settings.mMassPropertiesOverride.mMass = 1.0f;
    settings.mMassPropertiesOverride.mInertia = JPH::Mat44::sIdentity();
    JPH::Body* body = bodies_of_jolt().CreateBody(settings);
    if (!body) {
        if (!warned_many) log::error("physics: more than {} bodies; the others are missing", kMostBodies);
        warned_many = true;
        return;
    }
    if (dynamic) {
        const BodyMass m = mass_of(forms.empty() ? areas : forms, r.shape->GetCenterOfMass(), r.rigid.mass);
        r.mass = m.mass;
        body->GetMotionProperties()->SetInverseMass(1.0f / m.mass);
        if ((settings.mAllowedDOFs & JPH::EAllowedDOFs(0b111000)) != JPH::EAllowedDOFs::None)
            body->GetMotionProperties()->SetInverseInertia(m.inverse_inertia, m.inertia_rotation);
    }
    r.id = body->GetID();
    if (r.mixed) ++mixed_bodies;
    ++created;
    ++added;
    bodies_of_jolt().AddBody(r.id, JPH::EActivation::Activate);
    if (system->GetNumActiveBodies(JPH::EBodyType::RigidBody) < system->GetNumBodies()) wake_around(*body);
}

void PhysicsWorld3D::Impl::apply_settings(BodyRecord& r, const RigidBody3D& now, bool fresh) {
    const RigidBody3D old = r.rigid;
    r.rigid = now;
    if (fresh || r.id.IsInvalid() || now == old || now.type == BodyType3D::Static) return;
    JPH::BodyInterface& jolt = bodies_of_jolt();
    if (now.continuous != old.continuous) jolt.SetMotionQuality(r.id, quality_of(r));
    if (now.linear_damping != old.linear_damping || now.angular_damping != old.angular_damping) {
        JPH::MotionProperties* motion = system->GetBodyLockInterfaceNoLock().TryGetBody(r.id)->GetMotionProperties();
        motion->SetLinearDamping(now.linear_damping);
        motion->SetAngularDamping(now.angular_damping);
    }
    if (now.gravity_scale != old.gravity_scale) {
        jolt.SetGravityFactor(r.id, now.gravity_scale);
        jolt.ActivateBody(r.id);
    }
    if (!(now.velocity == old.velocity) || !(now.angular_velocity == old.angular_velocity)) {
        // Only what changed: the other one is more exact in Jolt.
        if (!(now.velocity == old.velocity)) jolt.SetLinearVelocity(r.id, to_jolt(now.velocity));
        if (!(now.angular_velocity == old.angular_velocity))
            jolt.SetAngularVelocity(r.id, radians(now.angular_velocity));
        jolt.ActivateBody(r.id);
    }
}

// To where the entity is now, if that is not where the last step left it.
void PhysicsWorld3D::Impl::place_body(BodyRecord& r, const Pose& place) {
    if (place.position == r.place.position && place.rotation == r.place.rotation) return;
    r.place = place;
    if (r.id.IsInvalid()) return;
    const JPH::Body& body = *body_of(r.id);
    const auto activation =
        r.rigid.type == BodyType3D::Static ? JPH::EActivation::DontActivate : JPH::EActivation::Activate;
    wake_around(body);
    r.turned = to_jolt(place.rotation);
    bodies_of_jolt().SetPositionAndRotation(r.id, to_jolt(place.position), r.turned, activation);
    wake_around(body);
}

void PhysicsWorld3D::Impl::sync() {
    ++sync_count;
    ++stamp;
    // Everything of a scene that ended is removed first. A world without bodies starts again from nothing, so that a
    // scene gives the same result whatever was loaded before.
    for (const Entity e : find_all(characters, [&](Entity i, const CharacterRecord&) {
             return !registry.has<CharacterController3D>(i) || !registry.has<Transform>(i);
         })) {
        drop_character(e);
        warned.erase(e);
    }
    for (const Entity e : find_all(sensors, [&](Entity i, const SensorRecord&) {
             const Collider3D* c = registry.try_get<Collider3D>(i);
             return !c || !c->sensor || !registry.has<Transform>(i);
         })) {
        end_sensor(*sensors.at(e));
        drop_body(*sensors.at(e));
        sensors.erase(e);
        warned.erase(e);
    }
    for (const Entity e : find_all(bodies, [&](Entity i, const BodyRecord&) {
             return !registry.has<Transform>(i) || (!registry.has<Collider3D>(i) && !registry.has<RigidBody3D>(i));
         })) {
        drop_body(*bodies.at(e));
        bodies.erase(e);
        warned.erase(e);
    }
    if (bodies.empty() && sensors.empty() && characters.empty() && created > 0) {
        create_system();
        shapes.clear();
        for (const auto& [key, pair] : touches)
            leave(pair);
        touches.clear();
        sleeping.clear();
        dropped.clear();
    }
    sync_bodies();
    sync_sensors();
    sync_characters();
    system->SetSimShapeFilter(mixed_bodies > 0 ? &collector : nullptr);
    if (added >= 256) system->OptimizeBroadPhase();
    if (added >= 256) added = 0;
}

void PhysicsWorld3D::Impl::sync_bodies() {
    struct Item {
        Entity owner, entity;
    };
    std::vector<Item> items;
    const std::vector<Entity> colliders = registry.view<Collider3D, Transform>().entities();
    items.reserve(colliders.size());
    for (const Entity e : colliders) {
        clean(e, registry.get<Transform>(e));
        const Frame& f = frame(e);
        if (!f.body && registry.get<Collider3D>(e).sensor) continue;
        items.push_back({f.body ? f.body : e, e});
    }
    if (registry.has_hierarchy()) {
        std::stable_sort(items.begin(), items.end(),
                         [](const Item& a, const Item& b) { return before(a.owner, b.owner); });
    }
    std::vector<Part> parts;
    for (std::size_t begin = 0, end = 0; begin < items.size(); begin = end) {
        const Entity owner = items[begin].owner;
        while (end < items.size() && items[end].owner == owner)
            ++end;
        std::unique_ptr<BodyRecord>& slot = bodies[owner];
        const bool fresh = !slot;
        if (fresh) {
            slot = std::make_unique<BodyRecord>();
            slot->entity = owner;
        }
        BodyRecord& r = *slot;
        r.seen = sync_count;

        bool rebuild = fresh || r.parts.size() != end - begin;
        for (std::size_t i = begin; i < end && !rebuild; ++i) {
            const Part& old = r.parts[i - begin];
            const Entity e = items[i].entity;
            const Collider3D& c = registry.get<Collider3D>(e);
            rebuild = old.entity != e || !(old.collider == c) || !(old.place == frame(e).relative) ||
                      old.version != shapes.version(c);
        }
        RigidBody3D* component =
            registry.has<CharacterController3D>(owner) ? nullptr : registry.try_get<RigidBody3D>(owner);
        RigidBody3D rigid;
        rigid.type = BodyType3D::Static;
        if (component) {
            rigid = usable(*component);
            if (!(rigid == *component)) {
                warn_once(owner, "a value of its RigidBody3D is too large or not a number; it was limited");
                *component = rigid;
            }
        }
        rebuild |= rigid.type != r.rigid.type || (component != nullptr) != r.component || rigid.mass != r.rigid.mass ||
                   freedom_of(rigid) != freedom_of(r.rigid);
        r.component = component != nullptr;
        if (component) clean(owner, registry.get<Transform>(owner));
        const Pose place = usable(owner, frame(owner).world, r.place);
        apply_settings(r, rigid, rebuild);
        if (!rebuild) {
            place_body(r, place);
            continue;
        }
        parts.clear();
        for (std::size_t i = begin; i < end; ++i) {
            const Entity e = items[i].entity;
            const Collider3D& c = registry.get<Collider3D>(e);
            parts.push_back({e, c, frame(e).relative, shapes.version(c)});
        }
        r.parts = parts;
        make_body(r, place);
    }
    // The others have no colliders any more, or they belong to another body now.
    for (const Entity e : find_all(bodies, [&](Entity, const BodyRecord& r) { return r.seen != sync_count; })) {
        drop_body(*bodies.at(e));
        bodies.erase(e);
    }
}

BodyRecord* PhysicsWorld3D::Impl::dynamic_body(Entity e) {
    const auto it = bodies.find(e);
    if (it == bodies.end() || it->second->id.IsInvalid() || it->second->rigid.type != BodyType3D::Dynamic)
        return nullptr;
    const RigidBody3D* component = registry.try_get<RigidBody3D>(e);
    return component && component->type == BodyType3D::Dynamic ? it->second.get() : nullptr;
}

void PhysicsWorld3D::Impl::sync_forces() {
    JPH::BodyInterface& jolt = bodies_of_jolt();
    std::vector<BodyRecord*> pushed;
    for (const Push& p : pushes) {
        BodyRecord* r = dynamic_body(p.entity);
        if (!r) continue;
        if (p.impulse) {
            if (p.point)
                jolt.AddImpulse(r->id, to_jolt(p.linear), to_jolt(*p.point));
            else
                jolt.AddImpulse(r->id, to_jolt(p.linear));
            continue;
        }
        if (std::find(pushed.begin(), pushed.end(), r) == pushed.end()) pushed.push_back(r);
        r->force += to_jolt(p.linear);
        r->torque += to_jolt(p.angular);
    }
    for (BodyRecord* r : pushed) {
        jolt.AddForceAndTorque(r->id, to_jolt(limit(from_jolt(r->force), kStrongest)),
                               to_jolt(limit(from_jolt(r->torque), kStrongest)));
        r->force = r->torque = JPH::Vec3::sZero();
    }
}

// --- Results -----------------------------------------------------------------

Pose PhysicsWorld3D::Impl::write_place(Entity e, const Pose& world, bool turn) {
    Transform& t = registry.get<Transform>(e);
    const Entity parent = registry.parent(e);
    if (!parent) {
        Pose now = world;
        now.scale = t.scale;
        if (!turn) now.rotation = local_pose(e, t).rotation;
        t.position = now.position;
        if (turn) t.rotation = exact_transform(now).rotation;
        remember_pose(e, t, now);
        return now;
    }
    const Pose above = frame(parent).world;
    Pose local = relative(above, world);
    if (!good(above) || !good(local)) return world;
    local.scale = t.scale;
    if (!turn) local.rotation = local_pose(e, t).rotation;
    t.position = local.position;
    if (turn) t.rotation = exact_transform(local).rotation;
    remember_pose(e, t, local);
    if (e.index < frames.size()) frames[e.index].stamp = 0;
    return combine(above, local);
}

void PhysicsWorld3D::Impl::write_back() {
    ++stamp;
    struct Item {
        std::uint32_t depth;
        Owner* owner;
    };
    std::vector<Item> below;  // with a parent: after all others, parents first
    std::vector<BodyRecord*> followers;

    const auto write_body = [&](BodyRecord& r, bool child) {
        const JPH::Body& body = *body_of(r.id);
        const bool active = body.IsActive();
        const bool moved = active || r.was_active;
        r.was_active = active;
        Transform* t = registry.try_get<Transform>(r.entity);
        RigidBody3D* b = registry.try_get<RigidBody3D>(r.entity);
        if (!t || !b || (!moved && !child)) return;
        Vec3 position = from_jolt(body.GetPosition());
        JPH::Quat rotation = body.GetRotation();
        JPH::Vec3 velocity = body.GetLinearVelocity(), turning = body.GetAngularVelocity();
        const bool broken = !finite(position) || !std::isfinite(rotation.LengthSq()) || !finite(from_jolt(velocity)) ||
                            !finite(from_jolt(turning));
        const Vec3 near = limit(position, kFarthest);
        if (broken || !(near == position)) {
            warn_once(r.entity, broken ? "its movement was not a number any more; it was stopped"
                                       : "it moved too far away; it stays at the edge of the world");
            if (broken) {
                rotation = r.turned;
                velocity = turning = JPH::Vec3::sZero();
                bodies_of_jolt().SetLinearAndAngularVelocity(r.id, velocity, turning);
            }
            position = broken ? r.place.position : near;
            bodies_of_jolt().SetPositionAndRotation(r.id, to_jolt(position), rotation, JPH::EActivation::DontActivate);
        }
        if (moved) {
            b->velocity = r.rigid.velocity = from_jolt(velocity);
            b->angular_velocity = r.rigid.angular_velocity = from_jolt(turning) * (180.0f / kPi);
        }
        const Pose world{position, from_jolt(rotation), r.place.scale};
        if (child) {
            const Pose now = frame(r.entity).world;
            if (!moved && now.position == r.place.position && now.rotation == r.place.rotation) return;
        }
        const bool turn = child || rotation != r.turned;  // else the numbers of the angles stay as they are
        r.turned = rotation;
        r.place = write_place(r.entity, world, turn);
    };
    const auto write_character = [&](CharacterRecord& r) {
        if (!registry.has<Transform>(r.entity)) return;
        Pose world = r.place;
        world.position = from_jolt(r.body->GetPosition());
        r.place = write_place(r.entity, world, false);
    };

    const bool hierarchy = registry.has_hierarchy();
    for (const auto& [e, r] : bodies) {
        const bool child = hierarchy && registry.parent(e);
        if (r->rigid.type == BodyType3D::Static) {
            if (child) followers.push_back(r.get());
        } else if (!r->id.IsInvalid()) {
            if (child)
                below.push_back({0, r.get()});
            else
                write_body(*r, false);
        }
    }
    for (CharacterRecord* r : character_order) {
        if (hierarchy && registry.parent(r->entity))
            below.push_back({0, r});
        else
            write_character(*r);
    }
    if (!below.empty()) {
        for (Item& item : below) {
            for (Entity up = registry.parent(item.owner->entity); up; up = registry.parent(up))
                ++item.depth;
        }
        std::sort(below.begin(), below.end(), [](const Item& a, const Item& b) {
            return a.depth != b.depth ? a.depth < b.depth : before(a.owner->entity, b.owner->entity);
        });
        for (const Item& item : below) {
            if (item.owner->kind == Owner::Kind::Body)
                write_body(static_cast<BodyRecord&>(*item.owner), true);
            else
                write_character(static_cast<CharacterRecord&>(*item.owner));
        }
    }
    // Colliders that do not move by themselves go with their parent at once, not only in the next step.
    std::sort(followers.begin(), followers.end(),
              [](const BodyRecord* a, const BodyRecord* b) { return before(a->entity, b->entity); });
    for (BodyRecord* r : followers) {
        if (registry.has<Transform>(r->entity)) place_body(*r, usable(r->entity, frame(r->entity).world, r->place));
    }
}

void PhysicsWorld3D::Impl::step(float dt) {
    events.clear();
    sync();
    const bool runs = dt > 0.0f && std::isfinite(dt);
    if (!runs) {
        events.swap(late_ends);
        return;
    }
    dt = std::min(dt, 1.0f);
    sync_forces();
    move_characters(dt);
    pushes.clear();
    note_sleeping();
    // Jolt wants steps of at most 1/60 second.
    const int parts = std::clamp(static_cast<int>(std::ceil(dt * 60.0f - 0.01f)), 1, 60);
    const JPH::EPhysicsUpdateError error = system->Update(dt, parts, memory.get(), &jobs);
    if (error != JPH::EPhysicsUpdateError::None && !warned_full) {
        warned_full = true;
        log::error("physics: too many contacts at the same time; some bodies will fall through others");
    }
    write_back();
    collect_contacts();
    events.insert(events.end(), late_ends.begin(), late_ends.end());
    late_ends.clear();
    collect_sensors();
    // Ends first: something that leaves one area and enters another does so in this order.
    std::stable_partition(events.begin(), events.end(),
                          [](const ContactEvent3D& e) { return e.kind == ContactEvent3D::Kind::End; });
}

// --- Public functions ----------------------------------------------------------

PhysicsWorld3D::PhysicsWorld3D(Registry& registry, AssetManager& assets, JobSystem& jobs, Vec3 gravity) {
    start_jolt();
    impl_ = std::make_unique<Impl>(registry, assets, jobs, gravity);
}
PhysicsWorld3D::~PhysicsWorld3D() = default;

void PhysicsWorld3D::step(float dt) {
    MAZE_PROFILE_SCOPE("physics");
    impl_->step(dt);
}

std::span<const ContactEvent3D> PhysicsWorld3D::contacts() const { return impl_->events; }

void PhysicsWorld3D::apply_impulse(Entity e, Vec3 impulse) {
    Impl& w = *impl_;
    if (!finite(impulse)) return w.warn_once(e, "an impulse that is not a number was ignored");
    impulse = limit(impulse, kStrongest);
    if (CharacterController3D* c = w.registry.try_get<CharacterController3D>(e)) {
        c->velocity =
            shorter(shorter(c->velocity, kFastest) + impulse / sane(c->mass, 1.0e-3f, 1.0e6f, 70.0f), kFastest);
    } else if (const BodyRecord* r = w.dynamic_body(e)) {
        RigidBody3D& b = w.registry.get<RigidBody3D>(e);
        b.velocity = shorter(shorter(b.velocity, kFastest) + impulse / r->mass, kFastest);
    } else if (w.registry.has<RigidBody3D>(e)) {
        w.pushes.push_back({e, impulse, {}, true, std::nullopt});
    }
}

void PhysicsWorld3D::apply_impulse_at(Entity e, Vec3 impulse, Vec3 point) {
    Impl& w = *impl_;
    if (!finite(impulse) || !finite(point)) return w.warn_once(e, "an impulse that is not a number was ignored");
    if (w.registry.has<CharacterController3D>(e)) return apply_impulse(e, impulse);  // it does not turn
    impulse = limit(impulse, kStrongest);
    point = limit(point, kQueryEdge);
    if (const BodyRecord* r = w.dynamic_body(e)) {
        apply_impulse(e, impulse);
        const JPH::Body& body = *w.body_of(r->id);
        const JPH::Vec3 arm = to_jolt(point) - body.GetCenterOfMassPosition();
        const Vec3 turn = from_jolt(body.GetInverseInertia().Multiply3x3(arm.Cross(to_jolt(impulse))));
        RigidBody3D& b = w.registry.get<RigidBody3D>(e);
        b.angular_velocity = shorter(shorter(b.angular_velocity, kFastestTurn) + turn * (180.0f / kPi), kFastestTurn);
    } else if (w.registry.has<RigidBody3D>(e)) {
        w.pushes.push_back({e, impulse, {}, true, point});
    }
}

void PhysicsWorld3D::apply_force(Entity e, Vec3 force) {
    if (!finite(force)) return impl_->warn_once(e, "a force that is not a number was ignored");
    impl_->pushes.push_back({e, limit(force, kStrongest), {}, false, std::nullopt});
}

void PhysicsWorld3D::apply_torque(Entity e, Vec3 torque) {
    if (!finite(torque)) return impl_->warn_once(e, "a torque that is not a number was ignored");
    impl_->pushes.push_back({e, {}, limit(torque, kStrongest), false, std::nullopt});
}

float PhysicsWorld3D::mass(Entity e) const {
    if (const BodyRecord* r = impl_->dynamic_body(e)) return r->mass;
    const auto it = impl_->characters.find(e);
    return it != impl_->characters.end() ? it->second->body->GetMass() : 0.0f;
}

void PhysicsWorld3D::set_gravity(Vec3 gravity) {
    if (!finite(gravity)) return;
    Impl& w = *impl_;
    gravity = limit(gravity, kFastest);
    if (gravity == w.gravity) return;
    w.gravity = gravity;
    w.system->SetGravity(to_jolt(gravity));
    const auto moves = [](Entity, const BodyRecord& r) {
        return r.rigid.type == BodyType3D::Dynamic && !r.id.IsInvalid();
    };
    for (const Entity e : find_all(w.bodies, moves))
        w.bodies_of_jolt().ActivateBody(w.bodies.at(e)->id);
}

Vec3 PhysicsWorld3D::gravity() const { return impl_->gravity; }

}  // namespace maze

#pragma once
// The inside of PhysicsWorld3D. world.cpp: components to Jolt and back. characters.cpp, contacts.cpp (and sensors),
// queries.cpp (and debug lines).
#include "jolt.hpp"
// First Jolt.h.
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/SimShapeFilter.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/physics3d/physics_world.hpp"
#include "shapes.hpp"

namespace maze {

// In metres, kilograms and seconds.
constexpr float kFarthest = 40'000.0f;        // position; a float is exact to 4 millimetres there
constexpr float kFastest = 5'000.0f;
constexpr float kFastestTurn = 10'000.0f;     // degrees per second; a faster turn is more than half a turn per step
constexpr float kStrongest = 1.0e12f;         // force, torque and impulse
constexpr float kQueryEdge = 100'000.0f;      // nothing is further out: rays are cut here

// Which layers a collider is in and collides with.
struct LayerSet {
    std::uint64_t in = 0;
    std::uint64_t with = 0;
    auto operator<=>(const LayerSet&) const = default;
};
constexpr bool accept(LayerSet a, LayerSet b) { return (a.in & b.with) != 0 && (b.in & a.with) != 0; }

// Jolt's ObjectLayer: what a body is, and the place of its LayerSet in LayerTable.
enum class LayerKind : JPH::ObjectLayer { Static, Moving, Sensor };
constexpr JPH::ObjectLayer kLayerKinds = 4;
constexpr LayerKind kind_of(JPH::ObjectLayer layer) { return static_cast<LayerKind>(layer % kLayerKinds); }

class LayerTable final : public JPH::BroadPhaseLayerInterface,
                         public JPH::ObjectVsBroadPhaseLayerFilter,
                         public JPH::ObjectLayerPairFilter {
public:
    JPH::ObjectLayer layer_of(LayerKind kind, LayerSet set);
    LayerSet set_of(JPH::ObjectLayer layer) const { return sets_[layer / kLayerKinds]; }
    std::uint64_t bit(const std::string& name);
    LayerSet set_of(const std::string& layer, const std::vector<std::string>& collides_with);
    std::uint64_t mask_of(const std::vector<std::string>& names) const;  // of a query; empty: all

    JPH::uint GetNumBroadPhaseLayers() const override { return 3; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return JPH::BroadPhaseLayer(static_cast<JPH::uint8>(kind_of(layer)));
    }
    // In the simulation. Sensors do not take part in it.
    bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override;
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override;

private:
    std::vector<LayerSet> sets_;
    std::map<LayerSet, JPH::ObjectLayer> index_;
    std::unordered_map<std::string, std::uint64_t> bits_;
    bool too_many_ = false;
};

// What the user data of Jolt's bodies points to.
struct Owner {
    enum class Kind : std::uint8_t { Body, Sensor, Character };
    Kind kind = Kind::Body;
    Entity entity;
    JPH::BodyID id;  // invalid: there are too many bodies

    explicit Owner(Kind k) : kind(k) {}
    Owner(const Owner&) = delete;
    Owner& operator=(const Owner&) = delete;
};

// A collider as it was when the body was made.
struct Part {
    Entity entity;
    Collider3D collider;
    Pose place;                 // of the entity relative to the body, with its scale in the world
    std::uint32_t version = 0;  // of the model
};

// A part that blocks. Jolt's sub shape index is the place in BodyRecord::solids.
struct Solid {
    Entity entity;
    Form form;
    LayerSet layers;
    float friction = 0.0f;
    float restitution = 0.0f;
};

struct BodyRecord : Owner {
    BodyRecord() : Owner(Kind::Body) {}
    std::vector<Part> parts;    // also the sensors, which give the mass of a body without other colliders
    std::vector<Solid> solids;
    JPH::RefConst<JPH::Shape> shape;  // of all solids
    bool mixed = false;         // solids with different layers

    // Values that Jolt has now.
    RigidBody3D rigid;          // type Static when the entity has no RigidBody3D
    bool component = false;     // it has one
    Pose place;                 // what the entity's Transform gave after the last step
    JPH::Quat turned = JPH::Quat::sIdentity();
    float mass = 0.0f;
    bool was_active = false;
    JPH::Vec3 force = JPH::Vec3::sZero(), torque = JPH::Vec3::sZero();  // for the next step
    std::uint64_t seen = 0;     // sync that last found the entity
};

struct SensorRecord : Owner {
    SensorRecord() : Owner(Kind::Sensor) {}
    Part part;
    Entity base;                // `part.place` and `form` are relative to this: the body, or the entity itself
    Form form;
    LayerSet layers;
    JPH::Vec3 position = JPH::Vec3::sZero(), before = JPH::Vec3::sZero();  // now, and at the start of the step
    JPH::Quat rotation = JPH::Quat::sIdentity(), rotation_before = JPH::Quat::sIdentity();
    std::vector<Entity> inside;  // sorted
    std::uint64_t seen = 0;
};

using Pair = std::pair<Entity, Entity>;  // lower index first
bool before(Entity a, Entity b);
bool before(const Pair& a, const Pair& b);
Pair make_pair_of(Entity a, Entity b);
struct PairHash {
    std::size_t operator()(const Pair& p) const noexcept;
};

struct CharacterRecord : Owner {
    CharacterRecord() : Owner(Kind::Character) {}
    JPH::Ref<JPH::CharacterVirtual> body;
    CharacterController3D settings;
    float radius = 0.0f, height = 0.0f;  // that it has now, with the scale of the entity
    float padding = 0.0f;
    LayerSet layers;
    Pose place;
    bool grounded = false;                   // it stands, at the end of the last step
    JPH::Vec3 carried = JPH::Vec3::sZero();  // horizontal velocity that is not the script's: of a platform it left, or
        // from sliding down steep ground
    JPH::Vec3 moving = JPH::Vec3::sZero();  // velocity in the world at the start of its move
    std::vector<Pair> touching;  // sorted
    std::uint64_t seen = 0;
};

// Contacts between two sub shapes, as Jolt names them.
struct ContactKey {
    std::uint32_t body1 = 0, shape1 = 0, body2 = 0, shape2 = 0;
    auto operator<=>(const ContactKey&) const = default;
};
struct ContactKeyHash {
    std::size_t operator()(const ContactKey& k) const noexcept;
};
struct Touch {
    Pair pair;
    Vec3 point, normal;  // from pair.first to pair.second
    float speed = 0.0f;
};
struct ContactNews {
    ContactKey key;
    bool added = false;
    Touch touch;  // when added
};

// Called by several threads during a step.
class ContactCollector final : public JPH::ContactListener, public JPH::SimShapeFilter {
public:
    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold,
                        JPH::ContactSettings& settings) override;
    void OnContactPersisted(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold,
                            JPH::ContactSettings& settings) override;
    void OnContactRemoved(const JPH::SubShapeIDPair& pair) override;
    // For bodies whose colliders have different layers.
    bool ShouldCollide(const JPH::Body& a, const JPH::Shape* shape_a, const JPH::SubShapeID& id_a, const JPH::Body& b,
                       const JPH::Shape* shape_b, const JPH::SubShapeID& id_b) const override;

    std::vector<ContactNews> news;  // in the order of time for each key, else in any order

private:
    std::mutex mutex_;
};

struct PhysicsWorld3D::Impl {
    Impl(Registry& r, AssetManager& a, JobSystem& j, Vec3 g);
    ~Impl();

    void step(float dt);

    // --- world.cpp
    // Where an entity is, and what it belongs to. Worked out once per stamp.
    struct Frame {
        std::uint64_t stamp = 0;
        std::uint32_t depth = 0;
        Entity body;  // nearest one upwards with a RigidBody3D
        Entity character;  // the same with a CharacterController3D
        Pose world;
        Pose relative;  // to `body`: without its position and rotation, but with its scale
    };
    struct CachedPose {
        Transform transform;
        Pose pose;
        bool valid = false;
    };
    const Frame& frame(Entity e);
    const Pose& local_pose(Entity e, const Transform& t);
    void remember_pose(Entity e, const Transform& t, const Pose& pose);
    void warn_once(Entity e, std::string_view what);

    void create_system();
    void sync();
    void sync_bodies();
    void sync_sensors();
    void sync_forces();
    bool clean(Entity e, Transform& t);
    Pose usable(Entity e, const Pose& world, const Pose& last);
    static RigidBody3D usable(const RigidBody3D& b);
    void make_body(BodyRecord& r, const Pose& place);
    void drop_body(Owner& r);
    void apply_settings(BodyRecord& r, const RigidBody3D& now, bool fresh);
    void place_body(BodyRecord& r, const Pose& place);
    bool make_sensor(SensorRecord& r);
    void wake_around(const JPH::Body& body);
    void write_back();
    // Sets the Transform so that the entity is at `world`, and returns what it will be read as. Without `turn`, the
    // numbers of the rotation stay.
    Pose write_place(Entity e, const Pose& world, bool turn);
    void place_sensors(bool start);
    BodyRecord* dynamic_body(Entity e);

    // --- characters.cpp
    void sync_characters();
    void drop_character(Entity e);
    void move_characters(float dt);
    void move_character(CharacterRecord& r, float dt);
    bool ground_below(const CharacterRecord& r, float distance);

    // --- contacts.cpp
    struct PairState {
        int touching = 0;  // sub shapes, and one more for a character
        bool reported = false;
        bool changed = false;  // in `changes`
        Vec3 point, normal;
        float speed = 0.0f;
    };
    PairState& change(const Pair& pair);
    void touch(const Touch& t);
    void leave(const Pair& pair);
    void note_sleeping();
    void collect_contacts();
    void collect_sensors();
    std::vector<Entity> find_inside(const SensorRecord& r);
    void end_sensor(SensorRecord& r);

    // --- queries.cpp
    // The collider that a sub shape belongs to; nullptr when the body is not in `mask`, ignored or destroyed.
    struct Found {
        Entity entity;
        const Solid* solid = nullptr;
    };
    std::optional<Found> visible(const JPH::Body& body, const JPH::SubShapeID& id, std::uint64_t mask,
                                 const QueryFilter3D& filter) const;
    bool alive(Entity e) const;
    std::vector<Entity> overlap(const JPH::Shape& shape, JPH::Vec3Arg position, JPH::QuatArg rotation,
                                const QueryFilter3D& filter) const;
    void warn_bad_query() const;

    const JPH::Body* body_of(JPH::BodyID id) const { return system->GetBodyLockInterfaceNoLock().TryGetBody(id); }
    JPH::BodyInterface& bodies_of_jolt() { return system->GetBodyInterfaceNoLock(); }

    Registry& registry;
    AssetManager& assets;
    JobSystem& engine_jobs;
    Vec3 gravity;

    JoltJobs jobs;
    std::unique_ptr<JPH::TempAllocator> memory;
    LayerTable layers;
    ContactCollector collector;
    ShapeMaker shapes;
    std::unique_ptr<JPH::PhysicsSystem> system;

    std::unordered_map<Entity, std::unique_ptr<BodyRecord>> bodies;
    std::unordered_map<Entity, std::unique_ptr<SensorRecord>> sensors;
    std::unordered_map<Entity, std::unique_ptr<CharacterRecord>> characters;
    std::vector<CharacterRecord*> character_order;  // by entity
    std::vector<SensorRecord*> sensor_order;
    std::uint64_t sync_count = 0;
    std::uint32_t created = 0;  // bodies since the system was made
    std::uint32_t added = 0;  // since the broad phase was put in order
    int mixed_bodies = 0;

    std::vector<Frame> frames;  // by entity index
    std::uint64_t stamp = 1;
    std::vector<CachedPose> poses;

    std::unordered_map<ContactKey, Pair, ContactKeyHash> touches;
    std::vector<ContactKey> sleeping;  // touches of bodies that sleep, which Jolt reports as ended
    std::vector<ContactKey> woken;  // of `sleeping`, awake at the start of the step
    std::unordered_set<std::uint32_t> dropped;  // Jolt's bodies that were removed since the last step
    std::unordered_map<Pair, PairState, PairHash> pairs;
    std::vector<Pair> changes;
    std::vector<ContactEvent3D> late_ends;  // of sensors that were removed
    std::vector<ContactEvent3D> events;

    struct Push {
        Entity entity;
        Vec3 linear, angular;  // of a force; for an impulse only linear
        bool impulse = false;
        std::optional<Vec3> point;
    };
    std::vector<Push> pushes;
    std::unordered_set<Entity> warned;
    bool warned_full = false, warned_many = false;
    mutable bool warned_query = false;
};

// Which solid of the body a sub shape is in; nullptr for a body without solids. Not for the ID of the whole body: that of
// a last part can have the same bits.
const Solid* solid_of(const BodyRecord& r, const JPH::SubShapeID& id);
inline Owner* owner_of(const JPH::Body& body) { return reinterpret_cast<Owner*>(body.GetUserData()); }

}  // namespace maze

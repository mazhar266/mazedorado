#include "maze/physics2d/physics_world.hpp"

#include <box2d/box2d.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/log.hpp"
#include "maze/core/profiler.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/render2d/components.hpp"
#include "maze/render2d/renderer.hpp"
#include "maze/render2d/tilemap.hpp"
#include "tile_shapes.hpp"

namespace maze {

namespace {

constexpr std::uint64_t kAllLayers = ~std::uint64_t{0};
constexpr float kSmallest = 0.01f;     // meters; Box2D cannot use thinner shapes

// Box2D stops debug builds when something is more than 100 km away or not a number, and gives nonsense in others.
// These limits keep far away from that. In meters, kilograms and seconds.
constexpr float kFarthest = 40'000.0f;        // position of a body, and size of a tilemap
constexpr float kLargest = 10'000.0f;         // half size and offset of a collider
constexpr float kFastest = 100'000.0f;        // Box2D itself goes down to 400
constexpr float kFastestTurn = 1'000'000.0f;  // degrees
constexpr float kStrongest = 1.0e9f;          // force
constexpr float kDensest = 1.0e6f;
constexpr float kQueryEdge = 80'000.0f;       // nothing is further out: rays and boxes are cut here
constexpr std::size_t kMostTileCorners = 1'000'000;

enum class ShapeRole : std::uint8_t {
    Solid,         // a collider
    Sensor,
    TileEdge,      // chain that stops bodies
    TileInside     // rectangle that queries and sensors find; bodies pass through it
};

// What Box2D's user data points to.
struct ShapeOwner {
    Entity entity;
    ShapeRole role = ShapeRole::Solid;
};

bool finite(Vec2 v) { return std::isfinite(v.x) && std::isfinite(v.y); }
float sane(float v, float low, float high) { return std::isfinite(v) ? std::clamp(v, low, high) : std::max(low, 0.0f); }
float limit(float v, float most) { return std::clamp(v, -most, most); }
Vec2 limit(Vec2 v, float most) { return {limit(v.x, most), limit(v.y, most)}; }
bool within(Vec2 v, float most) { return std::abs(v.x) <= most && std::abs(v.y) <= most; }  // false for NaN

bool good(const Collider& c) {
    return finite(c.size) && finite(c.offset) && std::isfinite(c.density) && std::isfinite(c.friction) &&
           std::isfinite(c.restitution);
}
// Without values that are not numbers; such a size becomes 0, so there is no shape.
Collider cleaned(Collider c) {
    if (!finite(c.size)) c.size = {};
    if (!finite(c.offset)) c.offset = {};
    if (!std::isfinite(c.density)) c.density = 1.0f;
    if (!std::isfinite(c.friction)) c.friction = 0.0f;
    if (!std::isfinite(c.restitution)) c.restitution = 0.0f;
    return c;
}
float density_of(const Collider& c) { return c.density > 0.0f ? sane(c.density, 1.0e-6f, kDensest) : 0.0f; }

// Collider in meters, with the scale of the entity applied.
struct Form {
    ColliderShape shape = ColliderShape::Box;     // capsules with the length 0 become circles
    b2Vec2 center{0.0f, 0.0f};
    b2Vec2 half{0.0f, 0.0f};                      // box
    b2Vec2 p1{0.0f, 0.0f}, p2{0.0f, 0.0f};        // ends of a capsule
    float radius = 0.0f;
    bool valid = false;
    bool limited = false;                         // it was too large

    float area() const {
        if (!valid) return 0.0f;
        if (shape == ColliderShape::Box) return 4.0f * half.x * half.y;
        const float length = b2Distance(p1, p2);
        return kPi * radius * radius + (shape == ColliderShape::Capsule ? 2.0f * radius * length : 0.0f);
    }
};

Form make_form(const Collider& c, Vec2 scale, float per_unit) {
    Form f;
    const Vec2 full{std::abs(c.size.x * scale.x) * per_unit, std::abs(c.size.y * scale.y) * per_unit};
    const Vec2 middle{c.offset.x * scale.x * per_unit, c.offset.y * scale.y * per_unit};
    if (std::isnan(full.x) || std::isnan(full.y) || std::isnan(middle.x) || std::isnan(middle.y)) return f;
    const Vec2 size = limit(full, 2.0f * kLargest), center = limit(middle, kLargest);
    f.limited = size != full || center != middle;
    f.center = {center.x, center.y};
    f.shape = c.shape;
    if (!(size.x > 0.0f) || (c.shape != ColliderShape::Circle && !(size.y > 0.0f))) return f;
    f.valid = true;
    f.half = {std::max(size.x * 0.5f, kSmallest), std::max(size.y * 0.5f, kSmallest)};
    f.p1 = f.p2 = f.center;
    if (c.shape == ColliderShape::Circle) {
        f.radius = f.half.x;
    } else if (c.shape == ColliderShape::Capsule) {
        f.radius = std::min(f.half.x, f.half.y);
        const b2Vec2 end{f.half.x - f.radius, f.half.y - f.radius};
        if (std::max(end.x, end.y) < kSmallest) {
            f.shape = ColliderShape::Circle;
        } else {
            f.p1 = b2Sub(f.center, end);
            f.p2 = b2Add(f.center, end);
        }
    }
    return f;
}

float body_mass(const Collider& c, Vec2 scale, float per_unit) {
    return density_of(c) * make_form(c, scale, per_unit).area();
}

struct BodyRecord {
    b2BodyId body = b2_nullBodyId;
    b2ShapeId shape = b2_nullShapeId;
    ShapeOwner owner;
    Form form;

    // Values that Box2D has now.
    Collider collider;
    RigidBody rigid;              // type Static when the entity has no RigidBody
    Vec2 position;
    float rotation = 0.0f;
    Vec2 scale{1.0f, 1.0f};

    b2Transform before = b2Transform_identity;    // at the start of the step, for fast sensors
    std::vector<Entity> inside;                   // sensors: what is in it, sorted
    b2Vec2 force{0.0f, 0.0f};                     // for the next step
    std::uint64_t seen = 0;                       // sync that last found the entity
};

struct MapRecord {
    b2BodyId body = b2_nullBodyId;
    ShapeOwner edge, inner;
    Tilemap settings;
    std::shared_ptr<const TilemapData> map;
    std::vector<std::vector<Vec2>> outlines;      // for debug_draw, in world units from the entity
    Vec2 position;
    Vec2 scale{1.0f, 1.0f};
    std::uint64_t seen = 0;
};

using Pair = std::pair<Entity, Entity>;           // lower index first
struct PairHash {
    std::size_t operator()(const Pair& p) const noexcept {
        const std::size_t a = std::hash<Entity>{}(p.first), b = std::hash<Entity>{}(p.second);
        return a ^ (b + 0x9e3779b97f4a7c15ull + (a << 6) + (a >> 2));
    }
};
struct PairState {
    int touching = 0;                             // shapes; a tilemap has many
    bool reported = false;
    bool changed = false;                         // in `changes_`
    Vec2 point;
    Vec2 normal;                                  // from first to second
};

bool before(Entity a, Entity b) { return a.index != b.index ? a.index < b.index : a.generation < b.generation; }
Pair make_pair_of(Entity a, Entity b) { return before(a, b) ? Pair{a, b} : Pair{b, a}; }

b2BodyType to_box2d(BodyType t) {
    switch (t) {
    case BodyType::Static: return b2_staticBody;
    case BodyType::Kinematic: return b2_kinematicBody;
    case BodyType::Dynamic: break;
    }
    return b2_dynamicBody;
}

}  // namespace

struct PhysicsWorld::Impl {
    Impl(Registry& r, AssetManager& a, const PhysicsConfig& c) : registry(r), assets(a), config(c) {
        if (!(config.units_per_meter >= 0.001f && config.units_per_meter <= 1.0e6f)) {
            log::error("physics: units_per_meter must be from 0.001 to 1000000; using 32");
            config.units_per_meter = 32.0f;
        }
        config.substeps = std::clamp(config.substeps, 1, 64);
        per_unit = 1.0f / config.units_per_meter;
        b2WorldDef def = b2DefaultWorldDef();
        if (!finite(config.gravity)) {
            log::error("physics: the gravity is not a number; using none");
            config.gravity = {};
        }
        def.gravity = limited_meters(config.gravity, kFastest);
        world = b2CreateWorld(&def);
        removed.push_back(registry.on_remove<Collider>([this](Registry&, Entity e) { remove_body(e); }));
        removed.push_back(registry.on_remove<Tilemap>([this](Registry&, Entity e) { remove_map(e); }));
        removed.push_back(registry.on_remove<Transform>([this](Registry&, Entity e) {
            remove_body(e);
            remove_map(e);
        }));
    }
    ~Impl() {
        removed.clear();
        b2DestroyWorld(world);
    }

    // --- Units ---------------------------------------------------------------

    b2Vec2 meters(Vec2 v) const { return {v.x * per_unit, v.y * per_unit}; }
    Vec2 units(b2Vec2 v) const { return {v.x * config.units_per_meter, v.y * config.units_per_meter}; }

    b2Vec2 limited_meters(Vec2 v, float most) const {
        const Vec2 m = limit(v * per_unit, most);
        return {m.x, m.y};
    }

    // Once per entity, because a script may do the same thing again in every step.
    void warn_once(Entity e, std::string_view what) {
        if (warned.insert(e).second) log::warn("physics: entity {}: {}", e.index, what);
    }

    // --- Layers --------------------------------------------------------------

    std::uint64_t layer_bit(const std::string& name) {
        if (const auto it = layers.find(name); it != layers.end()) return it->second;
        if (layers.size() >= 64) {
            if (!too_many_layers)
                log::error("physics: more than 64 collision layers; '{}' acts like the last one", name);
            too_many_layers = true;
            return std::uint64_t{1} << 63;
        }
        return layers[name] = std::uint64_t{1} << layers.size();
    }

    b2Filter filter_of(const Collider& c) {
        b2Filter f = b2DefaultFilter();
        f.categoryBits = layer_bit(c.layer);
        f.maskBits = c.collides_with.empty() ? kAllLayers : 0;
        for (const std::string& name : c.collides_with)
            f.maskBits |= layer_bit(name);
        return f;
    }

    b2QueryFilter filter_of(const QueryFilter& q) const {
        b2QueryFilter f{kAllLayers, q.layers.empty() ? kAllLayers : 0};
        for (const std::string& name : q.layers) {
            if (const auto it = layers.find(name); it != layers.end()) f.maskBits |= it->second;
        }
        return f;
    }

    // --- Removal -------------------------------------------------------------

    // Box2D reports the contacts of a destroyed shape after the next step, when the shape is gone. `owners`
    // remembers whose it was until then.
    void retire(b2ShapeId shape) { retired.push_back(b2StoreShapeId(shape)); }

    void end_sensor(BodyRecord& r) {
        for (const Entity other : r.inside)
            late_ends.push_back(sensor_event(ContactEvent::Kind::End, r.owner.entity, other));
        r.inside.clear();
    }

    void remove_shape(BodyRecord& r) {
        if (B2_IS_NULL(r.shape)) return;
        end_sensor(r);
        retire(r.shape);
        b2DestroyShape(r.shape, false);
        r.shape = b2_nullShapeId;
    }

    void remove_body(Entity e) {
        warned.erase(e);
        const auto it = bodies.find(e);
        if (it == bodies.end()) return;
        remove_shape(it->second);
        b2DestroyBody(it->second.body);
        bodies.erase(it);
    }

    void remove_map(Entity e) {
        warned.erase(e);
        const auto it = maps.find(e);
        if (it == maps.end()) return;
        clear_map(it->second);
        maps.erase(it);
    }

    void clear_map(MapRecord& r) {
        if (B2_IS_NULL(r.body)) return;
        std::vector<b2ShapeId> shapes(static_cast<std::size_t>(b2Body_GetShapeCount(r.body)));
        b2Body_GetShapes(r.body, shapes.data(), static_cast<int>(shapes.size()));
        for (const b2ShapeId s : shapes)
            retire(s);
        b2DestroyBody(r.body);
        r.body = b2_nullBodyId;
        r.outlines.clear();
    }

    // --- Components to Box2D -------------------------------------------------

    // Box2D works out the inertia about the origin of the body and then moves it to the center of mass. For a small
    // shape far from the origin nothing exact is left of it, so the wrapper sets the mass of such a body itself.
    static bool far_out(const Form& f) {
        const float extent = f.shape == ColliderShape::Box ? std::max(f.half.x, f.half.y) : f.radius;
        return b2Length(f.center) > 100.0f * extent;
    }
    static float shape_density(const BodyRecord& r, const Collider& c) {
        return far_out(r.form) ? 0.0f : density_of(c);
    }
    // Needed after every change that makes Box2D add up the masses again.
    static void set_far_mass(const BodyRecord& r) {
        if (B2_IS_NULL(r.shape) || r.rigid.type != BodyType::Dynamic || !far_out(r.form)) return;
        const float density = density_of(r.collider);
        const Form& f = r.form;
        b2MassData data;
        if (f.shape == ColliderShape::Box) {
            const b2Polygon box = b2MakeBox(f.half.x, f.half.y);
            data = b2ComputePolygonMass(&box, density);
        } else if (f.shape == ColliderShape::Circle) {
            const b2Circle circle{{0.0f, 0.0f}, f.radius};
            data = b2ComputeCircleMass(&circle, density);
        } else {
            const b2Capsule capsule{b2Sub(f.p1, f.center), b2Sub(f.p2, f.center), f.radius};
            data = b2ComputeCapsuleMass(&capsule, density);
        }
        data.center = f.center;
        if (r.rigid.fixed_rotation) data.rotationalInertia = 0.0f;
        b2Body_SetMassData(r.body, data);
    }

    void make_shape(BodyRecord& r) {
        r.form = make_form(r.collider, r.scale, per_unit);
        r.owner.role = r.collider.sensor ? ShapeRole::Sensor : ShapeRole::Solid;
        if (!r.form.valid) {
            log::warn("physics: the collider of entity {} has no size and is ignored", r.owner.entity.index);
            return;
        }
        if (r.form.limited) warn_once(r.owner.entity, "the collider is too large; it was limited");
        b2ShapeDef def = b2DefaultShapeDef();
        def.userData = &r.owner;
        def.density = shape_density(r, r.collider);
        def.material.friction = std::max(r.collider.friction, 0.0f);
        def.material.restitution = std::max(r.collider.restitution, 0.0f);
        def.filter = filter_of(r.collider);
        def.isSensor = r.collider.sensor;  // sensors are handled in find_inside
        def.enableContactEvents = true;
        def.invokeContactCreation = true;  // a new wall also stops bodies that do not move
        def.updateBodyMass = true;
        const Form& f = r.form;
        switch (f.shape) {
        case ColliderShape::Box: {
            const b2Polygon box = b2MakeOffsetBox(f.half.x, f.half.y, f.center, b2Rot_identity);
            r.shape = b2CreatePolygonShape(r.body, &def, &box);
            break;
        }
        case ColliderShape::Circle: {
            const b2Circle circle{f.center, f.radius};
            r.shape = b2CreateCircleShape(r.body, &def, &circle);
            break;
        }
        case ColliderShape::Capsule: {
            const b2Capsule capsule{f.p1, f.p2, f.radius};
            r.shape = b2CreateCapsuleShape(r.body, &def, &capsule);
            break;
        }
        }
        set_far_mass(r);
        owners[b2StoreShapeId(r.shape)] = r.owner;
        if (!r.collider.sensor) wake_neighbours(r.body);
    }

    // Bodies that sleep do not notice when the game adds, moves or changes something that touches them.
    void wake_neighbours(b2BodyId body) const {
        if (b2Body_GetShapeCount(body) == 0) return;
        constexpr float kMargin = 0.05f;
        b2AABB area = b2Body_ComputeAABB(body);
        area.lowerBound = b2Sub(area.lowerBound, {kMargin, kMargin});
        area.upperBound = b2Add(area.upperBound, {kMargin, kMargin});
        std::vector<b2BodyId> found;
        b2World_OverlapAABB(
            world, area, b2DefaultQueryFilter(),
            [](b2ShapeId shape, void* data) {
                static_cast<std::vector<b2BodyId>*>(data)->push_back(b2Shape_GetBody(shape));
                return true;
            },
            &found);
        for (const b2BodyId other : found) {
            if (b2Body_GetType(other) == b2_dynamicBody) b2Body_SetAwake(other, true);
        }
    }

    // A little more than the limits, because of rounding in the change of units.
    bool good(const Transform& t, const RigidBody& b) const {
        return within(t.position.xy() * per_unit, kFarthest * 1.001f) && finite(t.scale.xy()) &&
               std::isfinite(t.rotation.z) && within(b.velocity * per_unit, kFastest * 1.001f) &&
               std::abs(b.angular_velocity) <= kFastestTurn;
    }

    // Puts back the last good values for "not a number" and infinity, and limits what is too large.
    void repair(BodyRecord& r, Transform& t, RigidBody* b) {
        warn_once(r.owner.entity, "the position, scale or velocity is too large or not a number; it was limited");
        const Vec2 position = limit(finite(t.position.xy()) ? t.position.xy() : r.position, farthest());
        t.position.x = position.x;
        t.position.y = position.y;
        if (!std::isfinite(t.rotation.z)) t.rotation.z = r.rotation;
        if (!finite(t.scale.xy())) {
            t.scale.x = r.scale.x;
            t.scale.y = r.scale.y;
        }
        if (!b) return;
        const Vec2 last = finite(r.rigid.velocity) ? r.rigid.velocity : Vec2{};
        b->velocity = limit(finite(b->velocity) ? b->velocity : last, kFastest * config.units_per_meter);
        b->angular_velocity = sane(b->angular_velocity, -kFastestTurn, kFastestTurn);
    }
    float farthest() const { return kFarthest * config.units_per_meter; }

    static float gravity_scale_of(const RigidBody& b) {
        return std::isfinite(b.gravity_scale) ? limit(b.gravity_scale, 1.0e4f) : 0.0f;
    }

    void apply_settings(BodyRecord& r, const RigidBody& now) {
        const RigidBody& old = r.rigid;
        if (now.type != old.type) b2Body_SetType(r.body, to_box2d(now.type));
        if (now.fixed_rotation != old.fixed_rotation) b2Body_SetFixedRotation(r.body, now.fixed_rotation);
        if (now.bullet != old.bullet) b2Body_SetBullet(r.body, now.bullet);
        if (now.linear_damping != old.linear_damping)
            b2Body_SetLinearDamping(r.body, sane(now.linear_damping, 0.0f, 1.0e6f));
        if (now.angular_damping != old.angular_damping)
            b2Body_SetAngularDamping(r.body, sane(now.angular_damping, 0.0f, 1.0e6f));
        if (now.gravity_scale != old.gravity_scale) {
            b2Body_SetGravityScale(r.body, gravity_scale_of(now));
            if (now.type != BodyType::Static) b2Body_SetAwake(r.body, true);
        }
        if (now.type != BodyType::Static) {
            if (now.velocity != old.velocity || now.type != old.type) {
                b2Body_SetLinearVelocity(r.body, meters(now.velocity));
                b2Body_SetAwake(r.body, true);
            }
            if (now.angular_velocity != old.angular_velocity || now.type != old.type) {
                b2Body_SetAngularVelocity(r.body, to_radians(now.angular_velocity));
                b2Body_SetAwake(r.body, true);
            }
        }
        const bool new_mass = now.type != old.type || now.fixed_rotation != old.fixed_rotation;
        r.rigid = now;
        if (new_mass) set_far_mass(r);
    }

    Collider usable(Entity e, const Collider& c) {
        if (maze::good(c)) return c;
        warn_once(e, "the collider has a value that is not a number");
        return cleaned(c);
    }

    void create_body(Entity e, const Collider& collider, const RigidBody& rigid, Transform& t, RigidBody* component) {
        BodyRecord& r = bodies[e];
        r.owner.entity = e;
        r.seen = sync_count;
        r.collider = usable(e, collider);
        RigidBody start = rigid;
        if (!good(t, rigid)) {
            repair(r, t, component);
            if (component) start = *component;
        }
        r.scale = t.scale.xy();
        r.position = t.position.xy();
        r.rotation = t.rotation.z;
        r.rigid = start;

        b2BodyDef def = b2DefaultBodyDef();
        def.type = to_box2d(start.type);
        def.position = meters(r.position);
        def.rotation = b2MakeRot(to_radians(std::remainder(r.rotation, 360.0f)));
        def.linearDamping = sane(start.linear_damping, 0.0f, 1.0e6f);
        def.angularDamping = sane(start.angular_damping, 0.0f, 1.0e6f);
        def.gravityScale = gravity_scale_of(start);
        def.fixedRotation = start.fixed_rotation;
        def.isBullet = start.bullet;
        def.sleepThreshold = 0.01f;  // slow things in a game should not stop by themselves
        def.userData = &r;
        r.body = b2CreateBody(world, &def);
        make_shape(r);
        // After the shape, because a new mass changes the velocity.
        if (start.type != BodyType::Static) {
            b2Body_SetLinearVelocity(r.body, meters(start.velocity));
            b2Body_SetAngularVelocity(r.body, to_radians(start.angular_velocity));
        }
    }

    static RigidBody rigid_of(const RigidBody* component) {
        if (component) return *component;
        RigidBody fixed;
        fixed.type = BodyType::Static;
        return fixed;
    }

    void update_body(BodyRecord& r, const Collider& collider, Transform& t, RigidBody* component) {
        if (!maze::good(collider)) return update_body(r, usable(r.owner.entity, collider), t, component);
        RigidBody rigid = rigid_of(component);
        if (!good(t, rigid)) {
            repair(r, t, component);
            rigid = rigid_of(component);
        }
        apply_settings(r, rigid);
        const Vec2 scale = t.scale.xy();
        if (!(collider == r.collider) || scale != r.scale) {
            const bool same_form = collider.shape == r.collider.shape && collider.size == r.collider.size &&
                                   collider.offset == r.collider.offset && collider.sensor == r.collider.sensor &&
                                   scale == r.scale && !B2_IS_NULL(r.shape);
            r.scale = scale;
            if (same_form) {
                if (collider.density != r.collider.density)
                    b2Shape_SetDensity(r.shape, shape_density(r, collider), true);
                if (collider.friction != r.collider.friction)
                    b2Shape_SetFriction(r.shape, std::max(collider.friction, 0.0f));
                if (collider.restitution != r.collider.restitution) {
                    b2Shape_SetRestitution(r.shape, std::max(collider.restitution, 0.0f));
                }
                if (collider.layer != r.collider.layer || collider.collides_with != r.collider.collides_with) {
                    wake_neighbours(r.body);
                    b2Shape_SetFilter(r.shape, filter_of(collider));
                }
                r.collider = collider;
                set_far_mass(r);
            } else {
                r.collider = collider;
                wake_neighbours(r.body);
                std::vector<Entity> inside;
                if (collider.sensor) inside.swap(r.inside);  // a changed size does not end what goes on
                remove_shape(r);
                make_shape(r);
                r.inside.swap(inside);
                if (B2_IS_NULL(r.shape)) end_sensor(r);
                if (B2_IS_NULL(r.shape)) b2Body_ApplyMassFromShapes(r.body);
            }
            if (rigid.type != BodyType::Static) {
                b2Body_SetLinearVelocity(r.body, meters(rigid.velocity));
                b2Body_SetAwake(r.body, true);
            }
        }
        move_body(r, t);
    }

    // To where the entity is now, if that is not where the last step left it.
    void move_body(BodyRecord& r, const Transform& t) {
        const bool moved = t.position.xy() != r.position, turned = t.rotation.z != r.rotation;
        if (moved || turned) {
            const b2Vec2 p = moved ? meters(t.position.xy()) : b2Body_GetPosition(r.body);
            const b2Rot q =
                turned ? b2MakeRot(to_radians(std::remainder(t.rotation.z, 360.0f))) : b2Body_GetRotation(r.body);
            wake_neighbours(r.body);
            b2Body_SetTransform(r.body, p, q);
            wake_neighbours(r.body);
            if (r.rigid.type != BodyType::Static) b2Body_SetAwake(r.body, true);
            r.position = t.position.xy();
            r.rotation = t.rotation.z;
        }
    }

    void update_map(Entity e, const Tilemap& settings, const Transform& t) {
        std::shared_ptr<const TilemapData> data;
        if (settings.collision && !settings.map.empty()) data = assets.load<TilemapData>(settings.map).share();
        MapRecord& r = maps[e];
        r.seen = sync_count;
        const Vec2 scale{std::abs(t.scale.x), std::abs(t.scale.y)};
        if (!finite(t.position.xy()) || !finite(scale)) {
            warn_once(e, "the position or scale of the tilemap is not a number; its colliders stay where they are");
            return;
        }
        const Vec2 position = limit(t.position.xy(), farthest());
        if (position != t.position.xy())
            warn_once(e, "the tilemap is too far away; the place of its colliders was limited");
        const bool rebuild =
            data != r.map || scale != r.scale || settings.collision_layer != r.settings.collision_layer;
        r.settings = settings;
        if (rebuild) {
            clear_map(r);
            r.map = data;
            r.scale = scale;
            r.position = position;
            r.edge = {e, ShapeRole::TileEdge};
            r.inner = {e, ShapeRole::TileInside};
            if (data && scale.x > 0.0f && scale.y > 0.0f) build_map(r);
        } else if (position != r.position) {
            r.position = position;
            if (!B2_IS_NULL(r.body)) {
                wake_neighbours(r.body);
                b2Body_SetTransform(r.body, meters(position), b2Rot_identity);
                wake_neighbours(r.body);
            }
        }
    }

    void build_map(MapRecord& r) {
        const TilemapData& map = *r.map;
        const Vec2 cell = map.tile_size * r.scale, whole = map.size() * r.scale * per_unit;
        if (!within(whole, kFarthest) || cell.x * per_unit < kSmallest || cell.y * per_unit < kSmallest) {
            warn_once(r.edge.entity, "the tilemap or its tiles are too large or too small; it has no colliders");
            return;
        }
        const TileShapes shapes =
            make_tile_shapes(map.width, map.height, [&](int x, int y) { return map.solid(x, y); });
        if (shapes.rectangles.empty()) return;
        std::size_t corners = shapes.rectangles.size() * 4;
        for (const std::vector<Vec2>& outline : shapes.outlines)
            corners += outline.size();
        if (corners > kMostTileCorners) {
            warn_once(r.edge.entity, "the solid tiles of the map have too many edges; it has no colliders");
            return;
        }
        b2BodyDef body_def = b2DefaultBodyDef();
        body_def.position = meters(r.position);
        r.body = b2CreateBody(world, &body_def);
        Collider collider;
        collider.layer = r.settings.collision_layer;
        const b2Filter filter = filter_of(collider);

        b2SurfaceMaterial material = b2DefaultSurfaceMaterial();
        material.friction = collider.friction;
        material.restitution = collider.restitution;
        for (const std::vector<Vec2>& outline : shapes.outlines) {
            std::vector<b2Vec2> points;
            std::vector<Vec2>& shown = r.outlines.emplace_back();
            for (const Vec2 p : outline) {
                shown.push_back(p * cell);
                points.push_back(meters(p * cell));
            }
            b2ChainDef def = b2DefaultChainDef();
            def.points = points.data();
            def.count = static_cast<int>(points.size());
            def.materials = &material;
            def.materialCount = 1;
            def.filter = filter;
            def.isLoop = true;
            def.userData = &r.edge;
            const b2ChainId chain = b2CreateChain(r.body, &def);
            std::vector<b2ShapeId> segments(static_cast<std::size_t>(b2Chain_GetSegmentCount(chain)));
            b2Chain_GetSegments(chain, segments.data(), static_cast<int>(segments.size()));
            for (const b2ShapeId s : segments) {
                b2Shape_SetUserData(s, &r.edge);
                owners[b2StoreShapeId(s)] = r.edge;
            }
        }
        b2ShapeDef def = b2DefaultShapeDef();
        def.userData = &r.inner;
        def.filter = filter;
        def.isSensor = true;  // blocks nothing; Box2D's own sensor events stay off
        for (const Rect& rect : shapes.rectangles) {
            const Vec2 center = rect.center() * cell;
            const b2Polygon box = b2MakeOffsetBox(rect.w * cell.x * 0.5f * per_unit, rect.h * cell.y * 0.5f * per_unit,
                                                  meters(center), b2Rot_identity);
            b2CreatePolygonShape(r.body, &def, &box);
        }
        wake_neighbours(r.body);
    }

    static bool usable(const Transform& t) {
        return finite(t.position.xy()) && std::isfinite(t.rotation.z) && finite(t.scale.xy());
    }

    // Calls fn with the place of the entity in the world. That is its Transform, or for an entity with a parent a copy;
    // what fn changes in the copy is written back.
    template <class F> void with_place(Entity e, Transform& t, F&& fn) {
        if (!registry.parent(e)) return fn(t);
        const Transform before = world_transform(registry, e);
        Transform place = before;
        fn(place);
        // Below a parent that has no usable place there are no good numbers to write: the body keeps its place, and
        // the entity gets one again when the parent does.
        if (!(place == before) && usable(world_transform(registry, registry.parent(e))))
            set_world_transform(registry, e, place);
    }

    void sync() {
        ++sync_count;
        std::vector<Entity> fresh;
        registry.view<Collider, Transform>().each([&](Entity e, Collider& collider, Transform& t) {
            const auto it = bodies.find(e);
            if (it == bodies.end()) {
                fresh.push_back(e);
            } else {
                it->second.seen = sync_count;
                with_place(e, t, [&](Transform& place) {
                    update_body(it->second, collider, place, registry.try_get<RigidBody>(e));
                });
            }
        });
        // In a fixed order, so that the same scene always gives the same result.
        std::sort(fresh.begin(), fresh.end(), before);
        for (const Entity e : fresh) {
            RigidBody* component = registry.try_get<RigidBody>(e);
            with_place(e, registry.get<Transform>(e), [&](Transform& place) {
                create_body(e, registry.get<Collider>(e), rigid_of(component), place, component);
            });
        }
        for (const Entity e : registry.view<Tilemap, Transform>().entities()) {
            update_map(e, registry.get<Tilemap>(e), world_transform(registry, e));
        }
        std::vector<BodyRecord*> pushed;
        for (const auto& [e, force] : forces) {
            const auto it = bodies.find(e);
            if (it == bodies.end() || it->second.rigid.type != BodyType::Dynamic) continue;
            BodyRecord& r = it->second;
            if (std::find(pushed.begin(), pushed.end(), &r) == pushed.end()) pushed.push_back(&r);
            const b2Vec2 more = limited_meters(force, kStrongest);
            r.force = {limit(r.force.x + more.x, kStrongest), limit(r.force.y + more.y, kStrongest)};
        }
        for (BodyRecord* r : pushed) {
            b2Body_ApplyForceToCenter(r->body, r->force, true);
            r->force = {0.0f, 0.0f};
        }
        forces.clear();
    }

    // --- Results -------------------------------------------------------------

    void write_back() {
        std::vector<BodyRecord*> strayed;
        const b2BodyEvents moves = b2World_GetBodyEvents(world);
        for (int i = 0; i < moves.moveCount; ++i) {
            const b2BodyMoveEvent& event = moves.moveEvents[i];
            auto* r = static_cast<BodyRecord*>(event.userData);
            if (!r) continue;
            Transform* t = registry.try_get<Transform>(r->owner.entity);
            RigidBody* b = registry.try_get<RigidBody>(r->owner.entity);
            if (!t || !b) continue;
            const Vec2 where = units(event.transform.p), p = limit(where, farthest());
            if (p != where) strayed.push_back(r);
            if (registry.parent(r->owner.entity)) {  // the place follows in write_back_children
                r->position = p;
                if (!r->rigid.fixed_rotation) r->rotation = turned_to(r->rotation, event.transform.q);
                read_velocity(*r, *b);
                continue;
            }
            t->position.x = p.x;
            t->position.y = p.y;
            if (!r->rigid.fixed_rotation) t->rotation.z = turned_to(t->rotation.z, event.transform.q);
            r->position = t->position.xy();
            r->rotation = t->rotation.z;
            read_velocity(*r, *b);
        }
        for (BodyRecord* r : strayed) {
            warn_once(r->owner.entity, "it moved too far away; it stays at the edge of the world");
            b2Body_SetTransform(r->body, meters(r->position), b2Body_GetRotation(r->body));
        }
        if (registry.has_hierarchy()) write_back_children();
    }

    // Counts on from the old angle, so that it does not jump from 180 to -180.
    static float turned_to(float old, b2Rot now) {
        const float angle = to_degrees(b2Rot_GetAngle(now));
        old += std::remainder(angle - old, 360.0f);
        return std::abs(old) > 36000.0f ? std::remainder(old, 360.0f) : old;
    }

    void read_velocity(BodyRecord& r, RigidBody& b) const {
        b.velocity = units(b2Body_GetLinearVelocity(r.body));
        b.angular_velocity = to_degrees(b2Body_GetAngularVelocity(r.body));
        r.rigid.velocity = b.velocity;
        r.rigid.angular_velocity = b.angular_velocity;
    }

    // Entities with a parent, parents first. Bodies that move by physics stay where they are in the world when the
    // parent moves, so their Transform changes also when they sleep. Static colliders go with the parent at once, so
    // that sensors below a body are not one step behind.
    void write_back_children() {
        for (const Entity e : registry.hierarchy()) {
            const auto it = bodies.find(e);
            Transform* t = registry.try_get<Transform>(e);
            if (it == bodies.end() || !t || !registry.has<Collider>(e)) continue;
            BodyRecord& r = it->second;
            if (r.rigid.type == BodyType::Static || !registry.has<RigidBody>(e)) {
                const Transform place = world_transform(registry, e);
                if (within(place.position.xy(), farthest()) && std::isfinite(place.rotation.z)) move_body(r, place);
                continue;
            }
            const Transform parent = world_transform(registry, registry.parent(e));
            if (!usable(parent)) continue;
            Transform place = combine(parent, *t);
            if (place.position.xy() == r.position && place.rotation.z == r.rotation) continue;
            // From the body when it can be, so that rounding does not add up while it sleeps.
            const Vec2 where = limit(units(b2Body_GetPosition(r.body)), farthest());
            place.position.x = where.x;
            place.position.y = where.y;
            place.rotation.z = r.rotation;
            const Transform local = relative(parent, place);
            if (!usable(local) || !usable(combine(parent, local))) continue;  // a tiny or huge scale
            t->position.x = local.position.x;
            t->position.y = local.position.y;
            t->rotation.z = local.rotation.z;
            // What the next step will find if nobody changes it: not exactly the place of the body.
            place = combine(parent, *t);
            r.position = place.position.xy();
            r.rotation = place.rotation.z;
        }
    }

    PairState& change(const Pair& pair) {
        PairState& state = pairs[pair];
        if (!state.changed) {
            state.changed = true;
            changes.push_back(pair);
        }
        return state;
    }

    const ShapeOwner* owner_of(b2ShapeId shape) const {
        const auto it = owners.find(b2StoreShapeId(shape));
        return it == owners.end() ? nullptr : &it->second;
    }

    void collect_contacts() {
        const b2ContactEvents found = b2World_GetContactEvents(world);
        for (int i = 0; i < found.beginCount; ++i) {
            const b2ContactBeginTouchEvent& event = found.beginEvents[i];
            const ShapeOwner* a = owner_of(event.shapeIdA);
            const ShapeOwner* b = owner_of(event.shapeIdB);
            if (!a || !b) continue;
            const Pair pair = make_pair_of(a->entity, b->entity);
            PairState& state = change(pair);
            if (state.touching++ > 0) continue;
            const b2Manifold& m = event.manifold;
            const float sign = pair.first == a->entity ? 1.0f : -1.0f;
            state.normal = Vec2{m.normal.x, m.normal.y} * sign;
            b2Vec2 point{0.0f, 0.0f};
            for (int k = 0; k < m.pointCount; ++k)
                point = b2MulAdd(point, 1.0f / static_cast<float>(m.pointCount), m.points[k].point);
            state.point = units(point);
        }
        for (int i = 0; i < found.endCount; ++i) {
            const ShapeOwner* a = owner_of(found.endEvents[i].shapeIdA);
            const ShapeOwner* b = owner_of(found.endEvents[i].shapeIdB);
            if (a && b) --change(make_pair_of(a->entity, b->entity)).touching;
        }
        std::vector<ContactEvent> begins;
        for (const Pair& pair : changes) {
            const auto it = pairs.find(pair);
            PairState& state = it->second;
            state.changed = false;
            const bool touching = state.touching > 0;
            if (touching != state.reported) {
                state.reported = touching;
                ContactEvent event{touching ? ContactEvent::Kind::Begin : ContactEvent::Kind::End,
                                   pair.first,
                                   pair.second,
                                   false,
                                   {},
                                   {}};
                if (touching) {
                    event.point = state.point;
                    event.normal = state.normal;
                    begins.push_back(event);
                } else {
                    events.push_back(event);
                }
            }
            if (!touching) pairs.erase(it);
        }
        changes.clear();
        events.insert(events.end(), begins.begin(), begins.end());
        for (const std::uint64_t id : retired)
            owners.erase(id);
        retired.clear();
    }

    static ContactEvent sensor_event(ContactEvent::Kind kind, Entity sensor, Entity other) {
        return {kind, sensor, other, true, {}, {}};
    }

    // Box2D 3.1 finds only shapes with sensor events switched on, does not see fast sensors that pass through
    // something thin, and knows only the outline of a chain. So the wrapper asks for overlaps itself.
    std::vector<Entity> find_inside(const BodyRecord& r) const {
        std::array<b2Vec2, 4> local{};
        int count = 0;
        const Form& f = r.form;
        if (f.shape == ColliderShape::Box) {
            local = {b2Vec2{f.center.x - f.half.x, f.center.y - f.half.y},
                     b2Vec2{f.center.x + f.half.x, f.center.y - f.half.y},
                     b2Vec2{f.center.x + f.half.x, f.center.y + f.half.y},
                     b2Vec2{f.center.x - f.half.x, f.center.y + f.half.y}};
            count = 4;
        } else {
            local[0] = f.p1;
            local[1] = f.p2;
            count = f.shape == ColliderShape::Capsule ? 2 : 1;
        }
        const b2Transform now = b2Body_GetTransform(r.body);
        std::array<b2Vec2, 8> points{};
        int used = 0;
        for (int i = 0; i < count; ++i)
            points[static_cast<std::size_t>(used++)] = b2TransformPoint(now, local[static_cast<std::size_t>(i)]);
        const bool swept = r.rigid.bullet && r.rigid.type != BodyType::Static;
        if (swept) {
            for (int i = 0; i < count; ++i)
                points[static_cast<std::size_t>(used++)] =
                    b2TransformPoint(r.before, local[static_cast<std::size_t>(i)]);
        }
        const float radius = f.shape == ColliderShape::Box ? 0.0f : f.radius;
        const b2ShapeProxy proxy = b2MakeProxy(points.data(), used, radius);

        struct Hit {
            float distance;
            Entity entity;
        };
        struct Context {
            Entity self;
            b2Vec2 start;
            std::vector<Hit> hits;
        } context{r.owner.entity, b2TransformPoint(r.before, f.center), {}};
        const b2Filter own = b2Shape_GetFilter(r.shape);
        b2World_OverlapShape(
            world, &proxy, {own.categoryBits, own.maskBits},
            [](b2ShapeId shape, void* data) {
                auto& c = *static_cast<Context*>(data);
                const auto* owner = static_cast<const ShapeOwner*>(b2Shape_GetUserData(shape));
                if (!owner || owner->entity == c.self || owner->role == ShapeRole::Sensor) return true;
                const float d = b2Distance(c.start, b2Shape_GetClosestPoint(shape, c.start));
                c.hits.push_back({d, owner->entity});
                return true;
            },
            &context);
        // Nearest to the start first: what a fast sensor reached first is reported first.
        std::sort(context.hits.begin(), context.hits.end(), [&](const Hit& a, const Hit& b) {
            if (swept && a.distance != b.distance) return a.distance < b.distance;
            return before_entity(a.entity, b.entity);
        });
        std::vector<Entity> out;
        for (const Hit& hit : context.hits) {
            if (std::find(out.begin(), out.end(), hit.entity) == out.end()) out.push_back(hit.entity);
        }
        return out;
    }
    static bool before_entity(Entity a, Entity b) { return maze::before(a, b); }

    void collect_sensors() {
        std::vector<BodyRecord*> sensors;
        for (auto& [e, r] : bodies) {
            if (r.collider.sensor && !B2_IS_NULL(r.shape)) sensors.push_back(&r);
        }
        std::sort(sensors.begin(), sensors.end(), [](const BodyRecord* a, const BodyRecord* b) {
            return maze::before(a->owner.entity, b->owner.entity);
        });
        std::vector<ContactEvent> begins;
        for (BodyRecord* r : sensors) {
            std::vector<Entity> found = find_inside(*r);
            for (const Entity other : r->inside) {
                if (std::find(found.begin(), found.end(), other) == found.end()) {
                    events.push_back(sensor_event(ContactEvent::Kind::End, r->owner.entity, other));
                }
            }
            for (const Entity other : found) {
                if (!std::binary_search(r->inside.begin(), r->inside.end(), other, maze::before)) {
                    begins.push_back(sensor_event(ContactEvent::Kind::Begin, r->owner.entity, other));
                }
            }
            std::sort(found.begin(), found.end(), maze::before);
            r->inside = std::move(found);
        }
        events.insert(events.end(), begins.begin(), begins.end());
    }

    void step(float dt) {
        events.clear();
        sync();
        events.swap(late_ends);  // sensors that were removed since the last step
        if (!(dt > 0.0f) || !std::isfinite(dt)) return;
        dt = std::min(dt, 1.0f);
        for (auto& [e, r] : bodies) {
            if (r.collider.sensor) r.before = b2Body_GetTransform(r.body);
        }
        b2World_Step(world, dt, config.substeps);
        write_back();
        collect_contacts();
        collect_sensors();
        // Ends first: something that leaves one area and enters another does so in this order.
        std::stable_partition(events.begin(), events.end(),
                              [](const ContactEvent& e) { return e.kind == ContactEvent::Kind::End; });
    }

    // --- Queries -------------------------------------------------------------

    struct QueryContext {
        const Impl* world = nullptr;
        const QueryFilter* filter = nullptr;
        std::vector<Entity> found;
        b2Vec2 origin{0.0f, 0.0f};
        float length = 0.0f;
        std::optional<RayHit> hit;
    };

    void warn_bad_query() const {
        if (!warned_query) log::warn("physics: a raycast or overlap test has a value that is not a number");
        warned_query = true;
    }

    const ShapeOwner* accept(b2ShapeId shape, const QueryFilter& filter) const {
        const auto* owner = static_cast<const ShapeOwner*>(b2Shape_GetUserData(shape));
        if (!owner || owner->role == ShapeRole::TileEdge) return nullptr;  // TileInside covers it
        if (owner->role == ShapeRole::Sensor && !filter.sensors) return nullptr;
        if (filter.ignore && owner->entity == filter.ignore) return nullptr;
        if (registry.destroy_queued(owner->entity)) return nullptr;
        return owner;
    }

    std::vector<Entity> overlap(const b2ShapeProxy& proxy, const QueryFilter& filter) const {
        QueryContext context;
        context.world = this;
        context.filter = &filter;
        b2World_OverlapShape(
            world, &proxy, filter_of(filter),
            [](b2ShapeId shape, void* data) {
                auto& c = *static_cast<QueryContext*>(data);
                if (const ShapeOwner* owner = c.world->accept(shape, *c.filter)) c.found.push_back(owner->entity);
                return true;
            },
            &context);
        std::sort(context.found.begin(), context.found.end(), before);
        context.found.erase(std::unique(context.found.begin(), context.found.end()), context.found.end());
        return std::move(context.found);
    }

    Registry& registry;
    AssetManager& assets;
    PhysicsConfig config;
    float per_unit = 1.0f / 32.0f;
    b2WorldId world = b2_nullWorldId;
    std::vector<Subscription> removed;

    // Nodes of these maps do not move, so Box2D can point into them.
    std::unordered_map<Entity, BodyRecord> bodies;
    std::unordered_map<Entity, MapRecord> maps;
    std::uint64_t sync_count = 0;

    std::unordered_map<std::string, std::uint64_t> layers;
    bool too_many_layers = false;

    std::unordered_map<std::uint64_t, ShapeOwner> owners;  // of shapes that make contact events
    std::vector<std::uint64_t> retired;
    std::unordered_map<Pair, PairState, PairHash> pairs;
    std::vector<Pair> changes;
    std::vector<ContactEvent> late_ends;
    std::vector<ContactEvent> events;
    std::vector<std::pair<Entity, Vec2>> forces;
    std::unordered_set<Entity> warned;
    mutable bool warned_query = false;
};

// --- Public functions ----------------------------------------------------------

PhysicsWorld::PhysicsWorld(Registry& registry, AssetManager& assets, const PhysicsConfig& config)
    : impl_(std::make_unique<Impl>(registry, assets, config)) {}
PhysicsWorld::~PhysicsWorld() = default;

void PhysicsWorld::step(float dt) {
    MAZE_PROFILE_SCOPE("physics");
    impl_->step(dt);
}

std::span<const ContactEvent> PhysicsWorld::contacts() const { return impl_->events; }

void PhysicsWorld::apply_impulse(Entity e, Vec2 impulse) {
    RigidBody* body = impl_->registry.try_get<RigidBody>(e);
    const Collider* collider = impl_->registry.try_get<Collider>(e);
    const Transform* t = impl_->registry.try_get<Transform>(e);
    if (!body || !collider || !t || body->type != BodyType::Dynamic) return;
    if (!finite(impulse)) return impl_->warn_once(e, "an impulse that is not a number was ignored");
    // From the components, so that it also works before the first step of a new entity.
    const Vec2 scale = impl_->registry.parent(e) ? world_transform(impl_->registry, e).scale.xy() : t->scale.xy();
    const float mass = body_mass(*collider, scale, impl_->per_unit);
    if (!(mass > 0.0f) || !finite(body->velocity)) return;  // the next step repairs a bad velocity
    const Vec2 velocity = body->velocity + impulse / mass;
    body->velocity = limit(velocity, kFastest * impl_->config.units_per_meter);
    if (body->velocity != velocity) impl_->warn_once(e, "an impulse was too large; the velocity was limited");
}

void PhysicsWorld::apply_force(Entity e, Vec2 force) {
    if (!finite(force)) return impl_->warn_once(e, "a force that is not a number was ignored");
    impl_->forces.emplace_back(e, force);
}

float PhysicsWorld::mass(Entity e) const {
    const auto it = impl_->bodies.find(e);
    if (it == impl_->bodies.end() || it->second.rigid.type != BodyType::Dynamic) return 0.0f;
    return b2Body_GetMass(it->second.body);
}

void PhysicsWorld::set_gravity(Vec2 gravity) {
    if (!finite(gravity)) return;
    b2World_SetGravity(impl_->world, impl_->limited_meters(gravity, kFastest));
    if (gravity == impl_->config.gravity) return;
    impl_->config.gravity = gravity;
    std::vector<Entity> order;
    for (const auto& [e, r] : impl_->bodies) {
        if (r.rigid.type == BodyType::Dynamic) order.push_back(e);
    }
    std::sort(order.begin(), order.end(), before);
    for (const Entity e : order)
        b2Body_SetAwake(impl_->bodies.at(e).body, true);
}

Vec2 PhysicsWorld::gravity() const { return impl_->config.gravity; }

std::optional<RayHit> PhysicsWorld::raycast(Vec2 from, Vec2 to, const QueryFilter& filter) const {
    if (!finite(from) || !finite(to)) {
        impl_->warn_bad_query();
        return std::nullopt;
    }
    // Only the part inside the world, so that Box2D gets no huge numbers.
    const double edge = static_cast<double>(kQueryEdge) * static_cast<double>(impl_->config.units_per_meter);
    const double start[2] = {from.x, from.y}, way[2] = {static_cast<double>(to.x) - static_cast<double>(from.x),
                                                        static_cast<double>(to.y) - static_cast<double>(from.y)};
    double enter = 0.0, leave = 1.0;
    int enter_axis = 0, leave_axis = 0;
    for (int i = 0; i < 2; ++i) {
        if (way[i] == 0.0) {
            if (std::abs(start[i]) > edge) return std::nullopt;
            continue;
        }
        const double side = way[i] > 0.0 ? edge : -edge;
        const double a = (-side - start[i]) / way[i], b = (side - start[i]) / way[i];
        if (a > enter) enter = a, enter_axis = i;
        if (b < leave) leave = b, leave_axis = i;
    }
    if (enter > leave) return std::nullopt;  // equal: so long that the difference is lost, but it does cross
    // On the axis that was cut the place is known exactly; working it out would lose digits for huge rays.
    const auto at = [&](double t, int axis, double sign) {
        double p[2] = {start[0] + way[0] * t, start[1] + way[1] * t};
        p[axis] = way[axis] > 0.0 ? sign * edge : -sign * edge;
        return Vec2{static_cast<float>(p[0]), static_cast<float>(p[1])};
    };
    const Vec2 first = enter > 0.0 ? at(enter, enter_axis, -1.0) : from;
    const Vec2 last = leave < 1.0 ? at(leave, leave_axis, 1.0) : to;
    const float skipped = enter > 0.0 ? static_cast<float>(std::hypot(way[0], way[1]) * enter) : 0.0f;
    const Vec2 inside = last - first;
    Impl::QueryContext context{impl_.get(), &filter, {}, impl_->meters(first), length(inside), std::nullopt};
    b2World_CastRay(
        impl_->world, context.origin, impl_->meters(inside), impl_->filter_of(filter),
        [](b2ShapeId shape, b2Vec2 point, b2Vec2 normal, float fraction, void* data) {
            auto& c = *static_cast<Impl::QueryContext*>(data);
            const ShapeOwner* owner = c.world->accept(shape, *c.filter);
            if (!owner) return -1.0f;
            const float distance = fraction * c.length;
            // Two shapes at the same distance: the lower entity, whatever order Box2D has.
            if (c.hit && (distance > c.hit->distance ||
                          (distance == c.hit->distance && !before(owner->entity, c.hit->entity)))) {
                return fraction;
            }
            c.hit = RayHit{owner->entity, c.world->units(point), {normal.x, normal.y}, distance};
            return fraction;
        },
        &context);
    if (context.hit) context.hit->distance += skipped;
    return context.hit;
}

std::vector<Entity> PhysicsWorld::overlap_box(Vec2 center, Vec2 size, const QueryFilter& filter) const {
    if (!finite(center) || !finite(size)) {
        impl_->warn_bad_query();
        return {};
    }
    // Neighbours that only touch the edge do not count.
    constexpr double kEdge = 0.001;
    b2Vec2 low{}, high{};
    const auto side = [&](float middle, float full, float& from, float& to) {
        const double per_unit = static_cast<double>(impl_->per_unit), c = static_cast<double>(middle) * per_unit;
        const double half = std::max(std::abs(static_cast<double>(full)) * 0.5 * per_unit - kEdge, 0.0);
        const double edge = static_cast<double>(kQueryEdge);
        from = static_cast<float>(std::max(c - half, -edge));
        to = static_cast<float>(std::min(c + half, edge));
        return from <= to;
    };
    if (!side(center.x, size.x, low.x, high.x) || !side(center.y, size.y, low.y, high.y)) return {};
    const b2Vec2 points[4] = {low, {high.x, low.y}, high, {low.x, high.y}};
    return impl_->overlap(b2MakeProxy(points, 4, 0.0f), filter);
}

std::vector<Entity> PhysicsWorld::overlap_circle(Vec2 center, float radius, const QueryFilter& filter) const {
    if (!finite(center) || !std::isfinite(radius)) {
        impl_->warn_bad_query();
        return {};
    }
    const Vec2 middle = center * impl_->per_unit;
    if (!within(middle, 1.0e6f)) return {};  // far outside the world
    const b2Vec2 c{middle.x, middle.y};
    const float r = std::clamp(std::abs(radius) * impl_->per_unit - 0.001f, 0.0f, 2.0e6f);
    return impl_->overlap(b2MakeProxy(&c, 1, r), filter);
}

void PhysicsWorld::debug_draw(Renderer2D& renderer) const {
    std::vector<const BodyRecord*> order;
    for (const auto& [e, r] : impl_->bodies) {
        if (!B2_IS_NULL(r.shape)) order.push_back(&r);
    }
    std::sort(order.begin(), order.end(),
              [](const BodyRecord* a, const BodyRecord* b) { return before(a->owner.entity, b->owner.entity); });
    const Color kStatic{120, 220, 120, 255}, kKinematic{120, 160, 255, 255}, kDynamic{255, 200, 90, 255};
    const Color kSleeping{150, 150, 150, 255}, kSensor{255, 110, 220, 255};

    for (const auto& [e, map] : impl_->maps) {
        for (const std::vector<Vec2>& outline : map.outlines) {
            for (std::size_t i = 0; i < outline.size(); ++i) {
                renderer.draw_line(map.position + outline[i], map.position + outline[(i + 1) % outline.size()],
                                   kStatic);
            }
        }
    }
    for (const BodyRecord* r : order) {
        const b2Transform at = b2Body_GetTransform(r->body);
        const auto world = [&](b2Vec2 local) { return impl_->units(b2TransformPoint(at, local)); };
        Color color = kStatic;
        if (r->collider.sensor)
            color = kSensor;
        else if (r->rigid.type == BodyType::Kinematic)
            color = kKinematic;
        else if (r->rigid.type == BodyType::Dynamic)
            color = b2Body_IsAwake(r->body) ? kDynamic : kSleeping;
        const Form& f = r->form;
        if (f.shape == ColliderShape::Box) {
            const Vec2 c = world(f.center), size = impl_->units(f.half) * 2.0f;
            renderer.outline_rect({c.x - size.x * 0.5f, c.y - size.y * 0.5f, size.x, size.y},
                                  to_degrees(b2Rot_GetAngle(at.q)), color);
            continue;
        }
        const float radius = f.radius * impl_->config.units_per_meter;
        if (f.shape == ColliderShape::Circle) {
            const Vec2 c = world(f.center);
            renderer.outline_circle(c, radius, color);
            renderer.draw_line(c, world({f.center.x + f.radius, f.center.y}), color);
            continue;
        }
        const Vec2 a = world(f.p1), b = world(f.p2);
        const Vec2 along = (b - a) / std::max(length(b - a), 0.0001f);
        const Vec2 side = Vec2{-along.y, along.x} * radius;
        renderer.draw_line(a + side, b + side, color);
        renderer.draw_line(a - side, b - side, color);
        constexpr int kSteps = 12;
        for (int i = 0; i < kSteps; ++i) {
            const float t0 = 180.0f * static_cast<float>(i) / kSteps, t1 = 180.0f * static_cast<float>(i + 1) / kSteps;
            renderer.draw_line(b + rotate(side, -t0), b + rotate(side, -t1), color);
            renderer.draw_line(a + rotate(side, t0), a + rotate(side, t1), color);
        }
    }
}

}  // namespace maze

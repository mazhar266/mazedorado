// The only file of this module that knows physics3d and animation3d. Without MAZE_ENABLE_3D it has only functions that
// fail.
#include "api_entity.hpp"

#ifdef MAZE_ENABLE_3D
#include <algorithm>
#include <optional>

#include "maze/animation3d/animation_system.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/physics3d/physics_world.hpp"

namespace maze::script {
namespace {

PhysicsWorld3D& physics(const Args& a) {
    if (a.host.services.physics_3d == nullptr) a.fail("this program has no 3D physics");
    return *a.host.services.physics_3d;
}
AnimationSystem3D& animations(const Args& a) {
    if (a.host.services.animations_3d == nullptr) a.fail("this program has no 3D animation");
    return *a.host.services.animations_3d;
}

Entity self_with_body(const Args& a) {
    const Entity e = a.self();
    if (velocity_3d(a.host.registry(), e) == nullptr) {
        a.fail("entity \"" + a.host.label(e) + "\" has no RigidBody3D or CharacterController3D");
    }
    return e;
}

}  // namespace

// --- Bodies and characters ---

Vec3* velocity_3d(Registry& registry, Entity e) {
    if (auto* body = registry.try_get<RigidBody3D>(e)) return &body->velocity;
    if (auto* character = registry.try_get<CharacterController3D>(e)) return &character->velocity;
    return nullptr;
}

int apply_impulse_3d(Args& a) {
    const Entity e = self_with_body(a);
    const Vec3 impulse = a.vec3(2, "x", "y", "z");
    if (a.absent(5)) {
        physics(a).apply_impulse(e, impulse);
    } else {
        physics(a).apply_impulse_at(e, impulse, a.vec3(5, "point_x", "point_y", "point_z"));
    }
    return a.none();
}

int apply_force_3d(Args& a) {
    const Entity e = self_with_body(a);
    physics(a).apply_force(e, a.vec3(2, "x", "y", "z"));
    return a.none();
}

int apply_torque_3d(Args& a) {
    const Entity e = a.self();
    need<RigidBody3D>(a, e, "RigidBody3D");
    physics(a).apply_torque(e, a.vec3(2, "x", "y", "z"));
    return a.none();
}

int mass_3d(Args& a) {
    const Entity e = self_with_body(a);
    return a.push(physics(a).mass(e));
}

int angular_velocity_3d(Args& a) { return a.push(need<RigidBody3D>(a, a.self(), "RigidBody3D").angular_velocity); }

int set_angular_velocity_3d(Args& a) {
    RigidBody3D& body = need<RigidBody3D>(a, a.self(), "RigidBody3D");
    body.angular_velocity = a.vec3(2, "x", "y", "z");
    return a.none();
}

int on_ground_3d(Args& a) {
    return a.push(need<CharacterController3D>(a, a.self(), "CharacterController3D").on_ground);
}

// --- maze.physics ---

namespace {

constexpr std::string_view kFilter[] = {"layers", "ignore", "sensors"};
constexpr std::string_view kBoxFilter[] = {"layers", "ignore", "sensors", "rotation_x", "rotation_y", "rotation_z"};

QueryFilter3D read_filter(const Options& options) {
    QueryFilter3D result;
    result.layers = options.text_list("layers");
    result.ignore = options.entity("ignore");
    result.sensors = options.boolean("sensors", false);
    return result;
}
QueryFilter3D read_filter(const Args& a, int index) { return read_filter(Options(a, index, "filter", kFilter)); }

// `cast` is raycast or sphere_cast from a place to the end.
template <class F> int push_hit(Args& a, Vec3 from, Vec3 to, QueryFilter3D filter, F&& cast) {
    const float total = length(to - from);
    if (!(total > 0.0f)) return a.nil();
    const Vec3 direction = (to - from) / total;
    // Physics leaves out what was destroyed, but not an entity that is inside its on_destroy: look behind it.
    constexpr float kStep = 0.02f;
    float skipped = 0.0f;
    while (true) {
        a.host.check_time();
        const std::optional<RayHit3D> hit = cast(from + direction * skipped, to, filter);
        if (!hit) return a.nil();
        if (a.host.findable(hit->entity)) {
            lua_createtable(a.L, 0, 8);
            a.push(hit->entity);
            lua_setfield(a.L, -2, "entity");
            set_field(a.L, "x", hit->point.x);
            set_field(a.L, "y", hit->point.y);
            set_field(a.L, "z", hit->point.z);
            set_field(a.L, "normal_x", hit->normal.x);
            set_field(a.L, "normal_y", hit->normal.y);
            set_field(a.L, "normal_z", hit->normal.z);
            set_field(a.L, "distance", hit->distance + skipped);
            return 1;
        }
        if (!filter.ignore) {
            filter.ignore = hit->entity;
            continue;
        }
        skipped += hit->distance + kStep;
        if (skipped >= total) return a.nil();
    }
}

int push_found(Args& a, std::vector<Entity> found) {
    std::erase_if(found, [&](Entity e) { return !a.host.findable(e); });
    return a.push(found);
}

}  // namespace

int raycast_3d(Args& a) {
    const Vec3 from = a.vec3(1, "x1", "y1", "z1");
    const Vec3 to = a.vec3(4, "x2", "y2", "z2");
    return push_hit(a, from, to, read_filter(a, 7), [&](Vec3 start, Vec3 end, const QueryFilter3D& filter) {
        return physics(a).raycast(start, end, filter);
    });
}

int sphere_cast_3d(Args& a) {
    const Vec3 from = a.vec3(1, "x1", "y1", "z1");
    const Vec3 to = a.vec3(4, "x2", "y2", "z2");
    const float radius = a.number(7, "radius");
    if (radius <= 0.0f) a.fail("radius must be more than 0");
    return push_hit(a, from, to, read_filter(a, 8), [&](Vec3 start, Vec3 end, const QueryFilter3D& filter) {
        return physics(a).sphere_cast(start, end, radius, filter);
    });
}

int overlap_box_3d(Args& a) {
    const Vec3 center = a.vec3(1, "x", "y", "z");
    const Vec3 size = a.vec3(4, "width", "height", "depth");
    if (size.x < 0.0f || size.y < 0.0f || size.z < 0.0f) a.fail("width, height and depth must not be negative");
    const Options options(a, 7, "filter", kBoxFilter);
    const Vec3 rotation{options.number("rotation_x", 0.0f), options.number("rotation_y", 0.0f),
                        options.number("rotation_z", 0.0f)};
    return push_found(a, physics(a).overlap_box(center, size, rotation, read_filter(options)));
}

int overlap_sphere_3d(Args& a) {
    const Vec3 center = a.vec3(1, "x", "y", "z");
    const float radius = a.number(4, "radius");
    if (radius < 0.0f) a.fail("radius must not be negative");
    return push_found(a, physics(a).overlap_sphere(center, radius, read_filter(a, 5)));
}

int set_gravity_3d(Args& a) {
    physics(a).set_gravity(a.vec3(1, "x", "y", "z"));
    return a.none();
}
int gravity_3d(Args& a) { return a.push(physics(a).gravity()); }

// --- Animation ---

namespace {

// Fails when the model is loaded and does not have the animation.
void check_animation(const Args& a, Entity e, const std::string& name) {
    const std::vector<std::string> names = animations(a).animation_names(e);
    if (names.empty() || std::find(names.begin(), names.end(), name) != names.end()) return;
    std::string message = "the model of entity \"" + a.host.label(e) + "\" has no animation \"" + name + "\", it has:";
    for (std::size_t i = 0; i < names.size() && i < 20; ++i)
        message += " " + names[i];
    a.fail(message);
}

// Did an animation without loop reach its end?
bool ended(const Args& a, Entity e, const std::string& name, bool loop, float time) {
    if (loop) return false;
    const std::optional<float> seconds = animations(a).animation_length(e, name);
    return seconds && time >= *seconds;
}

float speed_option(const Args& a, const Options& options) {
    const float speed = options.number("speed", 1.0f);
    if (speed < 0.0f) a.fail("options.speed must not be negative");
    return speed;
}

float fade_option(const Args& a, const Options& options, const Animator& animator) {
    const float fade = options.number("fade", animator.blend_seconds);
    if (fade < 0.0f) a.fail("options.fade must not be negative");
    return fade;
}

}  // namespace

int play_3d(Args& a) {
    const Entity e = a.self();
    if (!a.host.registry().has<Animator>(e)) {
        a.fail("entity \"" + a.host.label(e) + "\" has no Animator or SpriteAnimation");
    }
    Animator& animator = a.host.registry().get<Animator>(e);
    const std::string name(a.text(2, "animation"));
    check_animation(a, e, name);
    bool restart = false;
    bool loop = true;
    float speed = 1.0f;
    float fade = animator.blend_seconds;
    std::vector<std::string> blend_with;
    if (lua_isboolean(a.L, 3)) {   // as in 2D
        restart = a.boolean(3, "restart");
    } else {
        const Options options(a, 3, "options", {"restart", "loop", "speed", "fade", "blend_with"});
        restart = options.boolean("restart", false);
        loop = options.boolean("loop", true);
        speed = speed_option(a, options);
        fade = fade_option(a, options, animator);
        blend_with = options.text_list("blend_with");
        for (const std::string& other : blend_with)
            check_animation(a, e, other);
    }
    const bool same = animator.animation == name;
    const bool again = same && (restart || !animator.playing || ended(a, e, name, animator.loop, animator.time));
    animator.animation = name;
    animator.blend_with = std::move(blend_with);
    animator.loop = loop;
    animator.speed = speed;
    animator.blend_seconds = fade;
    animator.playing = true;
    if (again) animations(a).restart(e, AnimationLayer3D::Body);
    return a.none();
}

int play_overlay_3d(Args& a) {
    const Entity e = a.self();
    Animator& animator = need<Animator>(a, e, "Animator");
    const std::string name(a.text(2, "animation"));
    check_animation(a, e, name);
    const Options options(a, 3, "options", {"restart", "loop", "speed", "fade", "node"});
    const bool restart = options.boolean("restart", false);
    const bool loop = options.boolean("loop", false);
    const float speed = speed_option(a, options);
    const float fade = fade_option(a, options, animator);
    const std::string node = options.has("node") ? options.text("node") : animator.overlay_node;
    const bool again =
        animator.overlay == name && (restart || ended(a, e, name, animator.overlay_loop, animator.overlay_time));
    animator.overlay = name;
    animator.overlay_node = node;
    animator.overlay_loop = loop;
    animator.overlay_speed = speed;
    animator.blend_seconds = fade;
    if (again) animations(a).restart(e, AnimationLayer3D::Overlay);
    return a.none();
}

int stop_overlay_3d(Args& a) {
    need<Animator>(a, a.self(), "Animator").overlay.clear();
    return a.none();
}

int set_blend_3d(Args& a) {
    Animator& animator = need<Animator>(a, a.self(), "Animator");
    const float blend = a.number(2, "blend");
    if (blend < 0.0f) a.fail("blend must not be negative");
    animator.blend = blend;
    return a.none();
}

int animation_length_3d(Args& a) {
    const Entity e = a.self();
    const std::optional<float> seconds = animations(a).animation_length(e, a.text(2, "animation"));
    return seconds ? a.push(*seconds) : a.nil();
}

int node_position_3d(Args& a) {
    const Entity e = a.self();
    const std::optional<Pose> pose = animations(a).node_world_pose(e, a.text(2, "node"));
    return pose ? a.push(pose->position) : a.nil();
}

int node_rotation_3d(Args& a) {
    const Entity e = a.self();
    const std::optional<Pose> pose = animations(a).node_world_pose(e, a.text(2, "node"));
    return pose ? a.push(pose->rotation.to_euler()) : a.nil();
}

int attach_3d(Args& a) {
    const Entity e = a.self();
    const Entity parent = a.entity(2, "parent");
    NodeAttachment attachment;
    attachment.node = a.text(3, "node");
    const Options options(a, 4, "options", {"x", "y", "z", "rotation_x", "rotation_y", "rotation_z"});
    attachment.position = {options.number("x", 0.0f), options.number("y", 0.0f), options.number("z", 0.0f)};
    attachment.rotation = {options.number("rotation_x", 0.0f), options.number("rotation_y", 0.0f),
                           options.number("rotation_z", 0.0f)};
    Registry& registry = a.host.registry();
    attachment.scale = need<Transform>(a, e, "Transform").scale;
    // The animation puts it into its place in this step; until then it stays where it is.
    if (const Result<void> done = set_parent(registry, e, parent, KeepWorld::Yes); !done) a.fail(done.error());
    registry.add<NodeAttachment>(e, attachment);
    return a.none();
}

int detach_3d(Args& a) {
    const Entity e = a.self();
    Registry& registry = a.host.registry();
    if (!registry.has<NodeAttachment>(e)) return a.none();
    registry.remove<NodeAttachment>(e);
    if (const Result<void> done = set_parent(registry, e, kNullEntity, KeepWorld::Yes); !done) a.fail(done.error());
    return a.none();
}

// --- Callbacks ---

void Host::dispatch_contacts_3d(std::span<const ContactEvent3D> contacts) {
    if (step_paused_) return;
    for (const ContactEvent3D& event : std::vector<ContactEvent3D>(contacts.begin(), contacts.end())) {
        Notice notice;
        notice.kind = event.kind == ContactEvent3D::Kind::Begin ? Notice::Kind::ContactBegin : Notice::Kind::ContactEnd;
        notice.three = true;
        notice.sensor = event.sensor;
        notice.point = event.point;
        notice.normal = event.normal;
        notice.speed = event.speed;
        notify_both(event.a, event.b, std::move(notice));
    }
}

void Host::dispatch_animations_3d(std::span<const AnimationEvent3D> events,
                                  std::span<const AnimationFinished3D> finished) {
    if (step_paused_) return;
    // Copies: a script can do anything with the entities.
    std::vector<std::pair<Entity, Notice>> all;
    for (const AnimationEvent3D& event : events) {
        Notice notice;
        notice.kind = Notice::Kind::AnimationEvent;
        notice.clip = event.animation;
        notice.event = event.name;
        all.emplace_back(event.entity, std::move(notice));
    }
    for (const AnimationFinished3D& event : finished) {
        Notice notice;
        notice.kind = Notice::Kind::AnimationEnd;
        notice.clip = event.animation;
        all.emplace_back(event.entity, std::move(notice));
    }
    for (auto& [entity, notice] : all)
        notify(entity, std::move(notice));
}

}  // namespace maze::script

#else

namespace maze::script {
namespace {

int missing(const Args& a) { a.fail("this program was built without 3D"); }

}  // namespace

Vec3* velocity_3d(Registry&, Entity) { return nullptr; }
int apply_impulse_3d(Args& a) { return missing(a); }
int apply_force_3d(Args& a) { return missing(a); }
int apply_torque_3d(Args& a) { return missing(a); }
int mass_3d(Args& a) { return missing(a); }
int angular_velocity_3d(Args& a) { return missing(a); }
int set_angular_velocity_3d(Args& a) { return missing(a); }
int on_ground_3d(Args& a) { return missing(a); }
int play_3d(Args& a) { return missing(a); }
int play_overlay_3d(Args& a) { return missing(a); }
int stop_overlay_3d(Args& a) { return missing(a); }
int set_blend_3d(Args& a) { return missing(a); }
int animation_length_3d(Args& a) { return missing(a); }
int node_position_3d(Args& a) { return missing(a); }
int node_rotation_3d(Args& a) { return missing(a); }
int attach_3d(Args& a) { return missing(a); }
int detach_3d(Args& a) { return missing(a); }
int raycast_3d(Args& a) { return missing(a); }
int sphere_cast_3d(Args& a) { return missing(a); }
int overlap_box_3d(Args& a) { return missing(a); }
int overlap_sphere_3d(Args& a) { return missing(a); }
int set_gravity_3d(Args& a) { return missing(a); }
int gravity_3d(Args& a) { return missing(a); }

}  // namespace maze::script

#endif

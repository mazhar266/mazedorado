#include "maze/ecs/hierarchy.hpp"

namespace maze {
namespace {

bool turns_only_about_z(const Transform& t) { return t.rotation.x == 0.0f && t.rotation.y == 0.0f; }

// Exact for multiples of 90 degrees.
Vec2 turn(Vec2 v, float degrees) {
    const float r = std::remainder(degrees, 360.0f);
    if (r == 0.0f) return v;
    if (r == 90.0f) return {-v.y, v.x};
    if (r == -90.0f) return {v.y, -v.x};
    if (r == 180.0f || r == -180.0f) return -v;
    return rotate(v, r);
}

// -1 when the parent's scale mirrors x or y but not both: then the child turns the other way.
float turning_sign(const Transform& parent) {
    return (parent.scale.x < 0.0f) != (parent.scale.y < 0.0f) ? -1.0f : 1.0f;
}

float divide(float a, float b) { return b != 0.0f ? a / b : 0.0f; }

Transform local_of(const Registry& registry, Entity e) {
    const Transform* t = registry.try_get<Transform>(e);
    return t ? *t : Transform{};
}

Transform previous_local_of(const Registry& registry, Entity e) {
    const PreviousTransform* t = registry.try_get<PreviousTransform>(e);
    return t ? t->value : local_of(registry, e);
}

// Combines what `local(entity)` gives, from the top of the hierarchy down to e.
template <class Local> auto in_world(const Registry& registry, Entity e, Local&& local) {
    if (!registry.parent(e)) return local(e);
    std::vector<Entity> chain;
    for (Entity up = e; up; up = registry.parent(up))
        chain.push_back(up);
    auto result = local(chain.back());
    for (std::size_t i = chain.size() - 1; i-- > 0;)
        result = combine(result, local(chain[i]));
    return result;
}

// At the start of the current step.
Transform previous_world(const Registry& registry, Entity e) {
    return in_world(registry, e, [&](Entity i) { return previous_local_of(registry, i); });
}

Pose drawn_local(const Registry& registry, Entity e, float alpha) {
    const Transform* now = registry.try_get<Transform>(e);
    if (!now) return {};
    const PreviousTransform* before = registry.try_get<PreviousTransform>(e);
    if (!before || before->value == *now) return to_pose(*now);
    return lerp(to_pose(before->value), to_pose(*now), alpha);
}

}  // namespace

Pose to_pose(const Transform& t) { return {t.position, Quat::from_euler(t.rotation), t.scale}; }
Transform to_transform(const Pose& pose) { return {pose.position, pose.rotation.to_euler(), pose.scale}; }

Transform combine(const Transform& parent, const Transform& local) {
    if (!turns_only_about_z(parent) || !turns_only_about_z(local))
        return to_transform(combine(to_pose(parent), to_pose(local)));
    const Vec3 offset = parent.scale * local.position;
    const Vec2 turned = turn(offset.xy(), parent.rotation.z);
    return {parent.position + Vec3{turned.x, turned.y, offset.z},
            {0.0f, 0.0f, parent.rotation.z + turning_sign(parent) * local.rotation.z},
            parent.scale * local.scale};
}

Transform relative(const Transform& parent, const Transform& world) {
    if (!turns_only_about_z(parent) || !turns_only_about_z(world))
        return to_transform(relative(to_pose(parent), to_pose(world)));
    const Vec3 offset = world.position - parent.position;
    const Vec2 turned = turn(offset.xy(), -parent.rotation.z);
    const Vec3 s = parent.scale;
    return {{divide(turned.x, s.x), divide(turned.y, s.y), divide(offset.z, s.z)},
            {0.0f, 0.0f, turning_sign(parent) * (world.rotation.z - parent.rotation.z)},
            {divide(world.scale.x, s.x), divide(world.scale.y, s.y), divide(world.scale.z, s.z)}};
}

Transform world_transform(const Registry& registry, Entity e) {
    return in_world(registry, e, [&](Entity i) { return local_of(registry, i); });
}

Pose world_pose(const Registry& registry, Entity e) {
    return in_world(registry, e, [&](Entity i) { return to_pose(local_of(registry, i)); });
}

Pose interpolated_pose(const Registry& registry, Entity e, float alpha) {
    return in_world(registry, e, [&](Entity i) { return drawn_local(registry, i, alpha); });
}

void set_world_transform(Registry& registry, Entity e, const Transform& world) {
    Transform* t = registry.try_get<Transform>(e);
    if (!t) return;
    const Entity parent = registry.parent(e);
    *t = parent ? relative(world_transform(registry, parent), world) : world;
}

Result<void> set_parent(Registry& registry, Entity child, Entity parent, KeepWorld keep) {
    if (keep == KeepWorld::No || !registry.has<Transform>(child) || registry.parent(child) == parent)
        return registry.set_parent(child, parent);
    const Transform world = world_transform(registry, child);
    const Transform before = previous_world(registry, child);
    if (Result<void> r = registry.set_parent(child, parent); !r) return r;
    registry.get<Transform>(child) = parent ? relative(world_transform(registry, parent), world) : world;
    if (PreviousTransform* previous = registry.try_get<PreviousTransform>(child))
        previous->value = parent ? relative(previous_world(registry, parent), before) : before;
    return {};
}

void WorldPoses::update(const Registry& registry, float alpha) {
    std::size_t size = 0;
    const auto transforms = registry.view<Transform>();
    transforms.each([&](Entity e, const Transform&) { size = std::max(size, std::size_t{e.index} + 1); });
    const std::vector<Entity> hierarchy = registry.hierarchy();
    for (const Entity e : hierarchy)
        size = std::max(size, std::size_t{e.index} + 1);
    poses_.assign(size, Pose{});
    transforms.each([&](Entity e, const Transform&) { poses_[e.index] = drawn_local(registry, e, alpha); });
    for (const Entity e : hierarchy)  // parents first
        poses_[e.index] = combine(get(registry.parent(e)), poses_[e.index]);
}

}  // namespace maze

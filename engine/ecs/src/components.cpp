#include "maze/ecs/components.hpp"

#include <algorithm>

#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/hierarchy.hpp"

namespace maze {

void register_ecs_components(ComponentRegistry& components) {
    components.add<Transform>("Transform")
        .field("position", &Transform::position,
               {.help = "Relative to the parent. In 2D, z is only used for the draw order inside a layer."})
        .field("rotation", &Transform::rotation, {.help = "Degrees. 2D uses only z; 3D turns about z, then x, then y."})
        .field("scale", &Transform::scale, {.help = "Also scales colliders."});
}

Entity find_by_name(const Registry& registry, std::string_view name) {
    Entity result = kNullEntity;
    registry.view<Name>().each([&](Entity e, const Name& n) {
        if (e.index < result.index && n.value == name && !registry.destroy_queued(e)) result = e;
    });
    return result;
}

std::vector<Entity> find_by_tag(const Registry& registry, std::string_view tag) {
    std::vector<Entity> result;
    registry.view<Tags>().each([&](Entity e, const Tags&) {
        if (has_tag(registry, e, tag) && !registry.destroy_queued(e)) result.push_back(e);
    });
    std::sort(result.begin(), result.end(), [](Entity a, Entity b) { return a.index < b.index; });
    return result;
}

bool has_tag(const Registry& registry, Entity e, std::string_view tag) {
    const Tags* tags = registry.try_get<Tags>(e);
    return tags && std::find(tags->values.begin(), tags->values.end(), tag) != tags->values.end();
}

void store_previous_transforms(Registry& registry) {
    registry.view<Transform>().each([&](Entity e, const Transform& t) { registry.add(e, PreviousTransform{t}); });
}

static Transform interpolated_local(const Registry& registry, Entity e, float alpha) {
    const Transform* now = registry.try_get<Transform>(e);
    if (!now) return {};
    const PreviousTransform* previous = registry.try_get<PreviousTransform>(e);
    if (!previous) return *now;
    const Transform& before = previous->value;
    Transform result;
    result.position = lerp(before.position, now->position, alpha);
    result.rotation = {lerp_angle(before.rotation.x, now->rotation.x, alpha),
                       lerp_angle(before.rotation.y, now->rotation.y, alpha),
                       lerp_angle(before.rotation.z, now->rotation.z, alpha)};
    result.scale = lerp(before.scale, now->scale, alpha);
    return result;
}

Transform interpolated_transform(const Registry& registry, Entity e, float alpha) {
    if (!registry.parent(e)) return interpolated_local(registry, e, alpha);
    std::vector<Entity> chain;
    for (Entity up = e; up; up = registry.parent(up))
        chain.push_back(up);
    Transform result = interpolated_local(registry, chain.back(), alpha);
    for (std::size_t i = chain.size() - 1; i-- > 0;)
        result = combine(result, interpolated_local(registry, chain[i], alpha));
    return result;
}

void teleport(Registry& registry, Entity e, Vec3 position) {
    Transform* t = registry.try_get<Transform>(e);
    if (!t) return;
    t->position = position;
    if (PreviousTransform* previous = registry.try_get<PreviousTransform>(e)) previous->value.position = position;
}

}  // namespace maze

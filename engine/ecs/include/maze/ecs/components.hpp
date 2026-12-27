#pragma once
// Components that any game needs, in 2D or 3D.
#include <string>
#include <string_view>
#include <vector>

#include "maze/core/math.hpp"
#include "maze/ecs/registry.hpp"

namespace maze {

// Name and Tags are written as "name" and "tags" of the entity, not under "components".
struct Name {
    std::string value;             // does not have to be unique
    bool operator==(const Name&) const = default;
};

struct Tags {
    std::vector<std::string> values;
    bool operator==(const Tags&) const = default;
};

// Relative to the parent when the entity has one, see hierarchy.hpp.
struct Transform {
    Vec3 position;
    Vec3 rotation;                 // degrees; 2D uses only z. 3D: roll z, then pitch x, then yaw y
    Vec3 scale{1.0f, 1.0f, 1.0f};
    bool operator==(const Transform&) const = default;
};

// Transform at the start of the current step. Made by the engine, never saved.
struct PreviousTransform {
    Transform value;
};

class ComponentRegistry;
void register_ecs_components(ComponentRegistry& components);   // Transform

// Both leave out entities that wait for destruction.
Entity find_by_name(const Registry& registry, std::string_view name);   // lowest index, or kNullEntity
std::vector<Entity> find_by_tag(const Registry& registry, std::string_view tag);
bool has_tag(const Registry& registry, Entity e, std::string_view tag);

// Render interpolation. store_previous_transforms runs at the start of each step, for every Transform.
void store_previous_transforms(Registry& registry);
// Transform to draw with in the world, between the last two steps. An entity made during the last step is not
// interpolated. For drawing in 2D: each angle is mixed on its own. WorldPoses in hierarchy.hpp is for 3D.
Transform interpolated_transform(const Registry& registry, Entity e, float alpha);
// Move without a visible slide between the two places. The position is relative to the parent, like Transform.
void teleport(Registry& registry, Entity e, Vec3 position);

}  // namespace maze

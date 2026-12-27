#pragma once
// Transforms of entities with a parent. The relation itself is in Registry: set_parent, parent, children.
//
// Transform is relative to the parent, or to the world without one. The world transform follows by `combine`, from
// the top down; an entity without Transform changes nothing for those below it. The rules are the same in 2D and
// 3D. Skew is left out: see combine(Pose, Pose) in math3d.hpp.
#include <vector>

#include "maze/core/math3d.hpp"
#include "maze/ecs/components.hpp"

namespace maze {

Pose to_pose(const Transform& t);
Transform to_transform(const Pose& pose);

// As for poses. When both only turn about z, as in 2D, the angles are added and stay exact, also beyond 360.
Transform combine(const Transform& parent, const Transform& local);
Transform relative(const Transform& parent, const Transform& world);

// In the world, after the last change of a Transform. For an entity without parent, Transform itself.
Transform world_transform(const Registry& registry, Entity e);
Pose world_pose(const Registry& registry, Entity e);
// In the world between the last two steps, for drawing in 3D. WorldPoses is faster for many entities.
Pose interpolated_pose(const Registry& registry, Entity e, float alpha);
// Sets Transform so that the entity gets this place in the world. Ignored without a Transform.
void set_world_transform(Registry& registry, Entity e, const Transform& world);

enum class KeepWorld {
    No,   // Transform keeps its numbers, now relative to the new parent
    Yes   // the entity stays where it is in the world; also between two steps
};
// Registry::set_parent, and the Transform that belongs to it. Main thread, also during a step.
Result<void> set_parent(Registry& registry, Entity child, Entity parent, KeepWorld keep);

// World poses of all entities for drawing one frame in 3D, between the last two steps. Keep the object: it uses its
// memory again.
class WorldPoses {
public:
    void update(const Registry& registry, float alpha);  // main thread
    // Any thread, until the next update. Entities without Transform have the pose of their parent, or none.
    const Pose& get(Entity e) const { return e.index < poses_.size() ? poses_[e.index] : none_; }

private:
    std::vector<Pose> poses_;  // by entity index
    Pose none_;
};

}  // namespace maze

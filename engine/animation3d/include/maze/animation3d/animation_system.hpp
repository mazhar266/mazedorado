#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "maze/animation3d/components.hpp"
#include "maze/animation3d/motion.hpp"
#include "maze/assets/asset_manager.hpp"
#include "maze/core/jobs.hpp"
#include "maze/core/math3d.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/model/model.hpp"

namespace maze {

// Writes the local poses that an animation gives at `time`. Nodes that it does not move keep what is in `pose`, which
// has one entry per node of the model. Before the first and after the last key, the value of that key holds. Any thread.
void sample_animation(const ModelAnimation& animation, float time, std::span<Pose> pose);

struct AnimationFinished3D {
    Entity entity;
    std::string animation;
    bool operator==(const AnimationFinished3D&) const = default;
};

// A moment with a name was reached, see AnimationEvent in model.hpp. While Locomotion shows how a body walks, feet that
// come down give "step_left" and "step_right".
struct AnimationEvent3D {
    Entity entity;
    std::string animation;
    std::string name;
    bool operator==(const AnimationEvent3D&) const = default;
};

enum class AnimationLayer3D { Body, Overlay };  // Animator::animation or Animator::overlay

// What feet stand on.
struct GroundHit {
    Vec3 point;
    Vec3 normal{0.0f, 1.0f, 0.0f};  // length 1
    Vec3 moved;                     // how far the point went in the last step, with a platform
};

// What the parts of motion.hpp ask about the world. This module knows neither physics nor sounds; a program connects
// them. Every function may be empty. Those marked with * are called from several threads at once during a step, and may
// only read.
struct AnimationSurroundings {
    // * The first ground on the way from one place to the other, for the feet of `e`: not its own colliders, and no
    // people. Without it, the ground is as high as the entity. `layers`: see FootIK.
    std::function<std::optional<GroundHit>(Entity e, Vec3 from, Vec3 to, const std::vector<std::string>& layers)> ground;
    // Does the body to which `e` belongs stand on something? Nothing when there is no such body.
    std::function<std::optional<bool>(Entity e)> on_ground;
    // How fast this body walks in the world, without the movement of the ground. Nothing when there is no such body:
    // then the way of the entity counts.
    std::function<std::optional<Vec3>(Entity e)> velocity;
    // Where the active camera is. Far from it, less is calculated; without it, always everything.
    std::function<std::optional<Vec3>()> viewer;
    // * Metres per second at a place in the world, for SpringBones.
    std::function<Vec3(Vec3 position)> wind;
    // How loud a voice of the audio system is, 0 to 1, `ahead` seconds from now. Nothing when it has ended.
    std::function<std::optional<float>(std::uint64_t voice, float ahead)> voice;
};

struct AnimationSpeed3D {  // of a walk or run in place, measured from its feet
    float speed = 0.0f;      // metres per second
    float direction = 0.0f;  // degrees: 0 forward, 90 left
};

// Moves all Animators and what is attached to their models. Main thread only; the poses are calculated on all threads, with a result that does not depend on
// how many there are.
class AnimationSystem3D {
public:
    // The model of an entity, or an empty ID, and how far it is moved from the entity. This module does not know the
    // renderer's components, so the caller says it: with render3d, MeshRenderer::model and offset.
    struct ShownModel {
        AssetId model;
        Vec3 offset;
        ShownModel(AssetId m = {}, Vec3 o = {}) : model(m), offset(o) {}
    };
    using ModelOf = std::function<ShownModel(const Registry&, Entity)>;

    AnimationSystem3D(Registry& registry, AssetManager& assets, JobSystem& jobs, ModelOf model_of);
    ~AnimationSystem3D();
    AnimationSystem3D(const AnimationSystem3D&) = delete;
    AnimationSystem3D& operator=(const AnimationSystem3D&) = delete;

    void set_surroundings(AnimationSurroundings surroundings);

    void step(float dt);
    // At the end of the same step, after the last scripts: when they have moved an entity whose feet, hands or eyes
    // belong to places in the world, they are placed again. Without this call they are late by one step then.
    void finish_step();

    // Animations and overlays without loop that came to their end in the last step, by entity index.
    std::span<const AnimationFinished3D> finished() const;

    // Named moments of the last step: by entity index, the body before the overlay, then by time. Each one comes once in
    // each pass of its animation, also when a step is longer than several passes. Give them to scripts before
    // finished(): an event at the very end comes in the same step as the end.
    std::span<const AnimationEvent3D> events() const;

    // --- For scripts. All of them work with the state after the last step. ---

    // Plays the present animation or overlay from its start, mixed in for blend_seconds like a new one; the next step
    // shows its first moment. False without an Animator, a loaded model or an animation.
    bool restart(Entity e, AnimationLayer3D layer = AnimationLayer3D::Body);
    // Where a node is in the world. Nothing when the entity has no loaded model or the model has no such node. Without
    // an Animator, from the rest pose.
    std::optional<Pose> node_world_pose(Entity e, std::string_view node) const;
    bool has_node(Entity e, std::string_view node) const;  // true also while the model is loading
    // Seconds of one pass at speed 1. Nothing when the model is not loaded or has no such animation.
    std::optional<float> animation_length(Entity e, std::string_view animation) const;
    // Needs a Locomotion with `feet`. Nothing when the animation does not walk.
    std::optional<AnimationSpeed3D> animation_speed(Entity e, std::string_view animation) const;
    std::vector<std::string> animation_names(Entity e) const;  // in the order of the file; empty while it is loading

    // --- For drawing ---

    // Matrices of all nodes of the entity's model, relative to the entity, between the last two steps. Empty when the
    // entity has no Animator or its model is not loaded; otherwise there is one for each node of the model as it is in
    // the AssetManager now, also right after a reload. Valid until the next call for the same entity, the next step, or
    // a change of the registry.
    std::span<const Mat4> node_matrices(Entity e, float alpha) const;

    // Optional, once per frame before drawing: calculates the matrices of all entities on all threads, so that
    // node_matrices with the same alpha only has to look them up.
    void prepare_matrices(float alpha);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

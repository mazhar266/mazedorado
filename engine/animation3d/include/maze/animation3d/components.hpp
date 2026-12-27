#pragma once
// JSON names and ranges are listed in docs/components.md, how the parts work together in docs/architecture.md.
#include <string>
#include <vector>

#include "maze/core/math.hpp"

namespace maze {

// Plays the animations of a model with nodes or a skin. Next to the component that names the model.
struct Animator {
    std::string animation;                // name in the model; empty: rest pose
    // More animations that are mixed with the first one, for example walk and run after idle. `blend` says where between
    // them: 0 is `animation`, 1 the first of the list, 1.5 half way between the first and the second. All of them run
    // in step: each one is stretched to the same length, so that feet meet the ground together.
    std::vector<std::string> blend_with;
    float blend = 0.0f;
    float speed = 1.0f;
    bool playing = true;
    bool loop = true;
    float blend_seconds = 0.2f;  // mix with what was shown before, when an animation changes

    // Played on top of the first ones, only for one node and everything below it, such as the upper body.
    std::string overlay;  // empty: none
    std::string overlay_node;  // name in the model; empty: the whole model
    float overlay_speed = 1.0f;
    bool overlay_loop = false;

    // Not saved. Seconds in `animation` and `overlay`, 0 when they change. Setting them jumps to that place.
    float time = 0.0f;
    float overlay_time = 0.0f;
    bool operator==(const Animator&) const = default;
};

// Holds an entity at a node of its parent's model, such as a sword in a hand. The parent needs a model; with an Animator
// the entity follows the animation. After each step of the animations, Transform is set from the node and the numbers
// here, so changing Transform has no effect. Everything below the entity follows as usual. The scale of the node is
// left out, because bones often have one that is only meant for the skin. Remove the component to let go: Transform
// then stays as it is.
struct NodeAttachment {
    std::string node;  // name in the parent's model
    Vec3 position;  // relative to the node: metres of the parent, along the axes of the node
    Vec3 rotation;  // degrees
    Vec3 scale{1.0f, 1.0f, 1.0f};
    bool operator==(const NodeAttachment&) const = default;
};

class ComponentRegistry;
void register_animation3d_components(ComponentRegistry& components);  // Animator, NodeAttachment

}  // namespace maze

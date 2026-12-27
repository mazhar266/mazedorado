#include "maze/animation3d/components.hpp"

#include "maze/ecs/component_registry.hpp"

namespace maze {

void register_animation3d_components(ComponentRegistry& components) {
    components.add<Animator>("Animator")
        .field("animation", &Animator::animation, {.help = "Name in the model. Empty: rest pose."})
        .field("blend_with", &Animator::blend_with, {.help = "More animations to mix in, such as walk and run."})
        .field("blend", &Animator::blend,
               {.help = "0: only the first animation, 1: the next one, and so on.", .min = 0})
        .field("speed", &Animator::speed, {.min = 0})
        .field("playing", &Animator::playing)
        .field("loop", &Animator::loop)
        .field("blend_seconds", &Animator::blend_seconds, {.help = "Time to change to another animation.", .min = 0})
        .field("overlay", &Animator::overlay, {.help = "Played on top, on a part of the model."})
        .field("overlay_node", &Animator::overlay_node, {.help = "This node and all below it. Empty: everything."})
        .field("overlay_speed", &Animator::overlay_speed, {.min = 0})
        .field("overlay_loop", &Animator::overlay_loop)
        .only_in(Dimension::Three)
        .since(2);
    components.add<NodeAttachment>("NodeAttachment")
        .field("node", &NodeAttachment::node, {.help = "Node of the parent's model that this entity follows."})
        .field("position", &NodeAttachment::position, {.help = "Relative to the node. Metres."})
        .field("rotation", &NodeAttachment::rotation, {.help = "Relative to the node. Degrees."})
        .field("scale", &NodeAttachment::scale)
        .only_in(Dimension::Three)
        .since(2);
}

}  // namespace maze

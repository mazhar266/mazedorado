#include "maze/animation3d/components.hpp"

#include "maze/animation3d/motion.hpp"
#include "maze/ecs/component_registry.hpp"

namespace maze {
namespace {

void register_motion_components(ComponentRegistry& components) {
    components.add<AnimationLayers>("AnimationLayers")
        .list_field("layers", &AnimationLayers::layers,
                    [](ComponentBuilder<AnimationLayer>& layer) {
                        layer.field("name", &AnimationLayer::name)
                            .field("animation", &AnimationLayer::animation)
                            .list_field("mask", &AnimationLayer::mask,
                                        [](ComponentBuilder<MaskEntry>& entry) {
                                            entry.field("node", &MaskEntry::node)
                                                .field("weight", &MaskEntry::weight, {.min = 0, .max = 1});
                                        })
                            .field("additive", &AnimationLayer::additive)
                            .field("reference", &AnimationLayer::reference)
                            .field("model_space", &AnimationLayer::model_space)
                            .field("weight", &AnimationLayer::weight, {.min = 0, .max = 1})
                            .field("speed", &AnimationLayer::speed, {.min = 0})
                            .field("loop", &AnimationLayer::loop)
                            .field("hold", &AnimationLayer::hold)
                            .field("fade", &AnimationLayer::fade, {.min = 0});
                    })
        .only_in(Dimension::Three)
        .since(2);
    components.add<Locomotion>("Locomotion")
        .field("stance", &Locomotion::stance, {.help = "Name of one of the stances. Empty: the first."})
        .list_field("stances", &Locomotion::stances,
                    [](ComponentBuilder<Stance>& stance) {
                        stance.field("name", &Stance::name)
                            .field("idle", &Stance::idle)
                            .list_field("moves", &Stance::moves,
                                        [](ComponentBuilder<Gait>& gait) {
                                            gait.field("animation", &Gait::animation)
                                                .field("speed", &Gait::speed, {.min = 0})
                                                .field("direction", &Gait::direction);
                                        })
                            .field("turn_left", &Stance::turn_left)
                            .field("turn_right", &Stance::turn_right);
                    })
        .field("feet", &Locomotion::feet, {.help = "Nodes of the left and the right foot."})
        .field("response", &Locomotion::response, {.help = "Seconds until the legs follow a change.", .min = 0})
        .field("blend_seconds", &Locomotion::blend_seconds,
               {.help = "Between stances, walking and standing.", .min = 0})
        .field("min_rate", &Locomotion::min_rate, {.help = "Animations run at least so fast.", .min = 0})
        .field("max_rate", &Locomotion::max_rate, {.min = 0})
        .field("step_length", &Locomotion::step_length,
               {.help = "With FootIK: shorter and more steps, 1 as in the animations.", .min = 0.4, .max = 1.1})
        .only_in(Dimension::Three)
        .since(2);
    components.add<FootIK>("FootIK")
        .field("feet", &FootIK::feet, {.help = "The ankles."})
        .field("toes", &FootIK::toes, {.help = "Where the toes begin, one for each foot."})
        .field("knees", &FootIK::knees, {.help = "Empty: the parents of the feet."})
        .field("thighs", &FootIK::thighs, {.help = "Empty: the parents of the knees."})
        .field("pelvis", &FootIK::pelvis, {.help = "Goes down when the ground is low. Empty: the parent of a thigh."})
        .field("weight", &FootIK::weight, {.min = 0, .max = 1})
        .field("on_ground", &FootIK::on_ground, {.help = "Off: in the air, as in a jump."})
        .field("reach", &FootIK::reach, {.help = "The ground may be so much higher or lower. Metres.", .min = 0})
        .field("max_slope", &FootIK::max_slope, {.help = "Degrees to which feet turn.", .min = 0, .max = 80})
        .field("plant", &FootIK::plant, {.help = "A foot that stands stays where it is."})
        .field("plant_distance", &FootIK::plant_distance, {.help = "Beyond it, the foot makes a step.", .min = 0})
        .field("plant_angle", &FootIK::plant_angle, {.min = 0, .max = 180})
        .field("layers", &FootIK::layers, {.help = "Layers of colliders to stand on. Empty: all."})
        .only_in(Dimension::Three)
        .since(2);
    components.add<HandIK>("HandIK")
        .list_field("hands", &HandIK::hands,
                    [](ComponentBuilder<HeldHand>& hand) {
                        hand.field("hand", &HeldHand::hand)
                            .field("elbow", &HeldHand::elbow)
                            .field("shoulder", &HeldHand::shoulder)
                            .field("target", &HeldHand::target)
                            .field("node", &HeldHand::node)
                            .field("position", &HeldHand::position)
                            .field("rotation", &HeldHand::rotation)
                            .field("world", &HeldHand::world)
                            .field("turn", &HeldHand::turn)
                            .field("pole", &HeldHand::pole)
                            .field("weight", &HeldHand::weight, {.min = 0, .max = 1})
                            .field("seconds", &HeldHand::seconds, {.min = 0});
                    })
        .only_in(Dimension::Three)
        .since(2);
    const auto chain_link = [](ComponentBuilder<ChainLink>& link) {
        link.field("node", &ChainLink::node)
            .field("share", &ChainLink::share, {.min = 0, .max = 1})
            .field("max_yaw", &ChainLink::max_yaw, {.min = 0, .max = 180})
            .field("max_pitch", &ChainLink::max_pitch, {.min = 0, .max = 90});
    };
    components.add<LookAt>("LookAt")
        .list_field("chain", &LookAt::chain, chain_link)
        .field("eyes", &LookAt::eyes, {.help = "Nodes of the eyes."})
        .field("eye_yaw", &LookAt::eye_yaw, {.help = "Eyes turn at most so far. Degrees.", .min = 0, .max = 90})
        .field("eye_pitch", &LookAt::eye_pitch, {.min = 0, .max = 90})
        .field("forward", &LookAt::forward, {.help = "Where the face looks in the rest pose."})
        .field("target", &LookAt::target, {.help = "Name of an entity. Empty: position is a place in the world."})
        .field("node", &LookAt::node, {.help = "Node of the target's model."})
        .field("position", &LookAt::position, {.help = "Relative to the target, or in the world."})
        .field("weight", &LookAt::weight, {.min = 0, .max = 1})
        .field("seconds", &LookAt::seconds, {.help = "The head needs so long.", .min = 0})
        .field("max_angle", &LookAt::max_angle, {.help = "Does not look further behind.", .min = 0, .max = 170})
        .only_in(Dimension::Three)
        .since(2);
    components.add<Aim>("Aim")
        .list_field("chain", &Aim::chain, chain_link)
        .field("node", &Aim::node, {.help = "This node points there. Empty: the angles are added to the animation."})
        .field("axis", &Aim::axis, {.help = "Of the node. 0: what is forward in the rest pose."})
        .field("yaw", &Aim::yaw, {.help = "Degrees to the left of the entity's forward direction."})
        .field("pitch", &Aim::pitch, {.help = "Degrees up."})
        .field("max_yaw", &Aim::max_yaw, {.min = 0, .max = 180})
        .field("max_pitch", &Aim::max_pitch, {.min = 0, .max = 89})
        .field("weight", &Aim::weight, {.min = 0, .max = 1})
        .field("seconds", &Aim::seconds, {.min = 0})
        .only_in(Dimension::Three)
        .since(2);
    components.add<Face>("Face")
        .list_field("shapes", &Face::shapes,
                    [](ComponentBuilder<FaceShape>& shape) {
                        shape.field("name", &FaceShape::name)
                            .field("animation", &FaceShape::animation)
                            .list_field("nodes", &FaceShape::nodes,
                                        [](ComponentBuilder<ShapeNode>& node) {
                                            node.field("node", &ShapeNode::node)
                                                .field("rotation", &ShapeNode::rotation)
                                                .field("position", &ShapeNode::position);
                                        })
                            .field("weight", &FaceShape::weight, {.min = 0, .max = 1});
                    })
        .field("blink", &Face::blink, {.help = "Shape with closed eyes."})
        .field("mouth", &Face::mouth, {.help = "Shape with an open mouth."})
        .field("mouth_narrow", &Face::mouth_narrow, {.help = "Shape with a round mouth, for variety."})
        .field("brows", &Face::brows, {.help = "Shape with raised brows."})
        .field("look_down", &Face::look_down, {.help = "Shape of the lids when the eyes of LookAt look down."})
        .field("eyes", &Face::eyes, {.help = "Nodes of the eyes."})
        .field("blink_seconds", &Face::blink_seconds, {.help = "Between two blinks, on average. 0: never.", .min = 0})
        .field("eye_motion", &Face::eye_motion, {.help = "Degrees of small movements.", .min = 0, .max = 20})
        .field("voice_gain", &Face::voice_gain, {.min = 0})
        .only_in(Dimension::Three)
        .since(2);
    components.add<SpringBones>("SpringBones")
        .list_field("chains", &SpringBones::chains,
                    [](ComponentBuilder<SpringChain>& chain) {
                        chain.field("root", &SpringChain::root)
                            .field("end", &SpringChain::end)
                            .field("stiffness", &SpringChain::stiffness, {.min = 0, .max = 1})
                            .field("damping", &SpringChain::damping, {.min = 0, .max = 1})
                            .field("gravity", &SpringChain::gravity)
                            .field("inertia", &SpringChain::inertia, {.min = 0, .max = 1})
                            .field("wind", &SpringChain::wind, {.min = 0})
                            .field("radius", &SpringChain::radius, {.min = 0})
                            .field("max_angle", &SpringChain::max_angle, {.min = 0, .max = 180})
                            .field("tip", &SpringChain::tip, {.min = 0})
                            .field("linked", &SpringChain::linked)
                            .field("loop", &SpringChain::loop);
                    })
        .list_field("colliders", &SpringBones::colliders,
                    [](ComponentBuilder<SpringCollider>& collider) {
                        collider.field("node", &SpringCollider::node)
                            .field("from", &SpringCollider::from)
                            .field("to", &SpringCollider::to)
                            .field("to_node", &SpringCollider::to_node)
                            .field("radius", &SpringCollider::radius, {.min = 0});
                    })
        .field("weight", &SpringBones::weight, {.help = "0: as in the animation.", .min = 0, .max = 1})
        .only_in(Dimension::Three)
        .since(2);
}

}  // namespace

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
        .field("inertial", &Animator::inertial,
               {.help = "A change keeps the movement of the body, instead of mixing both animations.", .since = 2})
        .field("hold", &Animator::hold, {.help = "Off: without loop, the animation gives the body back.", .since = 2})
        .field("animations_from", &Animator::animations_from,
               {.asset_type = "model", .help = "Models whose animations this one can play, too.", .since = 2})
        .field("detail", &Animator::detail,
               {.help = "2: faces and feet are exact twice as far from the camera. 0: always.", .min = 0, .since = 2})
        .only_in(Dimension::Three)
        .since(2);
    components.add<NodeAttachment>("NodeAttachment")
        .field("node", &NodeAttachment::node, {.help = "Node of the parent's model that this entity follows."})
        .field("position", &NodeAttachment::position, {.help = "Relative to the node. Metres."})
        .field("rotation", &NodeAttachment::rotation, {.help = "Relative to the node. Degrees."})
        .field("scale", &NodeAttachment::scale)
        .only_in(Dimension::Three)
        .since(2);
    register_motion_components(components);
}

}  // namespace maze

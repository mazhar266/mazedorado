#pragma once
// What a body does on top of its animations: feet on the ground, hands that hold something, looking, aiming, a face, and
// chains that swing. Each part is a component next to Animator, and works without the others. Nodes have the names of
// the model, so every skeleton can be used. The rest pose tells the engine what it cannot know otherwise: how high the
// ankle is, where the face looks, how long the legs are. JSON names and ranges are in docs/components.md, the order in
// which the parts change the pose in docs/architecture.md.
//
// Fields without a place in JSON are the state that scripts set and that is not saved.
#include <cstdint>
#include <string>
#include <vector>

#include "maze/core/math.hpp"
#include "maze/ecs/entity.hpp"

namespace maze {

// --- Animation -------------------------------------------------------------------------------------------------------

// So much of a layer counts for a node and everything below it, until another entry of the list.
struct MaskEntry {
    std::string node;
    float weight = 1.0f;
    bool operator==(const MaskEntry&) const = default;
};

struct AnimationLayer {
    std::string name;             // for scripts
    std::string animation;        // empty: the layer does nothing
    std::vector<MaskEntry> mask;  // empty: the whole model
    bool additive = false;        // adds the movement of the animation to what is below, instead of replacing it
    std::string reference;  // additive: the movement counts from the first moment of this animation; empty: from its own
    bool model_space = false;  // keeps the direction that nodes have in the model, whatever the hips do
    float weight = 1.0f;
    float speed = 1.0f;
    bool loop = true;
    bool hold = false;   // without loop: stays at the last moment, instead of going away
    float fade = 0.2f;   // seconds to come, to go and to change
    float time = 0.0f;   // not saved
    bool restart = false;  // not saved
    bool operator==(const AnimationLayer&) const = default;
};
struct AnimationLayers {  // on top of `animation` and `overlay` of Animator, from the first to the last
    std::vector<AnimationLayer> layers;
    bool operator==(const AnimationLayers&) const = default;
};

struct Gait {
    std::string animation;   // of one cycle, in place
    float speed = 0.0f;      // metres per second; 0: speed and direction are measured from the feet
    float direction = 0.0f;  // degrees: 0 forward, 90 left, 180 back
    bool operator==(const Gait&) const = default;
};
struct Stance {
    std::string name;
    std::string idle;
    std::vector<Gait> moves;
    std::string turn_left, turn_right;  // turns on the spot, by any angle
    bool operator==(const Stance&) const = default;
};
// Shown while Animator::animation is empty: stands, walks and runs in the direction in which the entity moves.
struct Locomotion {
    std::string stance;  // empty: the first
    std::vector<Stance> stances;
    std::vector<std::string> feet;  // left and right, for speed and phase
    float response = 0.12f;         // seconds in which the legs follow a change of the movement
    float blend_seconds = 0.3f;     // between stances, and between standing and walking
    float min_rate = 0.7f, max_rate = 1.4f;  // how much slower or faster an animation may run
    // Not saved. The movement in the world that a script wants; without it, that of the entity counts.
    bool given = false;
    Vec3 velocity;
    bool operator==(const Locomotion&) const = default;
};

// --- Bodies in the world ---------------------------------------------------------------------------------------------

// Puts feet on the ground: on slopes, steps and moving platforms. Needs colliders on the ground.
struct FootIK {
    std::vector<std::string> feet;    // the ankles
    std::vector<std::string> toes;    // where the toes begin; empty: the foot is stiff
    std::vector<std::string> knees;   // empty: the parent of the foot
    std::vector<std::string> thighs;  // empty: the parent of the knee
    std::string pelvis;               // is lowered and raised; empty: the parent of the first thigh
    float weight = 1.0f;
    bool on_ground = true;  // false: in the air, the legs move as in the animation
    float reach = 0.45f;    // the ground may be so much higher or lower than the entity
    float max_slope = 40.0f;
    bool plant = true;              // a foot that stands stays where it is
    float plant_distance = 0.22f;   // from where the animation wants it; beyond, it makes a step
    float plant_angle = 45.0f;
    std::vector<std::string> layers;  // of the colliders; empty: all
    bool operator==(const FootIK&) const = default;
};

struct HeldHand {
    std::string hand;
    std::string elbow, shoulder;  // empty: the parent, and its parent
    std::string target;           // name of an entity; empty: this one
    std::string node;             // of the target's model; empty: the entity itself
    Vec3 position, rotation;      // relative to it, or in the world
    bool world = false;
    bool turn = true;  // turns the hand, too
    Vec3 pole;         // where the elbow points, along the axes of the entity; 0: as in the animation
    float weight = 0.0f;
    float seconds = 0.2f;  // to take hold and to let go
    Entity entity;         // not saved: instead of `target`
    bool operator==(const HeldHand&) const = default;
};
struct HandIK {
    std::vector<HeldHand> hands;
    bool operator==(const HandIK&) const = default;
};

struct ChainLink {
    std::string node;
    float share = 1.0f;  // of the way that is still missing, from the first node to the last
    float max_yaw = 90.0f, max_pitch = 90.0f;
    bool operator==(const ChainLink&) const = default;
};
struct LookAt {
    std::vector<ChainLink> chain;   // from the spine to the head; the last one looks
    std::vector<std::string> eyes;  // they reach the target first and stay on it while the head follows
    float eye_yaw = 28.0f, eye_pitch = 18.0f;
    Vec3 forward{0.0f, 0.0f, -1.0f};  // where the face looks in the rest pose, along the axes of the entity
    std::string target;               // name of an entity; empty: `position` is a place in the world
    std::string node;                 // of the target's model
    Vec3 position;                    // relative to the target
    float weight = 0.0f;
    float seconds = 0.4f;      // the head follows with this delay
    float max_angle = 110.0f;  // what lies further behind is not looked at
    Entity entity;             // not saved: instead of `target`
    bool operator==(const LookAt&) const = default;
};

struct Aim {  // turns the upper body up and down and to the sides
    std::vector<ChainLink> chain;  // from the lowest node to the highest
    std::string node;  // points exactly there, such as a rifle; empty: the angles are added to the animation
    Vec3 axis;         // of `node`; 0: the one that points forward in the rest pose
    float yaw = 0.0f, pitch = 0.0f;  // degrees from the forward direction of the entity: to the left, and up
    float max_yaw = 80.0f, max_pitch = 70.0f;
    float weight = 0.0f;
    float seconds = 0.08f;
    bool operator==(const Aim&) const = default;
};

// --- Faces and what hangs down ---------------------------------------------------------------------------------------

struct ShapeNode {
    std::string node;
    Vec3 rotation, position;  // along the axes of the entity in the rest pose
    bool operator==(const ShapeNode&) const = default;
};
struct FaceShape {
    std::string name;
    std::string animation;  // its last moment, as the difference from the rest pose
    std::vector<ShapeNode> nodes;
    float weight = 0.0f;
    float seconds = 0.25f;  // not saved: to change the weight
    bool operator==(const FaceShape&) const = default;
};
struct Face {
    std::vector<FaceShape> shapes;
    // Names of shapes that move by themselves; empty: none. `look_down`: lids that follow the eyes of LookAt.
    std::string blink, mouth, mouth_narrow, brows, look_down;
    std::vector<std::string> eyes;
    float blink_seconds = 4.0f;  // between two blinks, on average; 0: never
    float eye_motion = 1.5f;     // degrees of small movements of the eyes
    float voice_gain = 1.0f;
    std::uint64_t voice = 0;  // not saved: the mouth follows this voice of the audio system
    bool blink_now = false;   // not saved
    bool operator==(const Face&) const = default;
};

struct SpringChain {
    std::string root;  // turns, too. The chain goes on with the first child of each node
    std::string end;   // empty: to the last
    float stiffness = 0.1f;  // 0: hangs freely, 1: stays as in the animation
    float damping = 0.15f;
    float gravity = 1.0f;
    float inertia = 1.0f;  // how much of the movement of the body it feels
    float wind = 1.0f;
    float radius = 0.02f;
    float max_angle = 90.0f;  // from the animation
    float tip = 0.0f;         // length beyond the last node; 0: as long as the bone before
    bool linked = false;      // joined with the chain before it in the list, as in a cloth
    bool loop = false;        // of the last one: joined with the first one of the cloth too, as in a skirt
    bool operator==(const SpringChain&) const = default;
};
struct SpringCollider {  // a capsule
    std::string node;
    Vec3 from, to;        // along the axes of the node
    std::string to_node;  // instead of `to`
    float radius = 0.1f;
    bool operator==(const SpringCollider&) const = default;
};
struct SpringBones {
    std::vector<SpringChain> chains;
    std::vector<SpringCollider> colliders;
    float weight = 1.0f;
    bool operator==(const SpringBones&) const = default;
};

}  // namespace maze

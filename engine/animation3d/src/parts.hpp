#pragma once
// The parts that change a pose after the animations: each one has a plan, made from the component and the model on the
// main thread, and a state that lives from step to step. `solve` runs on any thread and may only read the registry.
#include <array>
#include <optional>

#include "maze/animation3d/animation_system.hpp"
#include "maze/animation3d/motion.hpp"
#include "mixer.hpp"
#include "rig.hpp"

namespace maze::motion {

// Where the model is, and what is around it.
struct Place {
    Pose world;  // of the model
    float dt = 0.0f;
    Entity entity;
    const AnimationSurroundings* around = nullptr;
    Vec3 to_model(Vec3 p) const { return relative(world, Pose{p, {}, {1, 1, 1}}).position; }
    Vec3 to_world(Vec3 p) const { return world.position + rotate(world.rotation, world.scale * p); }
    Vec3 direction_to_model(Vec3 d) const { return rotate(conjugate(world.rotation), d); }
};

// --- Feet ---

class Feet {
public:
    // Looks the nodes up again when the component or the model has changed.
    void plan(const FootIK& settings, const ModelData& model, const std::string& name, bool new_model);
    // `stride`: how long the steps are, compared with the animation.
    void solve(const Rig& rig, const Place& place, bool on_ground, float stride);
    float gradient() const { return now_.gradient.value; }  // of the way, metres up for each metre
    const std::vector<Hinge>& hinges() const { return hinges_; }  // the knees
    void remember() { before_ = now_; }                     // before solve
    void go_back() { now_ = before_; }   // to solve the same step once more

private:
    static constexpr std::size_t kMaxFeet = 8;
    struct Leg {
        Limb limb;
        int toe = -1;
        float ankle_height = 0.0f, toe_height = 0.0f;  // in the rest pose
        float length = 1.0f;
        Vec3 hip;    // place of the thigh in the rest pose
        Vec3 knee;   // where the knee points in the rest pose, along the axes of the thigh
        Vec3 front;  // where the foot points, along its own axes
        Vec3 heel;   // the sole below it, from the ankle, along the axes of the foot
    };
    struct Foot {
        bool known = false;
        // Of the animation, in the last step: in the world and in the model.
        Vec3 ankle, heel_at, toe, heel_in_model, toe_in_model;
        Vec3 heading;       // of the foot, in the world
        Vec3 ground_moved;  // by a platform, in the last step
        float touch = 0.0f;   // 1: it stands
        float speed = 0.0f;   // in the world, while it is in the air
        Vec3 shift;           // of the ankle from the animation; y is 0
        float turned = 0.0f;  // degrees from the animation
        Follow<float> ground;  // height in the world
        Follow<Vec3> normal;
        Follow<float> heel;  // lifted by so many metres to make the leg longer
        float step = -1.0f;  // seconds since it began to step to a better place; -1: it does not
        Vec3 step_shift;
        float step_turned = 0.0f;
        float still = 0.0f;  // seconds that it has been standing
    };
    struct Memory {
        std::vector<Foot> feet;
        Follow<float> body;      // height of the entity as the pelvis sees it, in the world
        Follow<float> presence;  // 1 on the ground, 0 in the air
        Follow<Vec3> way;         // where the entity goes, in the world; length 1
        Follow<float> gradient;
        Vec3 last_position;
        float last_limit = 0.0f, limit_speed = 0.0f, last_body = 0.0f;
        bool started = false, was_active = false;
    };
    FootIK settings_;
    std::vector<Hinge> hinges_;
    std::vector<Leg> legs_;
    int pelvis_ = -1;
    Memory now_, before_;
};

// --- Hands ---

class Hands {
public:
    struct Goal {  // where a hand has to be, found on the main thread
        bool in_world = false;
        int node = -1;  // of the own model, when not in the world; -1: the entity
        Pose local;
    };
    void plan(const HandIK& settings, const ModelData& model, const std::string& name, bool new_model);
    std::vector<std::optional<Goal>> goals;  // for each hand; nothing: the target does not exist
    void solve(const Rig& rig, const Place& place, Vec3 model_offset);
    void remember() { before_ = holds_; }
    void go_back() { holds_ = before_; }

private:
    struct Arm {
        Limb limb;
        Vec3 elbow;  // where it points in the rest pose
    };
    struct Hold {
        float part = 0.0f;  // 0 to 1, with constant speed
        bool known = false;
        Pose last, shown;  // the goal in the model, and what is shown while it changes
        std::string name;  // of the goal, with the next three
        Entity entity;
        int node = -1;
        bool world = false;
        Vec3 gap;  // left from a change of the goal
        Quat turn;
    };
    HandIK settings_;
    std::vector<Arm> arms_;
    std::vector<Hold> holds_, before_;
};

// --- Looking and aiming ---

struct Link {
    int node;
    float share, max_yaw, max_pitch;
};

class Look {
public:
    void plan(const LookAt& settings, const ModelData& model, const std::string& name, bool new_model);
    std::optional<Vec3> goal;  // in the world; nothing: there is no target
    // `eye_motion`: small movements of living eyes, on top.
    void solve(const Rig& rig, const Place& place, Angles eye_motion);
    void remember() { before_ = now_; }
    void go_back() { now_ = before_; }
    bool has_eyes() const { return !eyes_.empty(); }
    bool shifted() const { return now_.shifted; }  // the eyes jumped to something else in this step
    float eye_pitch() const { return now_.eyes.empty() ? 0.0f : now_.eyes.front().pitch; }

private:
    struct Eye {
        int node;
        Quat rest;
    };
    struct Memory {
        Follow<float> yaw, pitch;  // of the head, from the animation
        float eye_weight = 0.0f;
        std::vector<Angles> eyes;  // from straight ahead
        Vec3 goal;
        bool sees = false, shifted = false;
    };
    LookAt settings_;
    std::vector<Link> chain_;
    std::vector<Eye> eyes_;
    Vec3 forward_;
    Quat head_rest_;
    Memory now_, before_;
};

class FacePart {
public:
    void plan(const Face& settings, const ModelData& model, const Clips& clips, const std::string& name,
              std::uint32_t seed, bool new_model);
    bool blink_now = false;
    // Once per step. `voice`: loudness from 0 to 1; nothing: it does not speak.
    void think(float dt, std::optional<float> voice, bool looks_elsewhere, bool near);
    Angles eye_motion() const { return now_.eyes; }
    void solve(const Rig& rig, float eye_pitch, bool near) const;
    void move_eyes(const Rig& rig) const;  // when LookAt does not do it
    void remember() {}  // `solve` changes nothing
    void go_back() {}

private:
    struct Change {
        int node;
        Quat turn;  // with the axes of the node
        Vec3 way;   // with those of its parent
    };
    struct Memory {
        std::uint64_t random = 1;
        std::vector<Follow<float>> weights;  // of the shapes
        float until_blink = 1.0f, blink = -1.0f;  // seconds; since it began, or -1
        float until_look = 0.5f;
        Angles look, eyes;  // where the eyes jump to, and where they are
        float level = 0.0f, open = 0.0f, narrow = 0.0f, form = 0.0f, raise = 0.0f, brows = 0.0f;
        bool falling = true;
        float presence = 1.0f;  // 0: too far away to be seen
    };
    float random();
    Face settings_;
    std::vector<std::vector<Change>> shapes_;
    std::vector<int> eyes_;
    std::vector<Quat> forward_;  // of the eyes in the rest pose
    int blink_ = -1, mouth_ = -1, narrow_ = -1, brows_ = -1, down_ = -1;
    Memory now_;
};

class Springs {
public:
    void plan(const SpringBones& settings, const ModelData& model, const std::string& name, bool new_model);
    void solve(const Rig& rig, const Place& place, bool near);
    void remember() { before_ = now_; }
    void go_back() { now_ = before_; }

private:
    struct Chain {
        std::size_t settings = 0;
        std::vector<int> joints;
        Vec3 tip;  // beyond the last joint, along its axes
        std::vector<int> links;  // chains beside it, in a cloth
    };
    struct Capsule {
        int node = -1, to_node = -1;
        Vec3 from, to;
        float radius = 0.0f;
    };
    struct Point {  // in the world
        Vec3 at, speed;
        Vec3 goal;  // where the animation had it in the last step
        Vec3 last;
    };
    struct Memory {
        std::vector<std::vector<Point>> chains;  // for each joint, and one for the tip
        Pose world;
        bool known = false;
        float presence = 1.0f;  // 0: too far away to be seen
    };
    SpringBones settings_;
    std::vector<Chain> chains_;
    std::vector<Capsule> colliders_;
    Memory now_, before_;
};

class AimPart {
public:
    void plan(const Aim& settings, const ModelData& model, const std::string& name, bool new_model);
    // `steady`: the pose without additive layers, so that recoil and breathing are not aimed away.
    void solve(const Rig& rig, const Rig& steady, const Place& place);
    void remember() { before_ = now_; }
    void go_back() { now_ = before_; }

private:
    struct Memory {
        Follow<float> weight, yaw, pitch;
    };
    Aim settings_;
    std::vector<Link> chain_;
    int node_ = -1;
    Vec3 axis_;
    Memory now_, before_;
};

}  // namespace maze::motion

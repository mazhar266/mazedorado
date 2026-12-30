#pragma once
// Standing, walking and running in any direction: the component Locomotion. What it shows lies below everything that
// Animator plays.
#include <array>
#include <map>
#include <memory>

#include "maze/animation3d/motion.hpp"
#include "mixer.hpp"

namespace maze::motion {

// What the feet of an animation say about it. Measured once for all entities with the same animations.
struct Measured {
    bool walks = false;
    float speed = 0.0f, direction = 0.0f;  // of the body, as in Gait
    float middle[2] = {0.0f, 0.5f};  // when the left and the right foot carry the body, as a part of the cycle
    float down[2] = {0.0f, 0.5f};    // when they come down
    std::vector<float> turned;  // the way of the hips about the vertical axis, in equal steps of the time; degrees
};
class Measurements {
public:
    const Measured& of(const Clips& clips, int clip, const std::array<int, 2>& feet);
    void forget_unused();

private:
    struct Key {
        const Clips* clips;
        int clip;
        std::array<int, 2> feet;
        auto operator<=>(const Key&) const = default;
    };
    struct Entry {
        std::weak_ptr<const Clips> clips;
        Measured measured;
    };
    std::map<Key, Entry> all_;
};

class Walker {
public:
    // Main thread.
    void plan(const Locomotion& settings, const std::shared_ptr<const Clips>& clips, const std::string& name,
              Measurements& measurements, bool new_model);
    // `velocity`: metres per second in the world, for an entity of usual size. `yaw`: degrees of the entity in the world.
    // `first_moment`: seconds, so that not all people breathe together.
    struct Input {
        Vec3 velocity;
        float yaw = 0.0f;
        float dt = 0.0f;
        float first_moment = 0.0f;
        // With FootIK, steps can be shorter or longer than in the animation. `gradient`: metres up or down for each metre.
        bool any_stride = false;
        float gradient = 0.0f;
    };
    void advance(const Input& input);  // main thread; finds the steps
    struct Step {
        const std::string* animation;
        bool left;
    };
    const std::vector<Step>& steps() const { return steps_; }  // of feet, in the last step
    float stride() const {
        return kind_ == Kind::Move ? stride_ : 1.0f;
    }  // length of the steps; 1: as in the animation
    const std::vector<Hinge>& hinges() const { return hinges_; }  // the knees
    bool changing() const { return inertia_.active(); }
    void solve(const Poses& rest, Poses& out);  // any thread
    void peek(const Poses& rest, Poses& out, float ahead) const;  // so many seconds later, without the inertia

private:
    struct Move {
        int clip = -1;
        float speed = 0.0f, direction = 0.0f, seconds = 1.0f;
        float middle[2] = {0.0f, 0.5f}, down[2] = {0.0f, 0.5f};
    };
    struct Turn {
        int clip = -1;
        float seconds = 0.0f;
        std::vector<float> turned;
    };
    struct Set {
        std::string name;
        int idle = -1;
        float idle_seconds = 0.0f;
        std::vector<Move> moves;
        Turn turns[2];  // left, right
    };
    enum class Kind { Stand, Move, Turn };
    void weigh(const Set& set, float speed, float direction);
    void sample_now(const Poses& rest, Poses& out, float ahead) const;
    void find_phase(const Poses& rest);
    static float time_at(const Move& move, float phase);  // in the animation
    static float phase_at(const Move& move, float moment);  // the other way round; `moment` is a part of the cycle
    float turn_time(const Turn& turn, float degrees) const;

    std::shared_ptr<const Clips> clips_;
    Locomotion settings_;
    std::vector<Set> sets_;
    std::array<int, 2> feet_{-1, -1};
    std::vector<Hinge> hinges_;

    Kind kind_ = Kind::Stand;
    std::size_t set_ = 0;
    Follow<Vec3> velocity_;  // in the world, so that turning costs no time
    Follow<Vec3> drift_;  // the same over a longer time, for who turns round all the time
    Follow<float> busy_;  // and its size
    Vec3 went_;
    float restless_ = 0.0f;  // turns in the last moments
    bool to_and_fro_ = false;
    float phase_ = 0.0f;  // 0: the left foot carries the body, 0.5: the right one
    float rate_ = 1.0f;  // of the phase, per second
    float stride_ = 1.0f;
    float idle_time_ = 0.0f;
    int turn_ = 0;
    float turn_seconds_ = 0.0f, turn_degrees_ = 0.0f, still_ = 0.0f;
    float yaw_ = 0.0f, turning_ = 0.0f;
    std::vector<float> weights_, last_weights_;  // of the moves
    std::vector<Step> steps_;
    bool started_ = false, cut_ = false, find_phase_ = false;
    float dt_ = 0.0f;  // since the last pose
    Inertia inertia_;
    Poses shown_;
};

}  // namespace maze::motion

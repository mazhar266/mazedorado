#pragma once
// The pose of one model while it is changed, and the calculations that all parts share. "In the model" means: relative
// to the model's origin, along its axes.
#include <cmath>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "maze/core/math3d.hpp"
#include "maze/model/model.hpp"

namespace maze::motion {

using Poses = std::vector<Pose>;

inline constexpr Vec3 kUp{0.0f, 1.0f, 0.0f};

// --- Numbers ---

inline float clamp01(float v) { return v > 0.0f ? std::min(v, 1.0f) : 0.0f; }
inline float smooth(float t) {  // 0 to 1 without a corner at the ends
    t = clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}
inline float approach(float from, float to, float most) { return from + std::clamp(to - from, -most, most); }
inline Vec3 flat(Vec3 v) { return {v.x, 0.0f, v.z}; }

// e^-x, precise to a thousandth, and the same on every system.
inline float decay(float x) { return 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x); }
// The part of a way that is left after dt, when a hundredth is left after `seconds`.
inline float rest_after(float dt, float seconds) { return seconds > 0.0f ? decay(4.6f * dt / seconds) : 0.0f; }

// Follows a target without overshoot and without a jump of the speed; a hundredth of the way is left after `seconds`.
template <class T> struct Follow {
    T value{};
    T speed{};
    void step(T target, float seconds, float dt) {
        if (!(seconds > 0.0f)) {
            value = target;
            speed = T{};
            return;
        }
        const float w = 6.64f / seconds, e = decay(w * dt);
        const T way = value - target, j = speed + way * w;
        value = target + (way + j * dt) * e;
        speed = (speed - j * (w * dt)) * e;
    }
    void set(T v) { *this = {v, T{}}; }
};

// --- Rotations ---

Quat from_to(Vec3 from, Vec3 to);  // the shortest rotation between two directions of length 1
Quat part_of(Quat q, float t);     // 0: none, 1: q; the shorter way round
// The rotation that has these as its x and y axes, as far as possible.
Quat from_axes(Vec3 x, Vec3 y);
struct Angles {  // of a direction, in degrees; 0, 0 is -z
    float yaw = 0.0f;    // to the left
    float pitch = 0.0f;  // up
};
Angles angles_of(Vec3 direction);
Vec3 direction_of(Angles angles);
inline float wrap(float degrees) { return std::remainder(degrees, 360.0f); }

// --- The pose ---

class Rig {
public:
    // `local` has one entry per node and must live as long as the rig.
    Rig(const ModelData& model, Poses& local) : model(&model), local(&local) {}

    const ModelData* model;
    Poses* local;

    int parent(int node) const { return model->nodes[static_cast<std::size_t>(node)].parent; }
    Pose& at(int node) const { return (*local)[static_cast<std::size_t>(node)]; }
    Pose place(int node) const;         // in the model; -1: the model itself
    void turn(int node, Quat rotation) const;       // about the node's own place, with axes of the model
    void set_rotation(int node, Quat rotation) const;  // in the model
    void move(int node, Vec3 way) const;               // in the model
};

struct Limb {
    int top = -1, middle = -1, tip = -1;
    bool ok() const { return top >= 0; }
};
// Finds tip, middle and top by name; empty names mean the parent of the next one. Not ok() with a warning when the
// model does not have them or when they are not below each other.
Limb find_limb(const ModelData& model, const std::string& model_name, std::string_view what, const std::string& tip,
               const std::string& middle, const std::string& top);
bool is_below(const ModelData& model, int node, int top);  // also when they are the same

// Bends a limb so that its tip gets to `target`, in the model. The middle joint stays in the plane it is bent in now;
// with `pole` it points in that direction as far as `pole_weight` says. `straight` is where it bends to when it is not
// bent at all. The tip keeps its rotation in the model. The limb is never stretched: near its full length it comes to
// the target more and more slowly, so that the joint does not snap.
void solve_limb(const Rig& rig, const Limb& limb, Vec3 target, Vec3 pole, float pole_weight, Vec3 straight);

// A joint that bends to one side only, such as a knee.
struct Hinge {
    Limb limb;
    Vec3 side;  // where the middle joint goes when it bends, along the axes of the top
};
Hinge hinge_of(const Rig& rest, const Limb& limb);  // as the rest pose bends it, or else forward
// A joint that is bent to the wrong side is mirrored, so nothing jumps while it goes through the straight limb.
void keep_side(const Rig& rig, const Hinge& hinge);

// Places of all nodes in the model.
void places_of(const ModelData& model, const Poses& local, Poses& result);
Poses rest_pose(const ModelData& model);
// Writes the place, rotation or scale of `pose` that the channel has at that time; nothing if it has no keys.
void sample_channel(const AnimationChannel& channel, float time, Pose& pose);

int find_node(const ModelData& model, const std::string& model_name, std::string_view what, const std::string& name);

}  // namespace maze::motion

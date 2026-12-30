#pragma once
// The component AnimationLayers: animations on top of the body, each for a part of the joints.
#include "maze/animation3d/motion.hpp"
#include "mixer.hpp"

namespace maze::motion {

class LayerStack {
public:
    struct Passed {  // what scripts are told
        const std::string* animation;
        const std::string* event;  // nullptr: the animation has ended
    };
    // Main thread. Starts and ends animations; changes `time`, `restart` and, at their end, `animation` of the component.
    // `inertial`: a layer that replaces changes its animation at once, and the caller makes the change smooth: then
    // `cut` is set.
    void advance(AnimationLayers& settings, const Clips& clips, const std::string& name, const Poses& rest,
                 bool inertial, float dt, bool new_model);
    std::span<const Passed> passed() const { return passed_; }
    bool cut = false;

    bool has_additive() const;
    // Any thread. First all that replace, then all that add.
    void replace(const Clips& clips, Poses& pose, float ahead) const;
    void add(const Clips& clips, Poses& pose) const;

private:
    struct Play {
        std::string name;
        Layer layer;
        std::vector<MaskEntry> entries;
        std::vector<float> mask;  // by node
        std::string reference;    // name of the animation that `ground` comes from
        Poses ground;             // additive: what the movement counts from
        float presence = 0.0f, weight = 0.0f, time = 0.0f, fade = 0.2f;
        bool additive = false, model_space = false;
        float shown() const { return smooth(presence) * weight; }
    };
    std::vector<Play> plays_;
    std::vector<Passed> passed_;
};

}  // namespace maze::motion

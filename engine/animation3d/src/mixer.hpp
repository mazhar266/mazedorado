#pragma once
// Animations that play: which ones, how far they are, what they pass on the way, and how several of them become one
// pose. Layers of the component AnimationLayers and movement are built from the same pieces.
#include <memory>
#include <string>
#include <vector>

#include "rig.hpp"

namespace maze::motion {

// The animations that one model can play: its own ones, then those of other models that have joints with the same names.
//
// The animations of other models are not copied, however many people use them: each joint has a rule that turns its pose
// into one of this model.
struct Clips : std::enable_shared_from_this<Clips> {
    std::vector<const ModelAnimation*> list;  // their nodes are those of the model that has them
    int find(std::string_view name) const;  // -1: none
    const ModelAnimation& at(int i) const { return *list[static_cast<std::size_t>(i)]; }

    // Writes the nodes of this model that the animation moves; of these only the ones that are true in `only`.
    void sample(int i, float time, std::span<Pose> pose, const std::vector<bool>* only = nullptr) const;

    // Those of `from` count relative to the rest pose of each model, rotations and positions, the latter with the size
    // of the model.
    static std::shared_ptr<const Clips> make(std::shared_ptr<const ModelData> model,
                                             std::vector<std::shared_ptr<const ModelData>> from);
    std::shared_ptr<const ModelData> model;
    std::vector<std::shared_ptr<const ModelData>> from;

private:
    struct Joint {  // of another model
        int node = -1;  // of this one
        bool turns = false;
        Quat turn;
        Vec3 from, to;  // places at rest
    };
    struct Library {
        std::vector<Joint> joints;
        float size = 1.0f;
    };
    struct Borrowed {
        int library = -1;  // -1: the animation belongs to this model
        std::vector<std::uint16_t> channels;  // that move something
    };
    std::vector<Library> libraries_;
    std::vector<Borrowed> borrowed_;  // for each of `list`
};

// One animation, or several that run in step, or nothing. "Nothing" shows what lies below: the rest pose, or for an
// overlay the pose of the whole body.
struct Source {
    std::vector<int> animations;  // in Clips; -1: missing, counts as nothing
    float blend = 0.0f;  // place in the list
    float time = 0.0f;  // seconds in the first one
    float speed = 1.0f;
    bool loop = true;
    bool ended = false;
    bool at_start = true;  // the moment `time` was not looked at for events yet
    int speaker = -1;  // the animation whose events count, see Events
    std::vector<const AnimationEvent*> passed;  // in this pass; they belong to the model
    float fade = 0.0f;  // seconds since it began to replace the sources before it
    float fade_seconds = 0.0f;
    Poses frozen;  // not empty: a fixed pose instead of animations

    float weight() const { return fade_seconds > 0.0f ? std::min(fade / fade_seconds, 1.0f) : 1.0f; }
};

// What a component asks for.
struct Wanted {
    const std::string& name;
    const std::vector<std::string>& more;
    float blend, speed;
    bool loop;
    float& time;
};

struct Layer {
    std::string name;
    std::vector<std::string> more;
    std::vector<Source> sources;  // the last one is what the component asks for
    bool restart = false;  // play it from the start in the next step

    Source make_source(const Clips& clips, const std::string& model_name, const Wanted& wanted) const;
    // For a model that is new or was loaded again: only what the component asks for now, at its present time.
    void begin(const Clips& clips, const std::string& model_name, const Wanted& wanted, bool was_bound);
    // Notices a change of the component. The new animation then replaces the old ones slowly.
    bool change(const Clips& clips, const std::string& model_name, const Wanted& wanted, const Poses& below,
                float seconds);
    // `is_new`: the last source began in this step and shows its first moment. True when the last one came to its end.
    bool advance(const Clips& clips, const Wanted& wanted, bool playing, float dt, bool is_new,
                 std::vector<const AnimationEvent*>& events);
    bool empty() const { return sources.size() == 1 && sources[0].animations.empty(); }
    float seconds_left(const Clips& clips) const;  // of the last source without loop; infinite for others
};

// The first ones, each one mixed over those before it. `ahead`: so many seconds later.
void mix_sources(const Clips& clips, std::span<const Source> sources, const Poses& below, Poses& out,
                 float ahead = 0.0f);

// Keeps the movement of a body when its animations change: what is left of the old movement gets smaller while the new
// animation is played alone. That needs no mixing, and neither the pose nor its speed jumps.
class Inertia {
public:
    // Once per step with the new pose. `cut`: it does not follow from the last one; `soon` is then the same pose one step
    // later. It takes `seconds` until nothing is left of the old one.
    void step(Poses& pose, bool cut, const Poses* soon, float seconds, float dt);
    void clear() { known_ = 0, active_ = false; }
    bool active() const { return active_; }

private:
    struct Rest {  // at the change. Turns: half of the axis times the angle, for small angles. Speeds: in `seconds_`
        Vec3 turn, turn_speed, way, way_speed;
        float turn_sooner, way_sooner;  // 2: the speed is gone after half of the time
    };
    std::vector<Rest> rest_;
    Poses last_, before_;  // as they were shown
    int known_ = 0;
    bool active_ = false;
    float seconds_ = 0.2f, time_ = 0.0f;  // since the change, 0 to 1
    float hurry_ = 0.0f;  // 1: changes interrupt each other all the time
};

}  // namespace maze::motion

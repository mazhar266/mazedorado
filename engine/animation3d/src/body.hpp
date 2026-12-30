#pragma once
// Everything that belongs to one entity with an Animator.
#include <memory>
#include <string>
#include <vector>

#include "layers.hpp"
#include "maze/animation3d/animation_system.hpp"
#include "mixer.hpp"
#include "parts.hpp"
#include "walk.hpp"

namespace maze::motion {

struct Body {
    AssetHandle<ModelData> handle;
    AssetId id;
    std::vector<AssetHandle<ModelData>> library;  // Animator::animations_from
    // The objects that the numbers below belong to. A reload replaces the one in a handle, and then everything here is
    // made again before it is used.
    std::shared_ptr<const ModelData> model;
    std::shared_ptr<const Clips> clips;
    bool begins = false;  // made since the last step
    bool was_bound = false;

    Layer base, overlay;
    std::string overlay_node;
    std::vector<bool> overlaid;  // by node
    std::unique_ptr<Walker> walker;
    std::unique_ptr<LayerStack> layers;
    Inertia inertia;
    bool inertial = false, cut = false;
    float inertia_seconds = 0.2f;
    float dt = 0.0f;  // since the last pose

    Poses rest, base_pose, previous, current;
    Poses animated;  // before the parts changed it
    Poses steady;    // the same without additive layers, while there are some

    Vec3 last_position;       // for the speed of the entity
    bool first_step = false;  // the present one

    std::vector<Mat4> matrices;
    float alpha = -1.0f;  // of the matrices; -1: they are out of date

    // The parts of motion.hpp.
    std::unique_ptr<Feet> feet;
    std::unique_ptr<AimPart> aim;
    std::unique_ptr<Look> look;
    std::unique_ptr<Hands> hands;
    std::unique_ptr<FacePart> face;
    std::optional<float> voice;  // how loud it speaks
    std::unique_ptr<Springs> springs;
    // What is worth its time at this distance from the camera.
    struct Detail {
        bool face = true, springs = true, feet = true;
        bool pose = true;  // in this step; false: the pose of the last step stays
    } detail;
    float detail_scale = 1.0f;  // Animator::detail
    Place place;
    Vec3 offset;  // of the model from the entity
    bool on_ground = true;
    Follow<float> stride{1.0f, 0.0f};  // of the walker

    template <class F> void each_part(F&& f) {
        if (feet) f(*feet);
        if (aim) f(*aim);
        if (look) f(*look);
        if (hands) f(*hands);
        if (face) f(*face);
        if (springs) f(*springs);
    }
    bool has_parts() const { return feet || aim || look || hands || face || springs; }

    void bind(Animator& animator, std::shared_ptr<const ModelData> new_model, std::shared_ptr<const Clips> new_clips);
    void find_overlaid(const std::string& node);

    // Any thread.
    void step_pose();    // the pose of this step
    void solve_parts();  // on the pose in `current`
    void calculate_matrices(float wanted_alpha);
    static Pose node_pose(const ModelData& model, const Poses& local, int node);  // relative to the model

private:
    void mix(const Poses& below, Poses& out, float ahead);
};

Wanted base_of(Animator& a);
Wanted overlay_of(Animator& a);

}  // namespace maze::motion

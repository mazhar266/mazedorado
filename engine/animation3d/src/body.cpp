#include "body.hpp"

#include "maze/core/log.hpp"

namespace maze::motion {
namespace {

const std::vector<std::string> kNoNames;

}  // namespace

Wanted base_of(Animator& a) { return {a.animation, a.blend_with, a.blend, a.speed, a.loop, a.time}; }
Wanted overlay_of(Animator& a) { return {a.overlay, kNoNames, 0.0f, a.overlay_speed, a.overlay_loop, a.overlay_time}; }

void Body::bind(Animator& animator, std::shared_ptr<const ModelData> new_model,
                std::shared_ptr<const Clips> new_clips) {
    model = std::move(new_model);
    clips = std::move(new_clips);
    rest = rest_pose(*model);
    base.begin(*clips, id.str(), base_of(animator), was_bound);
    overlay.begin(*clips, id.str(), overlay_of(animator), was_bound);
    find_overlaid(animator.overlay_node);
    inertia.clear();
    cut = false;
    mix(rest, current, 0.0f);
    previous = current;
    animated.clear();
    alpha = -1.0f;
    begins = was_bound = true;
}

void Body::find_overlaid(const std::string& node) {
    overlay_node = node;
    overlaid.assign(model->nodes.size(), node.empty());
    if (node.empty()) return;
    const int top = model->find_node(node);
    if (top < 0) {
        log::warn("model \"{}\" has no node '{}' for the overlay", id.str(), node);
        return;
    }
    overlaid[static_cast<std::size_t>(top)] = true;
    for (std::size_t i = 0; i < overlaid.size(); ++i)  // parents come first
        if (const int parent = model->nodes[i].parent; parent >= 0 && overlaid[static_cast<std::size_t>(parent)])
            overlaid[i] = true;
}

void Body::mix(const Poses& below, Poses& out, float ahead) {
    mix_sources(*clips, base.sources, below, out, ahead);
    if (ahead == 0.0f) base_pose = out;
    if (overlay.empty()) return;
    const Poses under = out;
    Poses top;
    mix_sources(*clips, overlay.sources, under, top, ahead);
    for (std::size_t i = 0; i < out.size(); ++i)
        if (overlaid[i]) out[i] = top[i];
}

void Body::step_pose() {
    std::swap(previous, current);
    alpha = -1.0f;
    Poses walk;
    if (walker) walker->solve(rest, walk);
    const Poses& below = walker ? walk : rest;
    mix(below, current, 0.0f);
    if (layers) layers->replace(*clips, current, 0.0f);
    const bool added = layers && layers->has_additive();
    if (inertial) {
        Poses soon;
        if (cut) {
            Poses later;
            if (walker) walker->peek(rest, later, dt);
            mix(walker ? later : rest, soon, dt);
            if (layers) layers->replace(*clips, soon, dt);
        }
        inertia.step(current, cut, cut ? &soon : nullptr, inertia_seconds, dt);
        cut = false;
    }
    if ((walker && walker->changing()) || (inertial && inertia.active())) {
        // What is left of several changes adds up, and could bend a knee to the wrong side.
        const std::vector<Hinge>* knees = feet && !feet->hinges().empty() ? &feet->hinges() : nullptr;
        if (!knees && walker) knees = &walker->hinges();
        if (knees)
            for (const Hinge& knee : *knees)
                keep_side(Rig(*model, current), knee);
    }
    if (added) {
        steady = current;
        layers->add(*clips, current);
    } else {
        steady.clear();
    }
}

void Body::solve_parts() {
    const Rig rig(*model, current);
    if (feet) feet->solve(rig, place, on_ground && detail.feet, walker ? stride.value : 1.0f);
    if (aim) aim->solve(rig, Rig(*model, steady.empty() ? animated : steady), place);
    if (look) look->solve(rig, place, face ? face->eye_motion() : Angles{});
    if (hands) hands->solve(rig, place, offset);
    if (face) {
        if (detail.face && (!look || !look->has_eyes())) face->move_eyes(rig);
        face->solve(rig, look ? look->eye_pitch() : 0.0f, detail.face);
    }
    if (springs) springs->solve(rig, place, detail.springs);
}

Pose Body::node_pose(const ModelData& model, const Poses& local, int node) {
    const auto at = [&](int i) { return local[static_cast<std::size_t>(i)].matrix(); };
    Mat4 matrix = at(node);
    for (int i = model.nodes[static_cast<std::size_t>(node)].parent; i >= 0;
         i = model.nodes[static_cast<std::size_t>(i)].parent)
        matrix = at(i) * matrix;
    return pose_from_matrix(matrix);
}

void Body::calculate_matrices(float wanted_alpha) {
    if (alpha == wanted_alpha) return;
    Poses between(current.size());
    for (std::size_t i = 0; i < current.size(); ++i)
        between[i] = previous[i] == current[i] ? current[i] : lerp(previous[i], current[i], wanted_alpha);
    node_matrices(*model, between, matrices);
    alpha = wanted_alpha;
}

}  // namespace maze::motion

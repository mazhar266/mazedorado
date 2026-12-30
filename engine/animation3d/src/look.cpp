// Looking and aiming: a chain of joints from the spine upwards turns towards a direction, each one by its share.
//
// Directions are handled as yaw and pitch in the model. Each joint first turns about the vertical axis and then about
// the axis that lies across to where the body points by then. So both angles simply add up, whatever the axes of the
// joints are, and the last joint gets exactly to the wanted direction if it is allowed to turn so far.
#include "parts.hpp"

namespace maze::motion {
namespace {

Quat turn_by(Angles by, float yaw_after) {
    const float r = to_radians(yaw_after);
    return Quat::from_axis_angle({std::cos(r), 0.0f, -std::sin(r)}, by.pitch) * Quat::from_axis_angle(kUp, by.yaw);
}

// `yaw`: where the body points before.
void turn_chain(const Rig& rig, const std::vector<Link>& chain, float yaw, Angles by) {
    for (const Link& link : chain) {
        const Angles part{std::clamp(by.yaw * link.share, -link.max_yaw, link.max_yaw),
                          std::clamp(by.pitch * link.share, -link.max_pitch, link.max_pitch)};
        by.yaw -= part.yaw;
        by.pitch -= part.pitch;
        yaw += part.yaw;
        if (part.yaw != 0.0f || part.pitch != 0.0f) rig.turn(link.node, turn_by(part, yaw));
    }
}

std::vector<Link> find_chain(const std::vector<ChainLink>& chain, const ModelData& model, const std::string& name,
                             std::string_view what) {
    std::vector<Link> links;
    for (const ChainLink& link : chain) {
        const int node = find_node(model, name, what, link.node);
        if (node >= 0) links.push_back({node, clamp01(link.share), std::abs(link.max_yaw), std::abs(link.max_pitch)});
    }
    return links;
}

}  // namespace

// --- LookAt ---

void Look::plan(const LookAt& settings, const ModelData& model, const std::string& name, bool new_model) {
    if (!new_model && settings == settings_) return;
    const bool same = !new_model && settings.chain == settings_.chain && settings.eyes == settings_.eyes &&
                      settings.forward == settings_.forward;
    settings_ = settings;
    if (same) return;
    chain_ = find_chain(settings.chain, model, name, "LookAt");
    eyes_.clear();
    Poses rest = rest_pose(model);
    const Rig rig(model, rest);
    forward_ = normalize(settings.forward, {0, 0, -1});
    if (!chain_.empty()) head_rest_ = rig.place(chain_.back().node).rotation;
    for (const std::string& eye : settings.eyes)
        if (const int node = find_node(model, name, "LookAt", eye); node >= 0)
            eyes_.push_back({node, rig.place(node).rotation});
}

void Look::solve(const Rig& rig, const Place& p, Angles eye_motion) {
    Memory& m = now_;
    m.shifted = false;
    if (chain_.empty()) return;
    const int head = chain_.back().node;
    const Vec3 face = rotate(rig.place(head).rotation * conjugate(head_rest_), forward_);
    const Angles animated = angles_of(face);

    // From the middle of the eyes, or from the head.
    Vec3 from = eyes_.empty() ? rig.place(head).position : Vec3{};
    for (const Eye& eye : eyes_)
        from += rig.place(eye.node).position / static_cast<float>(eyes_.size());

    Angles wanted{};  // from the animation
    bool sees = goal.has_value();
    Vec3 target;
    if (goal) {
        target = p.to_model(*goal);
        const Angles there = angles_of(normalize(target - from, face));
        // What is behind is not looked at. It must come some degrees closer to be seen again.
        const float angle = std::abs(wrap(there.yaw - angles_of(forward_).yaw));
        sees = angle < settings_.max_angle - (m.sees ? 0.0f : 10.0f);
        if (sees) wanted = {wrap(there.yaw - animated.yaw), there.pitch - animated.pitch};
        if (sees && m.sees && !(m.goal == *goal)) {  // somebody else, or a jump: people often blink then
            const Vec3 before = normalize(p.to_model(m.goal) - from, face);
            m.shifted = dot(before, normalize(target - from, face)) < 0.94f;
        }
        m.goal = *goal;
    }
    m.sees = sees;
    const float weight = sees ? clamp01(settings_.weight) : 0.0f;
    // The eyes do the last part of the way; a head never turns all the way to what it looks at.
    const float part = eyes_.empty() ? 1.0f : 0.85f;
    m.yaw.step(wanted.yaw * weight * part, settings_.seconds, p.dt);
    m.pitch.step(wanted.pitch * weight * part, settings_.seconds, p.dt);
    turn_chain(rig, chain_, animated.yaw, {m.yaw.value, m.pitch.value});

    // The eyes are fast: they are there first, and stay on the target while the head comes after.
    const Quat turned = rig.place(head).rotation * conjugate(head_rest_);
    const Angles ahead = angles_of(forward_);
    m.eyes.resize(eyes_.size());
    m.eye_weight = settings_.seconds > 0.0f ? approach(m.eye_weight, weight, p.dt / 0.1f) : weight;
    for (std::size_t i = 0; i < eyes_.size(); ++i) {
        const Pose eye = rig.place(eyes_[i].node);
        Angles& at = m.eyes[i];
        if (sees) {
            const Vec3 way = normalize(target - eye.position, face);
            const Angles there = angles_of(rotate(conjugate(turned), way));
            const float rest = settings_.seconds > 0.0f ? rest_after(p.dt, 0.08f) : 0.0f;
            const float yaw = std::clamp(wrap(there.yaw - ahead.yaw), -settings_.eye_yaw, settings_.eye_yaw);
            const float pitch = std::clamp(there.pitch - ahead.pitch, -settings_.eye_pitch, settings_.eye_pitch);
            at = {lerp(yaw, at.yaw, rest), lerp(pitch, at.pitch, rest)};
        }
        if (!(m.eye_weight > 0.0f) && eye_motion.yaw == 0.0f && eye_motion.pitch == 0.0f) continue;
        const float w = smooth(m.eye_weight);
        const Quat looks = turned * turn_by(at, ahead.yaw + at.yaw) * eyes_[i].rest;
        rig.set_rotation(eyes_[i].node, slerp(eye.rotation, looks, w));
        rig.turn(eyes_[i].node, turned * turn_by(eye_motion, ahead.yaw) * conjugate(turned));
    }
}

// --- Aim ---

void AimPart::plan(const Aim& settings, const ModelData& model, const std::string& name, bool new_model) {
    if (!new_model && settings == settings_) return;
    const bool same = !new_model && settings.chain == settings_.chain && settings.node == settings_.node &&
                      settings.axis == settings_.axis;
    settings_ = settings;
    if (same) return;
    chain_ = find_chain(settings.chain, model, name, "Aim");
    node_ = find_node(model, name, "Aim", settings.node);
    if (node_ < 0) return;
    Poses rest = rest_pose(model);
    axis_ = normalize(settings.axis, rotate(conjugate(Rig(model, rest).place(node_).rotation), {0, 0, -1}));
}

void AimPart::solve(const Rig& rig, const Rig& steady, const Place& p) {
    Memory& m = now_;
    if (chain_.empty()) return;
    const Angles wanted{std::clamp(wrap(settings_.yaw), -settings_.max_yaw, settings_.max_yaw),
                        std::clamp(settings_.pitch, -settings_.max_pitch, settings_.max_pitch)};
    const bool begins = !(m.weight.value > 0.001f) && settings_.weight > 0.0f;
    if (begins) {
        m.yaw.set(wanted.yaw);
        m.pitch.set(wanted.pitch);
    }
    m.weight.step(clamp01(settings_.weight), settings_.seconds > 0.0f ? std::max(settings_.seconds, 0.2f) : 0.0f, p.dt);
    m.yaw.step(wanted.yaw, settings_.seconds, p.dt);
    m.pitch.step(wanted.pitch, settings_.seconds, p.dt);
    if (!(m.weight.value > 0.001f)) return;
    Angles from{}, by{m.yaw.value, m.pitch.value};
    if (node_ >= 0) {  // from where it points now
        from = angles_of(rotate(steady.place(node_).rotation, axis_));
        by = {wrap(by.yaw - from.yaw), by.pitch - from.pitch};
    }
    const float weight = std::min(m.weight.value, 1.0f);
    turn_chain(rig, chain_, from.yaw, {by.yaw * weight, by.pitch * weight});
}

}  // namespace maze::motion

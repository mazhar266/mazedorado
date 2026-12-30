#include "layers.hpp"

#include <algorithm>

#include "maze/animation3d/animation_system.hpp"

namespace maze::motion {
namespace {

const std::vector<std::string> kNoNames;

std::vector<float> make_mask(const std::vector<MaskEntry>& entries, const ModelData& model, const std::string& name) {
    std::vector<float> mask(model.nodes.size(), entries.empty() ? 1.0f : 0.0f);
    std::vector<bool> given(mask.size());
    for (const MaskEntry& entry : entries)
        if (const int node = find_node(model, name, "AnimationLayers", entry.node); node >= 0) {
            mask[static_cast<std::size_t>(node)] = clamp01(entry.weight);
            given[static_cast<std::size_t>(node)] = true;
        }
    if (entries.empty()) return mask;
    for (std::size_t i = 0; i < mask.size(); ++i)  // parents come first
        if (const int parent = model.nodes[i].parent; parent >= 0 && !given[i])
            mask[i] = mask[static_cast<std::size_t>(parent)];
    return mask;
}

}  // namespace

void LayerStack::advance(AnimationLayers& settings, const Clips& clips, const std::string& name, const Poses& rest,
                         bool inertial, float dt, bool new_model) {
    passed_.clear();
    if (new_model) plays_.clear();
    plays_.resize(settings.layers.size());
    std::vector<const AnimationEvent*> events;
    for (std::size_t i = 0; i < plays_.size(); ++i) {
        AnimationLayer& a = settings.layers[i];
        Play& play = plays_[i];
        const bool is_new = play.layer.sources.empty() || play.name != a.name;
        if (is_new) {
            play = {};
            play.name = a.name;
            play.weight = a.weight;
            const std::string nothing;
            play.layer.begin(clips, name, {nothing, kNoNames, 0, 1, true, play.time}, false);
        }
        if (is_new || play.entries != a.mask) {
            play.entries = a.mask;
            play.mask = make_mask(a.mask, *clips.model, name);
        }
        play.additive = a.additive;
        play.model_space = a.model_space;
        play.fade = a.fade;
        const auto towards = [&](float from, float to) { return a.fade > 0.0f ? approach(from, to, dt / a.fade) : to; };
        play.weight = towards(play.weight, a.weight);
        events.clear();
        if (a.animation.empty()) {  // what it showed goes on until it is away
            play.presence = towards(play.presence, 0.0f);
            if (play.layer.empty()) continue;
            if (!(play.presence > 0.0f)) {
                play.layer.restart = false;
                play.layer.change(clips, name, {a.animation, kNoNames, 0, 1, true, a.time}, rest, 0.0f);
                a.time = 0.0f;
                continue;
            }
            const Source& last = play.layer.sources.back();
            play.layer.advance(clips, {play.layer.name, kNoNames, 0, last.speed, last.loop, play.time}, true, dt, false,
                               events);
            continue;
        }
        const bool shows = play.presence > 0.0f && !play.layer.empty();
        const Wanted wanted{a.animation, kNoNames, 0, a.speed, a.loop, a.time};
        play.layer.restart = std::exchange(a.restart, false) && play.layer.name == a.animation;
        const bool smoothly = shows && !(inertial && !a.additive);
        const bool changed = play.layer.change(clips, name, wanted, a.additive ? play.ground : rest, smoothly ? a.fade : 0);
        if (changed && shows && !smoothly) cut = true;
        if (a.additive && (changed || play.ground.empty() || play.reference != a.reference)) {
            play.reference = a.reference;
            play.ground = rest;
            const int clip = clips.find(a.reference.empty() ? a.animation : a.reference);
            if (clip >= 0) sample_animation(clips.at(clip), 0.0f, play.ground);
        }
        const bool ended = play.layer.advance(clips, wanted, true, dt, changed, events);
        play.time = a.time;
        const int speaker = play.layer.sources.back().speaker;
        for (const AnimationEvent* event : events)
            passed_.push_back({&clips.at(speaker).name, &event->name});
        // Without loop it goes away in time, so that nothing is left at its end.
        const bool goes = !a.loop && !a.hold && play.layer.seconds_left(clips) < a.fade;
        play.presence = towards(play.presence, goes ? 0.0f : 1.0f);
        if (ended) {
            const int clip = play.layer.sources.back().animations[0];
            if (clip >= 0) passed_.push_back({&clips.at(clip).name, nullptr});
            if (!a.hold) a.animation.clear();
        }
    }
}

bool LayerStack::has_additive() const {
    for (const Play& play : plays_)
        if (play.additive && play.shown() > 0.0f && !play.layer.empty()) return true;
    return false;
}

void LayerStack::replace(const Clips& clips, Poses& pose, float ahead) const {
    Poses top;
    std::vector<Quat> below, above, now;
    for (const Play& play : plays_) {
        const float weight = play.shown();
        if (play.additive || !(weight > 0.0f) || play.layer.empty()) continue;
        mix_sources(clips, play.layer.sources, pose, top, ahead);
        if (!play.model_space) {
            for (std::size_t i = 0; i < pose.size(); ++i)
                if (const float w = weight * play.mask[i]; w > 0.0f) pose[i] = lerp(pose[i], top[i], w);
            continue;
        }
        // Rotations are mixed as they are in the model: of the body, of the layer, and the result.
        below.resize(pose.size());
        above.resize(pose.size());
        now.resize(pose.size());
        for (std::size_t i = 0; i < pose.size(); ++i) {
            const int parent = clips.model->nodes[i].parent;
            const auto p = static_cast<std::size_t>(parent);
            below[i] = parent < 0 ? pose[i].rotation : below[p] * pose[i].rotation;
            above[i] = parent < 0 ? top[i].rotation : above[p] * top[i].rotation;
            const float w = weight * play.mask[i];
            if (w > 0.0f) {
                now[i] = slerp(below[i], above[i], w);
                pose[i].position = lerp(pose[i].position, top[i].position, w);
                pose[i].scale = lerp(pose[i].scale, top[i].scale, w);
                pose[i].rotation = normalize(parent < 0 ? now[i] : conjugate(now[p]) * now[i]);
            } else {
                now[i] = parent < 0 ? pose[i].rotation : now[p] * pose[i].rotation;
            }
        }
    }
}

void LayerStack::add(const Clips& clips, Poses& pose) const {
    Poses top;
    for (const Play& play : plays_) {
        const float weight = play.shown();
        if (!play.additive || !(weight > 0.0f) || play.layer.empty() || play.ground.size() != pose.size()) continue;
        mix_sources(clips, play.layer.sources, play.ground, top);
        for (std::size_t i = 0; i < pose.size(); ++i) {
            const float w = weight * play.mask[i];
            if (!(w > 0.0f) || top[i] == play.ground[i]) continue;
            const Quat turn = normalize(top[i].rotation * conjugate(play.ground[i].rotation));
            pose[i].rotation = normalize(part_of(turn, w) * pose[i].rotation);
            pose[i].position = pose[i].position + (top[i].position - play.ground[i].position) * w;
        }
    }
}

}  // namespace maze::motion

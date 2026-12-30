// A face that lives: shapes with weights, blinking, small movements of the eyes, and a mouth that follows a voice.
#include <algorithm>

#include "maze/core/log.hpp"
#include "parts.hpp"

namespace maze::motion {
namespace {

constexpr float kClose = 0.07f, kClosed = 0.03f, kOpen = 0.16f;  // seconds of a blink
constexpr float kDown = 22.0f;  // degrees that eyes look down when the lids follow completely

int find_shape(const Face& face, const std::string& name) {
    for (std::size_t i = 0; i < face.shapes.size() && !name.empty(); ++i)
        if (face.shapes[i].name == name) return static_cast<int>(i);
    return -1;
}

}  // namespace

// Always the same for the same entity, on every system.
float FacePart::random() {
    Memory& m = now_;
    m.random += 0x9E3779B97F4A7C15ull;
    std::uint64_t z = m.random;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return static_cast<float>((z ^ (z >> 31)) >> 40) * (1.0f / 16777216.0f);
}

void FacePart::plan(const Face& settings, const ModelData& model, const Clips& clips, const std::string& name,
                    std::uint32_t seed, bool new_model) {
    const auto same_poses = [](const FaceShape& a, const FaceShape& b) {
        return a.name == b.name && a.animation == b.animation && a.nodes == b.nodes;
    };
    const bool same = !new_model && settings.eyes == settings_.eyes && settings.blink == settings_.blink &&
                      settings.mouth == settings_.mouth && settings.mouth_narrow == settings_.mouth_narrow &&
                      settings.brows == settings_.brows && settings.look_down == settings_.look_down &&
                      std::equal(settings.shapes.begin(), settings.shapes.end(), settings_.shapes.begin(),
                                 settings_.shapes.end(), same_poses);
    settings_ = settings;
    if (same) return;
    shapes_.clear();
    eyes_.clear();
    const Poses rest = rest_pose(model);
    Poses places;
    places_of(model, rest, places);
    for (const FaceShape& shape : settings.shapes) {
        std::vector<Change>& changes = shapes_.emplace_back();
        if (!shape.animation.empty()) {
            const int clip = clips.find(shape.animation);
            if (clip < 0) log::warn("Face: model \"{}\" has no animation '{}'", name, shape.animation);
            Poses pose = rest;
            if (clip >= 0) clips.sample(clip, clips.at(clip).duration, pose);
            for (std::size_t i = 0; i < pose.size(); ++i) {
                const Quat turn = normalize(conjugate(rest[i].rotation) * pose[i].rotation);
                const Vec3 way = pose[i].position - rest[i].position;
                if (std::abs(turn.w) < 0.9999999f || length(way) > 1e-6f)
                    changes.push_back({static_cast<int>(i), turn, way});
            }
        }
        for (const ShapeNode& node : shape.nodes) {
            const int i = find_node(model, name, "Face", node.node);
            if (i < 0) continue;
            const auto at = static_cast<std::size_t>(i);
            const int parent = model.nodes[at].parent;
            const Pose above = parent < 0 ? Pose{} : places[static_cast<std::size_t>(parent)];
            const Quat axes = places[at].rotation;
            const Vec3 way = rotate(conjugate(above.rotation), node.position);
            const auto divide = [](float a, float b) { return b != 0.0f ? a / b : 0.0f; };
            changes.push_back(
                {i,
                 normalize(conjugate(axes) * Quat::from_euler(node.rotation) * axes),
                 {divide(way.x, above.scale.x), divide(way.y, above.scale.y), divide(way.z, above.scale.z)}});
        }
    }
    for (const std::string& eye : settings.eyes)
        if (const int node = find_node(model, name, "Face", eye); node >= 0) eyes_.push_back(node);
    forward_.clear();
    for (const int eye : eyes_)
        forward_.push_back(places[static_cast<std::size_t>(eye)].rotation);
    const auto shape = [&](const std::string& what) {
        const int i = find_shape(settings, what);
        if (i < 0 && !what.empty()) log::warn("Face: there is no shape '{}'", what);
        return i;
    };
    blink_ = shape(settings.blink);
    mouth_ = shape(settings.mouth);
    narrow_ = shape(settings.mouth_narrow);
    brows_ = shape(settings.brows);
    down_ = shape(settings.look_down);
    if (new_model) {
        now_ = {};
        now_.random = std::uint64_t{seed} * 0xD1342543DE82EF95ull + 1;
        now_.until_blink = settings.blink_seconds * random();
    }
    now_.weights.resize(shapes_.size());
    for (std::size_t i = 0; i < shapes_.size(); ++i)
        if (new_model) now_.weights[i].set(settings.shapes[i].weight);
}

void FacePart::think(float dt, std::optional<float> voice, bool looks_elsewhere, bool near) {
    Memory& m = now_;
    m.presence = approach(m.presence, near ? 1.0f : 0.0f, dt / 0.4f);
    for (std::size_t i = 0; i < m.weights.size(); ++i)
        m.weights[i].step(settings_.shapes[i].weight, settings_.shapes[i].seconds, dt);

    // Lids.
    m.until_blink -= dt;
    const bool alive = settings_.blink_seconds > 0.0f;
    if (m.blink < 0.0f && (blink_now || (alive && (m.until_blink <= 0.0f || (looks_elsewhere && random() < 0.6f))))) {
        m.blink = 0.0f;
        // Sometimes a second one follows at once.
        m.until_blink = random() < 0.12f ? 0.32f : settings_.blink_seconds * (0.4f + 1.2f * random());
    } else if (m.blink >= 0.0f) {
        m.blink += dt;
        if (m.blink >= kClose + kClosed + kOpen) m.blink = -1.0f;
    }
    blink_now = false;

    // The eyes rest on a point for a moment and then jump to the next one, close to it.
    m.until_look -= dt;
    if (settings_.eye_motion > 0.0f) {
        if (m.until_look <= 0.0f) {
            m.until_look = 0.35f + 1.4f * random() * random();
            const float size = random() < 0.25f ? 0.0f : settings_.eye_motion;
            m.look = {(random() * 2.0f - 1.0f) * size, (random() * 2.0f - 1.0f) * size * 0.6f};
        }
        const float rest = rest_after(dt, 0.05f);
        m.eyes = {lerp(m.look.yaw, m.eyes.yaw, rest), lerp(m.look.pitch, m.eyes.pitch, rest)};
    } else {
        m.eyes = {};
    }

    // The mouth opens quickly and closes slowly. Each syllable gets a form of its own, or it would look like a puppet.
    const float level = voice ? clamp01(*voice * settings_.voice_gain) : 0.0f;
    const float open = level > 0.02f ? 0.15f + 0.85f * level * (2.0f - level) : 0.0f;
    m.open = lerp(open, m.open, rest_after(dt, open > m.open ? 0.18f : 0.22f));
    if (level > m.level + 0.02f && m.falling) {  // a new syllable
        m.falling = false;
        m.form = random();
        if (random() < 0.22f) m.raise = 0.35f + 0.5f * random();
    } else if (level < m.level - 0.02f) {
        m.falling = true;
    }
    m.level = level;
    m.narrow = lerp(m.form * m.open, m.narrow, rest_after(dt, 0.12f));
    m.raise *= rest_after(dt, 1.4f);
    m.brows = lerp(voice ? m.raise + 0.15f * m.open : 0.0f, m.brows, rest_after(dt, 0.25f));
}

void FacePart::solve(const Rig& rig, float eye_pitch, bool near) const {
    const Memory& m = now_;
    if (!near && !(m.presence > 0.0f)) return;
    for (std::size_t i = 0; i < shapes_.size(); ++i) {
        const int shape = static_cast<int>(i);
        float weight = m.weights[i].value;
        if (shape == mouth_) weight += m.open * (narrow_ >= 0 ? 1.0f - 0.5f * m.narrow : 1.0f);
        if (shape == narrow_) weight += m.narrow;
        if (shape == brows_) weight += m.brows;
        if (shape == down_) weight += clamp01(-eye_pitch / kDown);
        if (shape == blink_ && m.blink >= 0.0f) {
            const float t = m.blink;
            const float shut = t < kClose ? smooth(t / kClose) : 1.0f - smooth((t - kClose - kClosed) / kOpen);
            weight = std::max(weight, shut);
        }
        weight = clamp01(weight) * m.presence;
        if (weight < 0.001f) continue;
        for (const Change& change : shapes_[i]) {
            Pose& pose = rig.at(change.node);
            pose.rotation = normalize(pose.rotation * part_of(change.turn, weight));
            pose.position = pose.position + change.way * weight;
        }
    }
}

void FacePart::move_eyes(const Rig& rig) const {
    const Angles by = now_.eyes;
    if (by.yaw == 0.0f && by.pitch == 0.0f) return;
    for (std::size_t i = 0; i < eyes_.size(); ++i) {
        // About the axes of the head as they are now: the ones that were those of the model in the rest pose.
        const Quat turned = rig.place(eyes_[i]).rotation * conjugate(forward_[i]);
        rig.turn(eyes_[i], turned * Quat::from_euler({by.pitch, by.yaw, 0}) * conjugate(turned));
    }
}

}  // namespace maze::motion

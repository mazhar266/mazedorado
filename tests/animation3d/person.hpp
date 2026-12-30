#pragma once
// A person made of joints for tests, as a glTF file. 1.7 metres, looks along -z, the feet stand on y = 0. Each joint has
// axes of its own that fit nothing, because the engine must not rely on them.
//
// Animations are given as rotations from the rest pose along the axes of the model. A joint without one turns with its
// parent.
#include <cmath>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../support/glb_writer.hpp"
#include "maze/core/math3d.hpp"

namespace person {

using maze::Json;
using maze::Quat;
using maze::Vec3;

struct Joint {
    std::string name;
    int parent;
    Vec3 at;  // in the model
};
inline const std::vector<Joint>& joints() {
    static const std::vector<Joint> all{
        {"root", -1, {0, 0, 0}},
        {"pelvis", 0, {0, 0.93f, 0}},
        {"spine_01", 1, {0, 1.02f, 0}},
        {"spine_02", 2, {0, 1.17f, 0}},
        {"spine_03", 3, {0, 1.32f, 0}},
        {"neck", 4, {0, 1.45f, 0.01f}},
        {"head", 5, {0, 1.54f, 0}},
        {"eye_l", 6, {-0.03f, 1.61f, -0.08f}},
        {"eye_r", 6, {0.03f, 1.61f, -0.08f}},
        {"jaw", 6, {0, 1.55f, -0.03f}},
        {"upperarm_l", 4, {-0.18f, 1.41f, 0}},
        {"lowerarm_l", 10, {-0.2f, 1.14f, 0.01f}},
        {"hand_l", 11, {-0.21f, 0.88f, -0.02f}},
        {"upperarm_r", 4, {0.18f, 1.41f, 0}},
        {"lowerarm_r", 13, {0.2f, 1.14f, 0.01f}},
        {"hand_r", 14, {0.21f, 0.88f, -0.02f}},
        {"thigh_l", 1, {-0.1f, 0.9f, 0}},
        {"calf_l", 16, {-0.1f, 0.49f, -0.01f}},
        {"foot_l", 17, {-0.1f, 0.08f, 0}},
        {"ball_l", 18, {-0.1f, 0.02f, -0.13f}},
        {"thigh_r", 1, {0.1f, 0.9f, 0}},
        {"calf_r", 20, {0.1f, 0.49f, -0.01f}},
        {"foot_r", 21, {0.1f, 0.08f, 0}},
        {"ball_r", 22, {0.1f, 0.02f, -0.13f}},
        {"scarf_1", 5, {0, 1.42f, 0.1f}},
        {"scarf_2", 24, {0, 1.32f, 0.12f}},
        {"scarf_3", 25, {0, 1.22f, 0.13f}},
        {"scarf_4", 26, {0, 1.12f, 0.13f}},
    };
    return all;
}
inline int joint(const std::string& name) {
    for (std::size_t i = 0; i < joints().size(); ++i)
        if (joints()[i].name == name) return static_cast<int>(i);
    return -1;
}
inline Quat axes(int i) {  // of a joint in the rest pose
    const float n = static_cast<float>(i);
    return i == 0 ? Quat{} : Quat::from_euler({37.0f * n, 71.0f * n, 13.0f * n});
}

struct Moment {
    std::map<std::string, Quat> turned;  // from the rest pose, in the model
    Vec3 pelvis;                         // moved
};

class Writer : public GlbWriter {
public:
    // `size` makes another person with the same axes.
    explicit Writer(float size = 1.0f, float legs = 1.0f) : size_(size), legs_(legs) {
        Json nodes = Json::array();
        for (std::size_t i = 0; i < joints().size(); ++i) {
            const Joint& j = joints()[i];
            const Vec3 above = j.parent < 0 ? Vec3{} : at(j.parent);
            const Quat back = j.parent < 0 ? Quat{} : conjugate(axes(j.parent));
            const Vec3 t = rotate(back, at(static_cast<int>(i)) - above);
            const Quat q = normalize(back * axes(static_cast<int>(i)));
            nodes.push_back({{"name", j.name}, {"translation", {t.x, t.y, t.z}}, {"rotation", {q.x, q.y, q.z, q.w}}});
        }
        for (std::size_t i = 0; i < joints().size(); ++i)
            if (joints()[i].parent >= 0) nodes[static_cast<std::size_t>(joints()[i].parent)]["children"].push_back(i);
        json["nodes"] = nodes;
    }

    Vec3 at(int i) const {
        Vec3 p = joints()[static_cast<std::size_t>(i)].at;
        const float hip = 0.9f, ankle = 0.08f;
        if (p.y > ankle) p.y = p.y > hip ? p.y + (hip - ankle) * (legs_ - 1.0f) : ankle + (p.y - ankle) * legs_;
        return p * size_;
    }

    // Keys at 60 per second. `joints_used` empty: all.
    void animation(const std::string& name, float seconds, const std::function<Moment(float time)>& pose,
                   const std::vector<std::string>& only = {}) {
        const int keys = std::max(1, static_cast<int>(std::lround(seconds * 60.0f)) + (seconds > 0.0f ? 1 : 0));
        std::vector<float> times;
        std::vector<std::vector<float>> values(joints().size());
        std::vector<float> moved;
        for (int k = 0; k < keys; ++k) {
            const float time = keys > 1 ? seconds * static_cast<float>(k) / static_cast<float>(keys - 1) : 0.0f;
            times.push_back(time);
            const Moment m = pose(time);
            std::vector<Quat> turned(joints().size());
            for (std::size_t i = 0; i < joints().size(); ++i) {
                const int parent = joints()[i].parent;
                const Quat above = parent < 0 ? Quat{} : turned[static_cast<std::size_t>(parent)];
                const auto it = m.turned.find(joints()[i].name);
                turned[i] = it == m.turned.end() ? above : it->second;
                const Quat local = parent < 0 ? turned[i] * axes(0)
                                              : conjugate(above * axes(parent)) * turned[i] * axes(static_cast<int>(i));
                const Quat q = normalize(local);
                values[i].insert(values[i].end(), {q.x, q.y, q.z, q.w});
            }
            const Vec3 p = at(1) - at(0) + m.pelvis * size_;
            moved.insert(moved.end(), {p.x, p.y, p.z});
        }
        Json samplers = Json::array(), channels = Json::array();
        const int input = accessor("SCALAR", times);
        for (std::size_t i = 0; i < joints().size(); ++i) {
            if (!only.empty() && std::find(only.begin(), only.end(), joints()[i].name) == only.end()) continue;
            channels.push_back({{"sampler", samplers.size()}, {"target", {{"node", i}, {"path", "rotation"}}}});
            samplers.push_back({{"input", input}, {"output", accessor("VEC4", values[i])}});
        }
        if (only.empty()) {
            channels.push_back({{"sampler", samplers.size()}, {"target", {{"node", 1}, {"path", "translation"}}}});
            samplers.push_back({{"input", input}, {"output", accessor("VEC3", moved)}});
        }
        add("animations", {{"name", name}, {"samplers", samplers}, {"channels", channels}});
    }

private:
    float size_, legs_;
};

// Turns the leg so that its ankle is moved from the rest pose by `way`, with a flat foot. The pelvis is moved by `body`.
inline void bend_leg(Moment& m, const std::string& side, Vec3 way) {
    const Vec3 hip = joints()[static_cast<std::size_t>(joint("thigh_" + side))].at;
    const Vec3 knee = joints()[static_cast<std::size_t>(joint("calf_" + side))].at;
    const Vec3 ankle = joints()[static_cast<std::size_t>(joint("foot_" + side))].at;
    const Vec3 to = ankle + way - (hip + m.pelvis);
    const float a = length(knee - hip), b = length(ankle - knee), d = std::min(length(to), (a + b) * 0.9999f);
    const float along = (a * a + d * d - b * b) / (2 * d), across = std::sqrt(std::max(0.0f, a * a - along * along));
    const Vec3 line = normalize(to), front = normalize(Vec3{0, 0, -1} - line * dot(line, {0, 0, -1}));
    const Vec3 new_knee = line * along + front * across, new_ankle = line * d;
    const auto turn = [](Vec3 from, Vec3 to_) {
        const Vec3 f = normalize(from), t = normalize(to_), c = cross(f, t);
        return normalize(Quat{c.x, c.y, c.z, 1 + dot(f, t)});
    };
    m.turned["thigh_" + side] = turn(knee - hip, new_knee);
    m.turned["calf_" + side] = turn(ankle - knee, new_ankle - new_knee);
    m.turned["foot_" + side] = {};
}

// Walks on the spot with a constant speed. `heading` in degrees, 0 is forward and 90 left. The left foot comes down at
// `start` (0 to 1) of the cycle and stands for `stand` of it, the right one half a cycle later.
inline Moment walking(float phase, float speed, float seconds, float heading, float start = 0.0f, float stand = 0.6f) {
    Moment m;
    m.pelvis = {0, -0.055f - 0.01f * std::cos(phase * 4 * maze::kPi), 0};
    const float r = maze::to_radians(heading);
    const Vec3 forward{-std::sin(r), 0, -std::cos(r)};
    for (int i = 0; i < 2; ++i) {
        float p = phase - start - 0.5f * static_cast<float>(i);
        p -= std::floor(p);
        const float way = speed * seconds * stand;  // of the foot on the ground
        Vec3 foot;
        if (p < stand) {
            foot = forward * (way * (0.5f - p / stand));
        } else {
            // Leaves the ground and comes down with the speed that it has there.
            const float t = (p - stand) / (1 - stand), slope = (1 - stand) / stand, up = std::sin(t * maze::kPi);
            foot = forward * (way * ((1 + slope) * t * t * (3 - 2 * t) - slope * t - 0.5f));
            foot.y = 0.1f * up * up;
        }
        bend_leg(m, i == 0 ? "l" : "r", foot);
    }
    return m;
}
inline Moment standing() {
    Moment m;
    m.pelvis = {0, -0.02f, 0};
    bend_leg(m, "l", {});
    bend_leg(m, "r", {});
    return m;
}

}  // namespace person

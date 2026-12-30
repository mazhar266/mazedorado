#include "rig.hpp"

#include <format>

#include "maze/core/log.hpp"

namespace maze::motion {

Quat from_to(Vec3 from, Vec3 to) {
    const float d = dot(from, to);
    if (d < -0.9999f) {  // half a turn, about any axis across
        const Vec3 side = std::abs(from.x) < 0.7f ? Vec3{1, 0, 0} : Vec3{0, 0, 1};
        const Vec3 axis = normalize(cross(from, side), kUp);
        return {axis.x, axis.y, axis.z, 0.0f};
    }
    const Vec3 c = cross(from, to);
    return normalize(Quat{c.x, c.y, c.z, 1.0f + d});
}

Quat part_of(Quat q, float t) { return t >= 1.0f ? q : t > 0.0f ? slerp({}, q, t) : Quat{}; }

Quat from_axes(Vec3 x, Vec3 y) {
    const Quat first = from_to({1, 0, 0}, x);
    const Vec3 now = rotate(first, {0, 1, 0});
    const Vec3 wanted = normalize(y - x * dot(x, y), now);
    // Both are across to x, so this is a turn about it; also when it is half a turn.
    const float c = dot(now, wanted), s = dot(cross(now, wanted), x);
    const float w = std::sqrt(std::max(0.0f, (1.0f + c) * 0.5f));
    const Quat second = w > 1e-3f ? normalize(Quat{x.x * s, x.y * s, x.z * s, 1.0f + c}) : Quat{x.x, x.y, x.z, 0.0f};
    return normalize(second * first);
}

Angles angles_of(Vec3 d) {
    const float across = std::sqrt(d.x * d.x + d.z * d.z);
    return {across > 1e-6f ? to_degrees(std::atan2(-d.x, -d.z)) : 0.0f, to_degrees(std::atan2(d.y, across))};
}

Vec3 direction_of(Angles a) {
    const float yaw = to_radians(a.yaw), pitch = to_radians(a.pitch), c = std::cos(pitch);
    return {-std::sin(yaw) * c, std::sin(pitch), -std::cos(yaw) * c};
}

Pose Rig::place(int node) const {
    if (node < 0) return {};
    Pose result = at(node);
    for (int i = parent(node); i >= 0; i = parent(i))
        result = combine(at(i), result);
    return result;
}

void Rig::turn(int node, Quat rotation) const {
    const Quat above = place(parent(node)).rotation;
    Quat& q = at(node).rotation;
    q = normalize(conjugate(above) * rotation * above * q);
}

void Rig::set_rotation(int node, Quat rotation) const {
    at(node).rotation = normalize(conjugate(place(parent(node)).rotation) * rotation);
}

void Rig::move(int node, Vec3 way) const {
    const Pose above = place(parent(node));
    const Vec3 v = rotate(conjugate(above.rotation), way);
    const auto divide = [](float a, float b) { return b != 0.0f ? a / b : 0.0f; };
    at(node).position += {divide(v.x, above.scale.x), divide(v.y, above.scale.y), divide(v.z, above.scale.z)};
}

bool is_below(const ModelData& model, int node, int top) {
    while (node > top)
        node = model.nodes[static_cast<std::size_t>(node)].parent;
    return node == top;
}

int find_node(const ModelData& model, const std::string& model_name, std::string_view what, const std::string& name) {
    if (name.empty()) return -1;
    const int node = model.find_node(name);
    if (node < 0) log::warn("{}: model \"{}\" has no node '{}'", what, model_name, name);
    return node;
}

Limb find_limb(const ModelData& model, const std::string& model_name, std::string_view what, const std::string& tip,
               const std::string& middle, const std::string& top) {
    Limb limb;
    const auto above = [&](int node) { return node < 0 ? -1 : model.nodes[static_cast<std::size_t>(node)].parent; };
    limb.tip = find_node(model, model_name, what, tip);
    if (limb.tip < 0) return {};
    limb.middle = middle.empty() ? above(limb.tip) : find_node(model, model_name, what, middle);
    limb.top = top.empty() ? above(limb.middle) : find_node(model, model_name, what, top);
    if (limb.middle < 0 || limb.top < 0 || limb.tip == limb.middle || limb.middle == limb.top ||
        !is_below(model, limb.tip, limb.middle) || !is_below(model, limb.middle, limb.top)) {
        log::warn("{}: '{}' of model \"{}\" needs two joints above it", what, tip, model_name);
        return {};
    }
    return limb;
}

void solve_limb(const Rig& rig, const Limb& limb, Vec3 target, Vec3 pole, float pole_weight, Vec3 straight) {
    const Vec3 a = rig.place(limb.top).position, b = rig.place(limb.middle).position;
    const Pose tip = rig.place(limb.tip);
    const Vec3 c = tip.position;
    const float upper = length(b - a), lower = length(c - b), full = upper + lower;
    if (!(upper > 1e-6f) || !(lower > 1e-6f)) return;

    const Vec3 from = normalize(c - a, normalize(b - a)), to = normalize(target - a, from);
    // Close to the full length the way slows down and never reaches it.
    const float soft = full * 0.01f, far = full * 0.9995f;
    float distance = length(target - a);
    if (distance > far - soft) distance = far - soft * decay((distance - (far - soft)) / soft);
    distance = std::clamp(distance, std::abs(upper - lower) + full * 1e-4f, far);

    // Where the joint points, across the line from top to tip: now, and afterwards.
    const Vec3 side = b - a, out = side - from * dot(side, from);
    const Vec3 kept = normalize(straight - from * dot(straight, from), normalize(cross(from, {1, 0, 0}), kUp));
    // A limb that is nearly straight has no reliable plane.
    const float bent = clamp01(length(out) / (full * 0.02f));
    const Vec3 bend = normalize(kept * (1.0f - bent) + normalize(out, kept) * bent, kept);
    const Quat swing = from_to(from, to);
    Vec3 aim = rotate(swing, bend);
    if (pole_weight > 0.0f && dot(pole, pole) > 0.0f) {
        const Vec3 wanted = normalize(pole - to * dot(pole, to), aim);
        aim = normalize(lerp(aim, wanted, clamp01(pole_weight)), wanted);
    }

    const float along = (upper * upper + distance * distance - lower * lower) / (2.0f * distance);
    const float across = std::sqrt(std::max(0.0f, upper * upper - along * along));
    const Vec3 joint = a + to * along + aim * across, end = a + to * distance;

    // The upper part turns with the plane, so that the joint keeps bending about its own axis.
    const Vec3 old_axis = cross(from, bend), new_axis = cross(to, aim);
    const Quat old_frame = from_axes(normalize(b - a), old_axis), new_frame = from_axes(normalize(joint - a), new_axis);
    rig.turn(limb.top, new_frame * conjugate(old_frame));
    const Vec3 middle = rig.place(limb.middle).position, now = rig.place(limb.tip).position;
    rig.turn(limb.middle, from_to(normalize(now - middle), normalize(end - middle)));
    rig.set_rotation(limb.tip, tip.rotation);
}

Hinge hinge_of(const Rig& rest, const Limb& limb) {
    const Pose top = rest.place(limb.top);
    const Vec3 side = rest.place(limb.middle).position - top.position,
               all = rest.place(limb.tip).position - top.position;
    const Vec3 line = normalize(all), out = side - line * dot(side, line);
    return {limb, rotate(conjugate(top.rotation), normalize(length(out) > length(all) * 0.01f ? out : Vec3{0, 0, -1}))};
}

void keep_side(const Rig& rig, const Hinge& hinge) {
    const Pose top = rig.place(hinge.limb.top);
    const Vec3 tip = rig.place(hinge.limb.tip).position, side = rig.place(hinge.limb.middle).position - top.position;
    const Vec3 line = normalize(tip - top.position), out = side - line * dot(side, line);
    Vec3 right = rotate(top.rotation, hinge.side);
    right = normalize(right - line * dot(right, line), Vec3{});
    const float wrong = -dot(out, right);
    if (wrong > 0.0f) solve_limb(rig, hinge.limb, tip, out + right * (2.0f * wrong), 1.0f, right);
}

void places_of(const ModelData& model, const Poses& local, Poses& result) {
    result.resize(local.size());
    for (std::size_t i = 0; i < local.size(); ++i) {
        const int parent = model.nodes[i].parent;
        result[i] = parent < 0 ? local[i] : combine(result[static_cast<std::size_t>(parent)], local[i]);
    }
}

Poses rest_pose(const ModelData& model) {
    Poses pose;
    for (const ModelNode& node : model.nodes)
        pose.push_back(node.local);
    return pose;
}

}  // namespace maze::motion

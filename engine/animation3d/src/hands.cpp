// Hands that hold something. The goal is a place next to a node of the own model, for example the other hand with a
// rifle, or a place in the world.
#include "parts.hpp"

namespace maze::motion {

void Hands::plan(const HandIK& settings, const ModelData& model, const std::string& name, bool new_model) {
    if (!new_model && settings == settings_) return;
    const auto same_joints = [](const HeldHand& a, const HeldHand& b) {
        return a.hand == b.hand && a.elbow == b.elbow && a.shoulder == b.shoulder;
    };
    const bool same = !new_model && std::equal(settings.hands.begin(), settings.hands.end(), settings_.hands.begin(),
                                               settings_.hands.end(), same_joints);
    settings_ = settings;
    if (same) return;
    arms_.clear();
    holds_.clear();
    Poses rest = rest_pose(model);
    const Rig rig(model, rest);
    for (const HeldHand& hand : settings.hands) {
        Arm arm;
        arm.limb = find_limb(model, name, "HandIK", hand.hand, hand.elbow, hand.shoulder);
        if (arm.limb.ok()) {
            const Pose shoulder = rig.place(arm.limb.top);
            const Vec3 elbow = rig.place(arm.limb.middle).position, wrist = rig.place(arm.limb.tip).position;
            // Elbows point to where the rest pose bends them, or else backwards.
            const Vec3 line = normalize(wrist - shoulder.position), side = elbow - shoulder.position;
            const Vec3 out = side - line * dot(side, line);
            arm.elbow = rotate(conjugate(shoulder.rotation),
                               normalize(length(out) > length(side) * 0.02f ? out : Vec3{0, 0, 1}));
        }
        arms_.push_back(arm);
    }
    holds_.resize(arms_.size());
}

void Hands::solve(const Rig& rig, const Place& p, Vec3 model_offset) {
    for (std::size_t i = 0; i < arms_.size(); ++i) {
        const HeldHand& settings = settings_.hands[i];
        const Arm& arm = arms_[i];
        Hold& hold = holds_[i];
        if (!arm.limb.ok()) continue;
        const std::optional<Goal> goal = i < goals.size() ? goals[i] : std::nullopt;
        const float wanted = goal ? clamp01(settings.weight) : 0.0f;
        hold.part = settings.seconds > 0.0f ? approach(hold.part, wanted, p.dt / settings.seconds) : wanted;
        if (!(hold.part > 0.0f)) {
            hold.known = false;
            continue;
        }

        Pose place = hold.last;  // what it held, while it lets go of something that is gone
        bool turn = settings.turn;
        if (goal) {
            if (goal->in_world) {
                place = relative(p.world, goal->local);
            } else {
                Pose base = goal->node >= 0 ? rig.place(goal->node) : Pose{-model_offset, {}, {1, 1, 1}};
                base.scale = {1, 1, 1};  // as for NodeAttachment
                place = combine(base, goal->local);
            }
            place.scale = {1, 1, 1};
            const bool other = hold.known && (hold.name != settings.target || hold.entity != settings.entity ||
                                              hold.node != goal->node || hold.world != goal->in_world);
            if (!hold.known) {
                hold.gap = {};
                hold.turn = {};
            } else if (other) {  // from one thing to another: the way between them gets smaller
                hold.gap = hold.shown.position - place.position;
                hold.turn = normalize(hold.shown.rotation * conjugate(place.rotation));
            }
            hold.known = true;
            hold.name = settings.target;
            hold.entity = settings.entity;
            hold.node = goal->node;
            hold.world = goal->in_world;
            hold.last = place;
        }
        const float rest = rest_after(p.dt, settings.seconds);
        hold.gap = hold.gap * rest;
        hold.turn = part_of(hold.turn, rest);
        hold.shown = {place.position + hold.gap, normalize(hold.turn * place.rotation), {1, 1, 1}};

        const float part = smooth(hold.part);
        const Pose now = rig.place(arm.limb.tip);
        const Vec3 elbow = rotate(rig.place(arm.limb.top).rotation, arm.elbow);
        solve_limb(rig, arm.limb, lerp(now.position, hold.shown.position, part), settings.pole, part, elbow);
        if (turn) rig.set_rotation(arm.limb.tip, slerp(now.rotation, hold.shown.rotation, part));
    }
}

}  // namespace maze::motion

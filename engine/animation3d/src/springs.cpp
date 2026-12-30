// Chains of joints that hang and swing. Each joint after the first is a point in the world with a speed. In each step
// the points fly on, are pulled to where the animation has them, fall, are blown, and then get back to their distances,
// out of the body, and into their angles. The joints turn towards the points.
//
// Positions, not forces: a point can be moved as far as needed in one step, and nothing explodes.
#include <algorithm>

#include "parts.hpp"

namespace maze::motion {
namespace {

constexpr float kFrame = 1.0f / 60.0f;  // the numbers of the component are meant for steps of this length
constexpr float kGravity = 9.81f;
constexpr float kAir = 2.2f;  // how much wind of 1 m/s pulls, in metres per second squared for each metre per second
constexpr float kLongestStep = 1.0f / 90.0f;
constexpr float kFarthest = 1.5f;  // metres in one step; beyond, it was put somewhere else

// The part that is reached in `dt` when `part` of the way is made in a sixtieth of a second.
float in_time(float part, float dt) {
    const float n = dt / kFrame;
    return part >= 1.0f ? 1.0f : part * n / (1.0f - part + part * n);
}

// Moves a point out of a capsule.
void push_out(Vec3& p, float radius, Vec3 a, Vec3 b, float capsule, Vec3 aside) {
    const Vec3 line = b - a;
    const float n = dot(line, line), t = n > 1e-10f ? clamp01(dot(p - a, line) / n) : 0.0f;
    const Vec3 nearest = a + line * t, out = p - nearest;
    const float distance = length(out), least = radius + capsule;
    if (distance >= least) return;
    p = nearest + normalize(out, aside) * least;
}

}  // namespace

void Springs::plan(const SpringBones& settings, const ModelData& model, const std::string& name, bool new_model) {
    if (!new_model && settings == settings_) return;
    const auto same_joints = [](const SpringChain& a, const SpringChain& b) {
        return a.root == b.root && a.end == b.end && a.tip == b.tip && a.linked == b.linked && a.loop == b.loop;
    };
    const bool same = !new_model && settings.colliders == settings_.colliders &&
                      std::equal(settings.chains.begin(), settings.chains.end(), settings_.chains.begin(),
                                 settings_.chains.end(), same_joints);
    settings_ = settings;
    if (same) return;
    chains_.clear();
    colliders_.clear();
    now_ = {};
    std::vector<int> first(model.nodes.size(), -1);  // child
    for (std::size_t i = model.nodes.size(); i-- > 0;)
        if (const int parent = model.nodes[i].parent; parent >= 0)
            first[static_cast<std::size_t>(parent)] = static_cast<int>(i);
    int before = -1, ring = -1;  // the chain before, and the first one that is joined with it
    for (std::size_t s = 0; s < settings.chains.size(); ++s) {
        const SpringChain& c = settings.chains[s];
        Chain chain;
        chain.settings = s;
        const int root = find_node(model, name, "SpringBones", c.root);
        const int end = c.end.empty() ? -1 : find_node(model, name, "SpringBones", c.end);
        for (int i = root; i >= 0; i = first[static_cast<std::size_t>(i)]) {
            chain.joints.push_back(i);
            if (i == end) break;
        }
        if (chain.joints.empty()) {
            before = ring = -1;
            continue;
        }
        // One more point beyond the last joint, in the direction of the bone before it.
        const Vec3 last = chain.joints.size() > 1
                              ? model.nodes[static_cast<std::size_t>(chain.joints.back())].local.position
                              : Vec3{};
        const float bone = length(last), tip = c.tip > 0.0f ? c.tip : bone > 0.0f ? bone : 0.1f;
        chain.tip = normalize(last, {0, -1, 0}) * tip;
        const int index = static_cast<int>(chains_.size());
        if (c.linked && before >= 0) {
            if (ring < 0) ring = before;
            chain.links.push_back(before);
        } else {
            ring = -1;
        }
        chains_.push_back(std::move(chain));
        if (c.loop && ring >= 0 && ring != index) chains_.back().links.push_back(ring);
        before = index;
    }
    for (const SpringCollider& c : settings.colliders) {
        Capsule capsule;
        capsule.node = find_node(model, name, "SpringBones", c.node);
        if (capsule.node < 0) continue;
        if (!c.to_node.empty() && (capsule.to_node = find_node(model, name, "SpringBones", c.to_node)) < 0) continue;
        capsule.from = c.from;
        capsule.to = c.to;
        capsule.radius = c.radius;
        colliders_.push_back(capsule);
    }
}

void Springs::solve(const Rig& rig, const Place& p, bool near) {
    if (chains_.empty() || !(p.dt > 0.0f)) return;
    Memory& m = now_;
    m.presence = approach(m.presence, near ? 1.0f : 0.0f, p.dt / 0.5f);
    const float weight = clamp01(settings_.weight) * smooth(m.presence);
    const float size = std::abs(p.world.scale.y);
    if (!(weight > 0.0f) || !(size > 0.0f)) {
        m.known = false;
        return;
    }
    // Where the animation has the joints, in the world.
    struct Goal {
        std::vector<Pose> joints;  // the parent of the first one comes first
        std::vector<Vec3> points;  // of the joints, and the tip
        std::vector<float> lengths;
    };
    std::vector<Goal> goals(chains_.size());
    for (std::size_t c = 0; c < chains_.size(); ++c) {
        const Chain& chain = chains_[c];
        Goal& goal = goals[c];
        Pose at = combine(p.world, rig.place(rig.parent(chain.joints[0])));
        goal.joints.push_back(at);
        for (const int joint : chain.joints) {
            at = combine(at, rig.at(joint));
            goal.joints.push_back(at);
            goal.points.push_back(at.position);
        }
        goal.points.push_back(combine(at, Pose{chain.tip, {}, {1, 1, 1}}).position);
        for (std::size_t i = 0; i + 1 < goal.points.size(); ++i)
            goal.lengths.push_back(length(goal.points[i + 1] - goal.points[i]));
    }
    struct World {
        Vec3 from, to;
        float radius;
    };
    std::vector<World> capsules;
    for (const Capsule& c : colliders_) {
        const Pose node = rig.place(c.node);
        const Vec3 from = combine(node, Pose{c.from, {}, {1, 1, 1}}).position;
        const Vec3 to =
            c.to_node >= 0 ? rig.place(c.to_node).position : combine(node, Pose{c.to, {}, {1, 1, 1}}).position;
        capsules.push_back({p.to_world(from), p.to_world(to), c.radius * size});
    }

    const bool jumped = m.known && length(p.world.position - m.world.position) > kFarthest * size;
    if (!m.known || m.chains.size() != chains_.size()) {
        m.chains.assign(chains_.size(), {});
        for (std::size_t c = 0; c < chains_.size(); ++c)
            for (const Vec3 point : goals[c].points)
                m.chains[c].push_back({point, {}, point, point});
    } else {
        // What the body does is felt only as far as `inertia` says; after a jump, not at all.
        for (std::size_t c = 0; c < chains_.size(); ++c) {
            const float felt = jumped ? 0.0f : clamp01(settings_.chains[chains_[c].settings].inertia);
            if (felt >= 1.0f) continue;
            for (Point& point : m.chains[c]) {
                const Vec3 there = relative(m.world, Pose{point.at, {}, {1, 1, 1}}).position;
                const Vec3 goal = relative(m.world, Pose{point.goal, {}, {1, 1, 1}}).position;
                const Quat turned = part_of(p.world.rotation * conjugate(m.world.rotation), 1.0f - felt);
                point.at = lerp(p.to_world(there), point.at, felt);
                point.goal = lerp(p.to_world(goal), point.goal, felt);
                point.speed = rotate(turned, point.speed);
            }
        }
    }
    m.known = true;
    m.world = p.world;

    const int steps = std::clamp(static_cast<int>(std::ceil(p.dt / kLongestStep)), 1, 8);
    const float dt = p.dt / static_cast<float>(steps);
    std::vector<std::vector<Vec3>> before(chains_.size());  // goals of the last step
    for (std::size_t c = 0; c < chains_.size(); ++c)
        for (const Point& point : m.chains[c])
            before[c].push_back(point.goal);

    for (int s = 1; s <= steps; ++s) {
        const float part = static_cast<float>(s) / static_cast<float>(steps);
        for (std::size_t c = 0; c < chains_.size(); ++c) {
            const SpringChain& set = settings_.chains[chains_[c].settings];
            const Goal& goal = goals[c];
            std::vector<Point>& points = m.chains[c];
            const Vec3 wind =
                p.around && p.around->wind && set.wind > 0.0f ? p.around->wind(points.back().at) * set.wind : Vec3{};
            const float pull = in_time(clamp01(set.stiffness), dt), drag = in_time(clamp01(set.damping), dt);
            points[0].last = points[0].at;
            points[0].at = lerp(before[c][0], goal.points[0], part);
            // The shape that the animation has, turned with the bones that lie before each point.
            Quat turned{};
            for (std::size_t i = 1; i < points.size(); ++i) {
                Point& point = points[i];
                point.last = point.at;
                point.speed = point.speed * (1.0f - drag) + Vec3{0, -kGravity * set.gravity * dt, 0} +
                              (wind - point.speed) * (wind == Vec3{} ? 0.0f : std::min(kAir * dt, 1.0f));
                point.at = point.at + point.speed * dt;
                const Vec3 bone = goal.points[i] - goal.points[i - 1];
                const Vec3 wanted = points[i - 1].at + rotate(turned, bone);
                point.at = lerp(point.at, wanted, pull);
                const Vec3 now = normalize(point.at - points[i - 1].at, normalize(bone));
                turned = normalize(from_to(normalize(rotate(turned, bone), now), now) * turned);
            }
        }
        for (int repeat = 0; repeat < 3; ++repeat) {
            for (std::size_t c = 0; c < chains_.size(); ++c) {  // cloth: neighbours keep their distance
                for (const int other : chains_[c].links) {
                    const auto o = static_cast<std::size_t>(other);
                    const std::size_t n = std::min(m.chains[c].size(), m.chains[o].size());
                    for (std::size_t i = 1; i < n; ++i) {
                        Vec3 &a = m.chains[c][i].at, &b = m.chains[o][i].at;
                        const float wanted = length(goals[c].points[i] - goals[o].points[i]);
                        const Vec3 way = b - a;
                        const float distance = length(way);
                        if (!(distance > 1e-6f)) continue;
                        // Cloth gives way when it is pushed together, and hardly when it is pulled.
                        const float give = distance > wanted ? 0.5f : 0.2f;
                        const Vec3 move = way * ((distance - wanted) / distance * 0.5f * give);
                        a = a + move;
                        b = b - move;
                    }
                }
            }
            for (std::size_t c = 0; c < chains_.size(); ++c) {
                const SpringChain& set = settings_.chains[chains_[c].settings];
                const Goal& goal = goals[c];
                std::vector<Point>& points = m.chains[c];
                const float widest = std::cos(to_radians(std::min(set.max_angle, 180.0f)));
                Quat turned{};
                for (std::size_t i = 1; i < points.size(); ++i) {
                    const Vec3 from = points[i - 1].at, bone = goal.points[i] - goal.points[i - 1];
                    const Vec3 straight = normalize(rotate(turned, bone), {0, -1, 0});
                    Vec3 at = points[i].at;
                    for (const World& capsule : capsules)
                        push_out(at, set.radius * size, capsule.from, capsule.to, capsule.radius, straight);
                    Vec3 way = normalize(at - from, straight);
                    if (const float c0 = dot(way, straight); set.max_angle < 180.0f && c0 < widest) {
                        const Vec3 aside = normalize(way - straight * c0, normalize(cross(straight, {1, 0, 0}), kUp));
                        way = straight * widest + aside * std::sqrt(std::max(0.0f, 1.0f - widest * widest));
                    }
                    points[i].at = from + way * goal.lengths[i - 1];
                    turned = normalize(from_to(straight, way) * turned);
                }
            }
        }
        for (std::vector<Point>& points : m.chains)
            for (Point& point : points)
                point.speed = (point.at - point.last) / dt;
    }

    for (std::size_t c = 0; c < chains_.size(); ++c) {
        std::vector<Point>& points = m.chains[c];
        for (std::size_t i = 0; i < points.size(); ++i)
            points[i].goal = goals[c].points[i];
        // Each joint turns so that its bone goes to the next point.
        Pose above = goals[c].joints[0];
        for (std::size_t i = 0; i < chains_[c].joints.size(); ++i) {
            Pose& local = rig.at(chains_[c].joints[i]);
            const bool last = i + 1 == chains_[c].joints.size();
            const Pose joint = combine(above, local);
            const Vec3 bone = last ? chains_[c].tip : rig.at(chains_[c].joints[i + 1]).position;
            const Vec3 now = normalize(rotate(joint.rotation, joint.scale * bone), {0, -1, 0});
            const Vec3 way = normalize(points[i + 1].at - points[i].at, now);
            const Quat turned = normalize(part_of(from_to(now, way), weight) * joint.rotation);
            local.rotation = normalize(conjugate(above.rotation) * turned);
            above = combine(above, local);
        }
    }
}

}  // namespace maze::motion

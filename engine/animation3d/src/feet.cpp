// Feet on the ground. For each foot: what the animation wants, in the world; where the foot stays while it stands; how
// high the ground is there; then the pelvis goes as low as the legs need it, and the legs are bent.
#include <algorithm>

#include "parts.hpp"

namespace maze::motion {
namespace {

// Lengths are for a person of usual size; everything is multiplied with the scale of the entity.
constexpr float kTouch = 0.02f, kAway = 0.06f;  // height of the sole: it stands, it is in the air
constexpr float kFullLeg = 0.975f;  // a leg is not stretched further, unless the animation does it
constexpr float kStepSeconds = 0.26f;
constexpr float kLeave = 12.0f;  // a foot leaves the ground within a twelfth of a second
constexpr float kHeel = 0.13f;  // a heel is lifted so far to make the leg behind longer
constexpr float kFall = 2.2f;  // metres per second, the fastest way down of the pelvis
constexpr float kPelvisAhead = 0.08f;  // seconds
constexpr float kLookAhead = 0.12f;  // seconds; a foot is lifted before it comes to a step

Quat yaw(float degrees) { return Quat::from_axis_angle(kUp, degrees); }

// Degrees about the vertical axis.
float turn_between(Vec3 from, Vec3 to) {
    return to_degrees(std::atan2(from.z * to.x - from.x * to.z, from.x * to.x + from.z * to.z));
}

// The smaller one, without a corner where they are the same.
float soft_min(float a, float b, float width) {
    const float near = std::max(width - std::abs(a - b), 0.0f);
    return std::min(a, b) - near * near / (4.0f * width);
}

}  // namespace

void Feet::plan(const FootIK& settings, const ModelData& model, const std::string& name, bool new_model) {
    if (!new_model && settings == settings_) return;
    const bool same = !new_model && settings.feet == settings_.feet && settings.toes == settings_.toes &&
                      settings.knees == settings_.knees && settings.thighs == settings_.thighs &&
                      settings.pelvis == settings_.pelvis;
    settings_ = settings;
    if (same) return;
    legs_.clear();
    now_ = {};
    pelvis_ = -1;
    const auto entry = [](const std::vector<std::string>& list, std::size_t i) {
        return i < list.size() ? list[i] : std::string();
    };
    Poses rest = rest_pose(model);
    const Rig rig(model, rest);
    for (std::size_t i = 0; i < std::min(settings.feet.size(), kMaxFeet); ++i) {
        Leg leg;
        leg.limb = find_limb(model, name, "FootIK", settings.feet[i], entry(settings.knees, i), entry(settings.thighs, i));
        if (!leg.limb.ok()) continue;
        leg.toe = find_node(model, name, "FootIK", entry(settings.toes, i));
        const Pose thigh = rig.place(leg.limb.top), ankle = rig.place(leg.limb.tip);
        const Vec3 knee = rig.place(leg.limb.middle).position;
        leg.hip = thigh.position;
        leg.ankle_height = ankle.position.y;
        if (leg.toe >= 0) leg.toe_height = rig.place(leg.toe).position.y;
        leg.length = length(knee - thigh.position) + length(ankle.position - knee);
        leg.front = rotate(conjugate(ankle.rotation), {0, 0, -1});
        const float long_foot = leg.toe >= 0 ? length(flat(rig.place(leg.toe).position - ankle.position)) : 0.0f;
        leg.heel = rotate(conjugate(ankle.rotation), {0, -leg.ankle_height, 0.35f * long_foot});
        // Knees point to where the rest pose bends them, or else forward.
        const Vec3 line = normalize(ankle.position - thigh.position), side = knee - thigh.position;
        const Vec3 out = side - line * dot(side, line);
        const Vec3 forward = normalize(length(out) > leg.length * 0.01f ? out : Vec3{0, 0, -1});
        leg.knee = rotate(conjugate(thigh.rotation), forward);
        legs_.push_back(leg);
    }
    now_.feet.resize(legs_.size());
    if (legs_.empty()) return;
    pelvis_ = settings.pelvis.empty() ? model.nodes[static_cast<std::size_t>(legs_[0].limb.top)].parent
                                      : find_node(model, name, "FootIK", settings.pelvis);
}

void Feet::solve(const Rig& rig, const Place& p, bool on_ground, float stride) {
    if (legs_.empty()) return;
    Memory& m = now_;
    const float dt = p.dt, size = std::abs(p.world.scale.y), floor = p.world.position.y;
    if (!m.started && on_ground && m.presence.value == 0.0f && !m.was_active) m.presence.set(1.0f);
    m.was_active = true;
    m.presence.step(on_ground ? 1.0f : 0.0f, on_ground ? 0.12f : 0.35f, dt);
    const float weight = clamp01(settings_.weight) * smooth(m.presence.value);
    if (!(weight > 0.001f) || !(size > 0.0f)) {
        m.started = false;
        m.body.set(0.0f);
        for (Foot& foot : m.feet)
            foot = {};
        return;
    }
    if (m.started && length(p.world.position - m.last_position) > size) {  // it was put somewhere else
        m.started = false;
        for (Foot& foot : m.feet)
            foot = {};
    }
    const Vec3 traveled = m.started && dt > 0.0f ? p.world.position - m.last_position : Vec3{};
    const float speed = dt > 0.0f ? length(flat(traveled)) / dt : 0.0f;
    m.last_position = p.world.position;

    const float reach = settings_.reach * size, steepest = std::tan(to_radians(std::clamp(settings_.max_slope, 0.0f, 80.0f)));
    const auto ground_at = [&](Vec3 at) -> std::optional<GroundHit> {
        if (!p.around || !p.around->ground) return GroundHit{{at.x, floor, at.z}, kUp, {}};
        return p.around->ground(p.entity, {at.x, floor + reach, at.z}, {at.x, floor - reach, at.z}, settings_.layers);
    };

    // Where it goes, and how steep that is. The ground of stairs jumps, so this looks at almost a metre of it.
    if (speed > 0.15f * size) {
        const Vec3 way = normalize(flat(traveled), {0, 0, -1});
        if (!m.started || dot(m.way.value, way) < 0.0f) m.way.set(way);
        m.way.step(way, 0.15f, dt);
        const Vec3 half = way * (0.4f * size);
        const std::optional<GroundHit> fore = ground_at(p.world.position + half), back = ground_at(p.world.position - half);
        const float rises = (fore ? fore->point.y : floor) - (back ? back->point.y : floor);
        m.gradient.step(rises / (0.8f * size), 0.2f, dt);
    } else {
        m.gradient.step(0.0f, 0.3f, dt);
    }
    const Vec3 way_in_model = normalize(flat(p.direction_to_model(m.way.value)), Vec3{});

    struct Wanted {
        Vec3 ankle_now, ankle;  // in the world
        Quat rotation;
        Vec3 heading, toe;                // horizontal; from the ankle to the toes
        float limit = 0.0f, heel = 0.0f;  // how high the pelvis can be, and how much the heel can go up for that
        float leaves = 0.0f;              // 1: in the air, and still behind the body
    };
    std::array<Wanted, kMaxFeet> wanted;
    float body = 0.0f, body_weight = 0.0f, limit = reach;
    bool someone_steps = false;
    for (const Foot& foot : m.feet)
        someone_steps = someone_steps || foot.step >= 0.0f;

    for (std::size_t i = 0; i < legs_.size(); ++i) {
        const Leg& leg = legs_[i];
        Foot& foot = m.feet[i];
        Wanted& w = wanted[i];
        Pose ankle_in_model = rig.place(leg.limb.tip);
        // Shorter or longer steps: the foot comes closer to the place below its hip.
        const Vec3 step = way_in_model * (dot(ankle_in_model.position - leg.hip, way_in_model) * (stride - 1.0f));
        const Vec3 toe_in_model = (leg.toe >= 0 ? rig.place(leg.toe).position : ankle_in_model.position) + step;
        ankle_in_model.position += step;
        const Vec3 ankle = p.to_world(ankle_in_model.position), toe = p.to_world(toe_in_model);
        const Quat rotation = p.world.rotation * ankle_in_model.rotation;
        // How much higher ankle, heel and toes are than when the foot stands. The heel comes down with the toes up.
        const float ankle_up = ankle.y - floor - leg.ankle_height * size;
        const Vec3 heel = ankle + rotate(p.world.rotation, p.world.scale * rotate(ankle_in_model.rotation, leg.heel));
        const Vec3 heel_in_model = ankle_in_model.position + rotate(ankle_in_model.rotation, leg.heel);
        const float heel_up = heel.y - floor;
        const float toe_up = leg.toe >= 0 ? toe.y - floor - leg.toe_height * size : heel_up;
        const float low = std::min(heel_up, toe_up);
        Vec3 heading = flat(leg.toe >= 0 ? toe - ankle : rotate(rotation, leg.front));
        heading = normalize(heading, foot.known ? foot.heading : rotate(p.world.rotation, {0, 0, -1}));
        const float foot_length = leg.toe >= 0 ? length(flat(toe - ankle)) : 0.12f * size;

        // Does it stand? It must be low, and slow compared with the body: in the middle of a step the toes are only two
        // centimetres above the ground. Turning of the entity does not count, only its way and the animation.
        const float part = leg.toe >= 0 ? clamp01((heel_up - toe_up) / (0.03f * size) * 0.5f + 0.5f) : 0.0f;
        float touch = 1.0f - smooth((low - kTouch * size) / ((kAway - kTouch) * size));
        if (foot.known && dt > 0.0f) {
            const Vec3 way = lerp(heel_in_model, toe_in_model, part) - lerp(foot.heel_in_model, foot.toe_in_model, part);
            const Vec3 moved = flat(rotate(p.world.rotation, p.world.scale * way) + traveled - foot.ground_moved);
            const float slow = (0.25f + 0.35f * speed) * dt, fast = (0.5f + 0.75f * speed) * dt;
            touch *= 1.0f - smooth((length(moved) - slow) / (fast - slow));
            touch = std::max(touch, foot.touch - kLeave * dt);  // it gets faster within some steps
        }
        foot.touch = touch;

        if (!foot.known || !settings_.plant) {
            foot.shift = {};
            foot.turned = 0.0f;
        } else {
            // The point of the foot that carries it stays where it was.
            const Vec3 carries = lerp(heel, toe, part), carried = lerp(foot.heel_at, foot.toe, part);
            const Vec3 was = foot.ankle + foot.shift + rotate(yaw(foot.turned), carried - foot.ankle);
            const float turned = wrap(foot.turned - turn_between(foot.heading, heading));
            const Vec3 shift = flat(was + foot.ground_moved - ankle - rotate(yaw(turned), carries - ankle));
            if (foot.step >= 0.0f && touch < 0.3f) foot.step = -1.0f;  // the animation makes a step itself
            if (foot.step >= 0.0f) {
                foot.step += dt;
                const float rest = 1.0f - smooth(foot.step / kStepSeconds);
                foot.shift = foot.step_shift * rest;
                foot.turned = foot.step_turned * rest;
                if (foot.step >= kStepSeconds) foot.step = -1.0f, foot.still = 0.0f;
            } else {
                const float rest = rest_after(dt, 0.35f);
                foot.shift = lerp(foot.shift * rest, shift, touch);
                foot.turned = lerp(foot.turned * rest, turned, touch);
                foot.still = touch > 0.9f ? foot.still + dt : 0.0f;
                const float most = settings_.plant_distance * size, angle = settings_.plant_angle;
                const float off = length(foot.shift), far = std::max(most > 0.0f ? off / most : 0.0f, angle > 0.0f ? std::abs(foot.turned) / angle : 0.0f);
                if (speed > 0.4f * size) {  // while it walks, a foot that is pulled too far slides
                    if (off > most) foot.shift = foot.shift * (most / off);
                    foot.turned = std::clamp(foot.turned, -angle, angle);
                } else if (touch > 0.5f && !someone_steps) {
                    const bool rests = foot.still > 0.5f && speed < 0.05f && (off > 0.045f * size || std::abs(foot.turned) > 10.0f);
                    if (far > 1.0f || rests) {
                        foot.step = 0.0f;
                        foot.step_shift = foot.shift;
                        foot.step_turned = foot.turned;
                        someone_steps = true;
                    }
                }
            }
        }

        // The ground under both ends of the foot.
        const Vec3 at = ankle + foot.shift, front = rotate(yaw(foot.turned), heading), tip = at + front * foot_length;
        const std::optional<GroundHit> back = ground_at(at), fore = ground_at(tip);
        float height = floor;
        Vec3 normal = kUp, moved{};
        if (back || fore) {
            const float a = back ? back->point.y : -1e9f, b = fore ? fore->point.y : -1e9f;
            const GroundHit& carrier = a >= b ? *back : *fore;
            height = carrier.point.y;
            normal = carrier.normal;
            moved = back ? back->moved : fore->moved;
            if (back && fore && std::abs(a - b) <= steepest * foot_length) {  // not on an edge
                height = a;
                const Vec3 along = normalize(flat(tip - at) + Vec3{0, b - a, 0}, front);
                const Vec3 mean = normalize(back->normal + fore->normal, kUp);
                normal = normalize(mean - along * dot(mean, along), kUp);
            }
        }
        if (normal.y < 0.05f) normal = kUp;
        if (const float slope = length(flat(normal)) / normal.y; slope > steepest)
            normal = normalize(flat(normal) * (steepest / slope) + Vec3{0, normal.y, 0}, kUp);

        float lift = 0.0f;
        if (foot.step >= 0.0f) {
            const float t = clamp01(foot.step / kStepSeconds);
            lift = 4.0f * t * (1.0f - t) * std::min(0.03f * size + 0.2f * length(foot.step_shift), 0.08f * size);
            touch *= 1.0f - smooth(4.0f * t * (1.0f - t) * 2.0f);
        }
        float ahead = height;
        if (foot.known && touch < 0.5f && dt > 0.0f) {
            // Where it will be soon. One that slows down comes less far, and often not over the next step.
            const Vec3 fast = flat(ankle - foot.ankle) / dt;
            const float now = length(fast), slower = std::max((foot.speed - now) / dt, 0.0f);
            const float time = slower * kLookAhead > now ? now / slower : kLookAhead;
            const float way = now * time - 0.5f * slower * time * time;
            foot.speed = now;
            if (way > 0.02f * size)
                if (const auto hit = ground_at(tip + fast * (way / now)); hit && hit->point.y > height)
                    ahead = lerp(height, hit->point.y, 1.0f - smooth(touch * 2.0f));
        }
        if (!foot.known) {
            foot.ground.set(height);
            foot.normal.set(normal);
        }
        foot.ground.step(ahead, ahead > foot.ground.value ? 0.16f : 0.1f, dt);
        foot.normal.step(normal, lerp(0.2f, 0.08f, touch), dt);
        // Not below the surface; a foot that meets the edge of a step still needs some pictures to get over it.
        const float over = std::max(low, 0.0f) + lift, inside = height - over - foot.ground.value;
        if (inside > 0.0f) foot.ground.value += std::min(inside, 2.0f * size * dt);

        const Vec3 up = normalize(lerp(kUp, normalize(foot.normal.value, kUp), 0.35f + 0.65f * touch), kUp);
        w.ankle_now = ankle;
        w.ankle = at;
        // The lowest part of a standing foot is exactly on the ground, also when the animation is not that precise.
        w.ankle.y = foot.ground.value + ankle_up - low * touch + leg.ankle_height * size / up.y + lift;
        w.rotation = from_to(kUp, up) * yaw(foot.turned) * rotation;
        const Vec3 hip = p.to_world(rig.place(leg.limb.top).position);
        const float full = leg.length * size;
        const float longest = std::clamp(length(hip - ankle) / full, kFullLeg, 0.995f) * full;
        const Vec3 across = flat(hip - w.ankle);
        const float down = std::sqrt(std::max(0.0f, longest * longest - dot(across, across)));
        // Counts for a foot in the air, too: so the pelvis goes down while the foot does, and not when it arrives.
        w.limit = w.ankle.y + down - hip.y;
        // A leg that stays behind gets longer when its heel leaves the ground.
        w.heading = front;
        const float behind = smooth(dot(flat(hip - w.ankle), m.way.value) / (0.3f * size) * std::min(speed / (0.5f * size), 1.0f));
        if (leg.toe >= 0) w.heel = std::max(kHeel * size - std::max(ankle_up, 0.0f), 0.0f) * behind;
        w.leaves = (1.0f - touch) * behind;
        w.toe = rotate(w.rotation * conjugate(rotation), toe - ankle);
        const float counts = 0.15f + touch;
        // Only the ground counts: an animation whose feet float a little must not pull the body down.
        body += (foot.ground.value + lift - floor) * counts;
        body_weight += counts;

        foot.known = true;
        foot.ankle = ankle;
        foot.toe = toe;
        foot.heel_at = heel;
        foot.heel_in_model = heel_in_model;
        foot.toe_in_model = toe_in_model;
        foot.heading = heading;
        foot.ground_moved = moved;
    }

    const float usual = std::clamp(body / body_weight, -reach, reach);
    for (std::size_t i = 0; i < legs_.size(); ++i) {
        const float lacks = std::max(usual - wanted[i].limit, 0.0f);
        Follow<float>& heel = m.feet[i].heel;
        heel.step(std::min(lacks * lacks / (lacks + 0.01f * size), wanted[i].heel), 0.12f, dt);
        float can = wanted[i].limit + std::max(heel.value, 0.0f);
        // One that leaves the ground does not hold the body back: it goes up itself.
        const float up = std::max(usual - can, 0.0f) * wanted[i].leaves;
        wanted[i].ankle.y += up;
        can += up;
        limit = std::min(limit, can);
    }

    // The pelvis looks a little ahead, so that it goes down slowly and is not stopped by the length of a leg. It moves
    // slowly in the world, not from the entity: a body that climbs stairs jumps from step to step.
    limit = floor + std::max(limit, -reach);
    float soon = limit;
    if (m.started && dt > 0.0f) {
        // Its lowest point within that time, if it goes on to slow down as it does now.
        const float now = (limit - m.last_limit) / dt, slower = std::max((now - m.limit_speed) / dt, 0.0f);
        m.limit_speed = now;
        const float time = now >= 0.0f ? 0.0f : slower * kPelvisAhead > -now ? -now / slower : kPelvisAhead;
        soon += now * time + 0.5f * slower * time * time;
    }
    m.last_limit = limit;
    const float target = soft_min(floor + usual, soon, 0.03f * size);
    if (!m.started) m.body.set(target);
    m.body.step(target, 0.25f, dt);
    // It does not fall: rather a foot comes to the ground a little later.
    const float fall = std::max(kFall * size * dt, -1.25f * traveled.y);
    const float lowest = m.started && dt > 0.0f ? m.last_body - fall : -1e9f;
    m.body.value = std::clamp(std::max(std::min(m.body.value, limit), lowest), floor - reach, floor + reach);
    m.last_body = m.body.value;
    m.started = true;

    if (pelvis_ >= 0) rig.move(pelvis_, p.direction_to_model({0, (m.body.value - floor) * weight / size, 0}));
    for (std::size_t i = 0; i < legs_.size(); ++i) {
        const Leg& leg = legs_[i];
        Wanted& w = wanted[i];
        // The heel goes up, about the toes.
        float heel = 0.0f;
        const Vec3 across = cross(w.heading, {0, -1, 0});
        if (const float up = m.feet[i].heel.value; up > 1e-5f && leg.toe >= 0) {
            const float along = dot(w.toe, w.heading), reaches = std::max(std::sqrt(along * along + w.toe.y * w.toe.y), 0.01f * size);
            const float now = std::asin(std::clamp(-w.toe.y / reaches, -0.98f, 0.98f));
            heel = to_degrees(std::asin(std::min(std::sin(now) + up / reaches, 0.98f)) - now);
            const Quat turn = Quat::from_axis_angle(across, heel);
            w.ankle += w.toe - rotate(turn, w.toe);
            w.rotation = turn * w.rotation;
        }
        const Vec3 target_ankle = p.to_model(lerp(w.ankle_now, w.ankle, weight));
        const Quat animated = rig.place(leg.limb.tip).rotation;
        const Quat rotation = slerp(animated, conjugate(p.world.rotation) * w.rotation, weight);
        const Vec3 knee = rotate(rig.place(leg.limb.top).rotation, leg.knee);
        solve_limb(rig, leg.limb, target_ankle, {}, 0.0f, knee);
        // The knee goes with a foot that is turned.
        if (const float turned = m.feet[i].turned * 0.5f * weight; std::abs(turned) > 0.1f) {
            const Vec3 axis = rig.place(leg.limb.top).position - rig.place(leg.limb.tip).position;
            rig.turn(leg.limb.top, Quat::from_axis_angle(axis, turned));
        }
        rig.set_rotation(leg.limb.tip, rotation);
        if (heel > 0.0f) rig.turn(leg.toe, Quat::from_axis_angle(p.direction_to_model(across), -heel * weight));  // stays flat
    }
}

}  // namespace maze::motion

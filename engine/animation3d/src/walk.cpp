#include "walk.hpp"

#include <algorithm>
#include <cmath>

#include "maze/animation3d/animation_system.hpp"
#include "maze/core/log.hpp"

namespace maze::motion {
namespace {

constexpr int kSamples = 64;  // of a cycle
constexpr float kShortest = 0.35f, kLongest = 1.1f;  // steps, compared with the animation
constexpr float kStart = 0.18f, kStop = 0.1f;  // metres per second
constexpr float kFastest = 100.0f;
// Somebody who turns round twice within a moment does not walk to and fro: he goes where he gets to.
constexpr float kRestless = 1.4f, kDrift = 0.9f;  // seconds, until a hundredth of it is left

float whole(float v) {  // the place in a cycle, from 0 to less than 1
    v -= std::floor(v);
    return v < 1.0f ? v : 0.0f;
}

float median(std::vector<float> v) {
    std::sort(v.begin(), v.end());
    return v.empty() ? 0.0f : v[v.size() / 2];
}

float yaw_of(Quat q) {  // of a rotation, about the vertical axis; degrees
    return to_degrees(2.0f * std::atan2(q.y, q.w));
}

}  // namespace

// --- What the feet say ---

const Measured& Measurements::of(const Clips& clips, int clip, const std::array<int, 2>& feet) {
    const ModelAnimation& animation = clips.at(clip);
    Entry& entry = all_[Key{&clips, clip, feet}];
    if (!entry.clips.expired()) return entry.measured;
    entry.clips = clips.weak_from_this();
    Measured& m = entry.measured;
    m = {};
    if (!(animation.duration > 0.0f)) return m;

    const ModelData& model = *clips.model;
    const Poses rest = rest_pose(model);
    Poses pose = rest;
    const Rig rig(model, pose);
    const float step = animation.duration / kSamples;
    // The toes are the first joint below a foot, if there is one.
    std::array<int, 2> toes{-1, -1};
    for (std::size_t f = 0; f < 2; ++f)
        for (std::size_t i = 0; i < model.nodes.size() && feet[f] >= 0 && toes[f] < 0; ++i)
            if (model.nodes[i].parent == feet[f]) toes[f] = static_cast<int>(i);
    int hips = feet[0];  // the first joint above both feet
    while (hips >= 0 && feet[1] >= 0 && !is_below(model, feet[1], hips))
        hips = rig.parent(hips);

    // The other joints would only cost time: people have many animations, and all are measured in one step.
    std::vector<bool> needed(model.nodes.size());
    for (const int end : {feet[0], feet[1], toes[0], toes[1], hips})
        for (int node = end; node >= 0; node = rig.parent(node))
            needed[static_cast<std::size_t>(node)] = true;

    std::vector<Vec3> ankle[2], toe[2];
    std::vector<float> yaw;
    const Quat hips_rest = hips >= 0 ? rig.place(hips).rotation : Quat{};
    for (int k = 0; k <= kSamples; ++k) {
        pose = rest;
        clips.sample(clip, step * static_cast<float>(k), pose, &needed);
        for (std::size_t f = 0; f < 2; ++f) {
            ankle[f].push_back(feet[f] >= 0 ? rig.place(feet[f]).position : Vec3{});
            toe[f].push_back(toes[f] >= 0 ? rig.place(toes[f]).position : ankle[f].back());
        }
        const float now = hips >= 0 ? yaw_of(rig.place(hips).rotation * conjugate(hips_rest)) : 0.0f;
        yaw.push_back(yaw.empty() ? now : yaw.back() + wrap(now - yaw.back()));
    }
    for (const float y : yaw)
        m.turned.push_back(y - yaw.front());
    if (feet[0] < 0 || feet[1] < 0) return m;

    const auto speed_at = [&](const std::vector<Vec3>& p, int k) {  // the last sample is the first one again
        const auto at = [&](int i) { return p[static_cast<std::size_t>((i + kSamples) % kSamples)]; };
        return flat(at(k + 1) - at(k - 1)) / (2.0f * step);
    };
    const auto lowest = [](const std::vector<Vec3>& p) {
        float y = p[0].y;
        for (const Vec3 v : p)
            y = std::min(y, v.y);
        return y;
    };
    // A foot that carries the body is low and goes backwards; how fast, says the middle of all of these.
    std::vector<float> x, z;
    const float height = std::max(lowest(ankle[0]), 0.05f);
    struct Low {
        std::vector<bool> on;
        std::vector<Vec3> speed;
    } low[2];
    for (std::size_t f = 0; f < 2; ++f) {
        const float ankle_floor = lowest(ankle[f]), toe_floor = lowest(toe[f]);
        for (int k = 0; k < kSamples; ++k) {
            const auto i = static_cast<std::size_t>(k);
            const bool heel = ankle[f][i].y - ankle_floor < 0.2f * height;
            const bool front = toes[f] >= 0 && toe[f][i].y - toe_floor < 0.12f * height;
            low[f].on.push_back(heel || front);
            low[f].speed.push_back(speed_at(front ? toe[f] : ankle[f], k));
            if (heel || front) x.push_back(low[f].speed.back().x), z.push_back(low[f].speed.back().z);
        }
    }
    const Vec3 ground{median(x), 0, median(z)};
    m.speed = length(ground);
    m.direction = m.speed > 0.0f ? angles_of(-ground / m.speed).yaw : 0.0f;
    if (m.speed < 0.15f) return m;
    m.walks = true;
    for (std::size_t f = 0; f < 2; ++f) {
        // The longest time without interruption in which the foot stands.
        const auto stands = [&](int k) {
            const auto i = static_cast<std::size_t>((k + 2 * kSamples) % kSamples);
            return low[f].on[i] && length(low[f].speed[i] - ground) < 0.6f * m.speed;
        };
        int best = 0, best_length = 0;
        for (int k = 0; k < kSamples; ++k) {
            if (!stands(k) || stands(k - 1)) continue;
            int n = 1;
            while (n < kSamples && stands(k + n))
                ++n;
            if (n > best_length) best = k, best_length = n;
        }
        const float begin = static_cast<float>(best) / kSamples,
                    half = static_cast<float>(best_length) * 0.5f / kSamples;
        m.down[f] = whole(begin);
        m.middle[f] = whole(begin + half);
    }
    return m;
}

void Measurements::forget_unused() {
    std::erase_if(all_, [](const auto& entry) { return entry.second.clips.expired(); });
}

// --- Walker ---

void Walker::plan(const Locomotion& settings, const std::shared_ptr<const Clips>& clips, const std::string& name,
                  Measurements& measurements, bool new_model) {
    const bool same = !new_model && settings.stances == settings_.stances && settings.feet == settings_.feet;
    const bool changed = new_model || !(settings == settings_);
    if (!changed) return;
    const std::string old_name = set_ < sets_.size() ? sets_[set_].name : std::string();
    settings_ = settings;
    if (!same) {
        clips_ = clips;
        sets_.clear();
        feet_ = {-1, -1};
        for (std::size_t f = 0; f < std::min<std::size_t>(2, settings.feet.size()); ++f)
            feet_[f] = find_node(*clips->model, name, "Locomotion", settings.feet[f]);
        hinges_.clear();
        Poses rest = rest_pose(*clips->model);
        for (const int foot : feet_) {
            Limb leg;
            leg.tip = foot;
            const auto above = [&](int n) {
                return n < 0 ? -1 : clips->model->nodes[static_cast<std::size_t>(n)].parent;
            };
            leg.middle = above(leg.tip);
            leg.top = above(leg.middle);
            if (leg.ok()) hinges_.push_back(hinge_of(Rig(*clips->model, rest), leg));
        }
        const auto find = [&](const std::string& animation) {
            const int clip = animation.empty() ? -1 : clips->find(animation);
            if (clip < 0 && !animation.empty())
                log::warn("Locomotion: model \"{}\" has no animation '{}'", name, animation);
            return clip;
        };
        for (const Stance& stance : settings.stances) {
            Set set;
            set.name = stance.name;
            set.idle = find(stance.idle);
            if (set.idle >= 0) set.idle_seconds = clips->at(set.idle).duration;
            for (const Gait& gait : stance.moves) {
                Move move;
                move.clip = find(gait.animation);
                if (move.clip < 0) continue;
                const Measured& m = measurements.of(*clips, move.clip, feet_);
                move.seconds = std::max(clips->at(move.clip).duration, 0.05f);
                move.speed = gait.speed > 0.0f ? gait.speed : m.speed;
                move.direction = gait.speed > 0.0f ? wrap(gait.direction) : m.direction;
                std::copy(std::begin(m.middle), std::end(m.middle), move.middle);
                std::copy(std::begin(m.down), std::end(m.down), move.down);
                if (!m.walks && !(gait.speed > 0.0f)) {
                    log::warn("Locomotion: the feet of animation '{}' of model \"{}\" do not walk; give it a speed",
                              gait.animation, name);
                    continue;
                }
                set.moves.push_back(move);
            }
            const std::string* turns[] = {&stance.turn_left, &stance.turn_right};
            for (std::size_t i = 0; i < 2; ++i) {
                Turn& turn = set.turns[i];
                turn.clip = find(*turns[i]);
                if (turn.clip < 0) continue;
                turn.seconds = clips->at(turn.clip).duration;
                turn.turned = measurements.of(*clips, turn.clip, feet_).turned;
                if (turn.turned.empty() || std::abs(turn.turned.back()) < 5.0f) {
                    log::warn("Locomotion: animation '{}' of model \"{}\" does not turn", *turns[i], name);
                    turn.clip = -1;
                }
            }
            sets_.push_back(std::move(set));
        }
        started_ = started_ && !new_model;
    }
    std::size_t wanted = 0;
    for (std::size_t i = 0; i < sets_.size(); ++i)
        if (sets_[i].name == settings.stance) wanted = i;
    if (!same || wanted != set_ || (set_ < sets_.size() && sets_[set_].name != old_name)) {
        set_ = wanted;
        cut_ = true;
        kind_ = kind_ == Kind::Turn ? Kind::Stand : kind_;
        weights_.clear();
        find_phase_ = kind_ == Kind::Move;
    }
}

// The part of the animation in which the left foot carries the body becomes phase 0, and that of the right one 0.5.
float Walker::time_at(const Move& move, float phase) {
    const float left = move.middle[0], right = move.middle[1] > left ? move.middle[1] : move.middle[1] + 1.0f;
    const float at = phase < 0.5f ? lerp(left, right, phase * 2.0f) : lerp(right, left + 1.0f, phase * 2.0f - 1.0f);
    return whole(at) * move.seconds;
}

float Walker::phase_at(const Move& move, float moment) {
    const float way = whole(moment - move.middle[0]), half = whole(move.middle[1] - move.middle[0]);
    return way < half ? 0.5f * way / half : 0.5f + 0.5f * (way - half) / (1.0f - half);
}

float Walker::turn_time(const Turn& turn, float degrees) const {
    // The first moment in which the animation has turned so far.
    const float sign = turn.turned.back() < 0.0f ? -1.0f : 1.0f;
    float most = 0.0f;
    for (std::size_t i = 0; i + 1 < turn.turned.size(); ++i) {
        const float a = std::max(turn.turned[i] * sign, most), b = std::max(turn.turned[i + 1] * sign, a);
        most = a;
        if (degrees <= b && b > a)
            return (static_cast<float>(i) + (degrees > a ? (degrees - a) / (b - a) : 0.0f)) /
                   static_cast<float>(turn.turned.size() - 1) * turn.seconds;
    }
    return turn.seconds;
}

// How much each animation counts for a movement: 1 at its own speed and direction, 0 at those of the others.
void Walker::weigh(const Set& set, float speed, float direction) {
    weights_.assign(set.moves.size(), 0.0f);
    float sum = 0.0f;
    const auto way = [](const Move& from, float to_speed, float to_direction, float mean) {
        return Vec2{(to_speed - from.speed) / mean, to_radians(wrap(to_direction - from.direction)) * 2.0f};
    };
    for (std::size_t i = 0; i < set.moves.size(); ++i) {
        const Move& move = set.moves[i];
        float weight = 1.0f;
        for (std::size_t j = 0; j < set.moves.size(); ++j) {
            const Move& other = set.moves[j];
            const float mean = std::max((move.speed + other.speed) * 0.5f, 0.01f);
            const Vec2 across = way(move, other.speed, other.direction, mean), here = way(move, speed, direction, mean);
            const float n = dot(across, across);
            if (j == i || !(n > 1e-8f)) continue;
            weight = std::min(weight, 1.0f - dot(here, across) / n);
        }
        weights_[i] = std::max(weight, 0.0f);
        sum += weights_[i];
    }
    for (float& weight : weights_)
        weight = sum > 0.0f ? weight / sum : 1.0f / static_cast<float>(weights_.size());
}

void Walker::advance(const Input& in) {
    steps_.clear();
    dt_ += in.dt;
    if (set_ >= sets_.size()) return;
    const Set& set = sets_[set_];
    const Quat turned = Quat::from_axis_angle(kUp, in.yaw);
    const auto sane = [](float v) { return std::isfinite(v) ? std::clamp(v, -kFastest, kFastest) : 0.0f; };
    Vec3 world{sane(in.velocity.x), 0.0f, sane(in.velocity.z)};
    if (!started_) {
        velocity_.set(world);
        drift_.set(world);
        busy_.set(length(world));
        went_ = {};
        restless_ = 0.0f;
        to_and_fro_ = false;
        yaw_ = in.yaw;
        idle_time_ = in.first_moment;
        kind_ = Kind::Stand;
        still_ = 0.0f;
    }
    drift_.step(world, kDrift, in.dt);
    busy_.step(length(world), kDrift, in.dt);
    restless_ *= rest_after(in.dt, kRestless);
    if (length(world) > kStart) {
        if (dot(world, went_) < 0.0f) restless_ = std::min(restless_ + 1.0f, 3.0f);
        went_ = world;
    }
    to_and_fro_ = restless_ > (to_and_fro_ ? 0.5f : 1.5f);
    if (to_and_fro_) world = length(drift_.value) > 0.4f * busy_.value ? drift_.value : Vec3{};
    velocity_.step(world, settings_.response, in.dt);
    const float yaw_step = wrap(in.yaw - yaw_);
    yaw_ = in.yaw;
    const float turn_speed = in.dt > 0.0f ? yaw_step / in.dt : 0.0f;
    turning_ = lerp(turn_speed, turning_, rest_after(in.dt, 0.15f));

    const float speed = length(velocity_.value);
    const Kind before = kind_;
    if (!set.moves.empty() && (speed > kStart || (kind_ == Kind::Move && speed > kStop))) {
        kind_ = Kind::Move;
    } else if (kind_ == Kind::Move) {
        kind_ = Kind::Stand;
    }
    if (kind_ != Kind::Move) {
        const int side = turning_ > 0.0f ? 0 : 1;
        if (kind_ == Kind::Stand && std::abs(turning_) > 25.0f && set.turns[side].clip >= 0) {
            kind_ = Kind::Turn;
            turn_ = side;
            turn_seconds_ = turn_degrees_ = still_ = 0.0f;
        } else if (kind_ == Kind::Turn) {
            const Turn& turn = set.turns[turn_];
            const float sign = turn_ == 0 ? 1.0f : -1.0f, whole_turn = std::abs(turn.turned.back());
            turn_degrees_ += yaw_step * sign;
            still_ = std::abs(turn_speed) < 10.0f ? still_ + in.dt : 0.0f;
            const float at = turn_time(turn, turn_degrees_);
            // The feet go as far as the entity has turned. When it stops, they finish their step.
            turn_seconds_ = std::max(at, still_ > 0.05f ? turn_seconds_ + in.dt : turn_seconds_);
            if (turn_degrees_ >= whole_turn && still_ == 0.0f) {
                turn_degrees_ -= whole_turn;
                turn_seconds_ = turn_time(turn, turn_degrees_);
            } else if (turn_seconds_ >= turn.seconds || (still_ > 0.1f && turn_seconds_ < 0.2f * turn.seconds) ||
                       turning_ * sign < -25.0f) {
                kind_ = Kind::Stand;
            }
        }
    }
    if (kind_ != before) {
        cut_ = true;
        if (kind_ == Kind::Stand && started_) idle_time_ = 0.0f;
        find_phase_ = kind_ == Kind::Move;
    }
    if (set.idle_seconds > 0.0f)
        idle_time_ = std::fmod(idle_time_ + (kind_ == before && started_ ? in.dt : 0.0f), set.idle_seconds);
    if (kind_ == Kind::Move) {
        const Vec3 local = rotate(conjugate(turned), velocity_.value);
        // A mix of two directions goes in a third one and is slower than both. Look for the one that goes where the
        // entity does.
        const float wanted = angles_of(normalize(local, {0, 0, -1})).yaw;
        float direction = wanted, usual = 0.0f, seconds = 0.0f;
        last_weights_ = weights_;
        for (int i = 0; i < 4; ++i) {
            weigh(set, speed, direction);
            Vec3 way;
            seconds = 0.0f;
            for (std::size_t k = 0; k < weights_.size(); ++k) {
                way += direction_of({set.moves[k].direction, 0.0f}) * (weights_[k] * set.moves[k].speed);
                seconds += weights_[k] * set.moves[k].seconds;
            }
            usual = length(way);
            const float off = usual > 0.05f ? wrap(wanted - angles_of(way / usual).yaw) : 0.0f;
            if (std::abs(off) < 1.0f || std::abs(off) > 60.0f) break;
            direction += off;
        }
        // Forwards after backwards, or the other way round: another walk begins.
        float changed = 0.0f;
        for (std::size_t i = 0; i < std::min(weights_.size(), last_weights_.size()); ++i)
            changed += std::abs(weights_[i] - last_weights_[i]);
        if (changed > 0.6f && !cut_) cut_ = find_phase_ = true;
        const float fast = speed / std::max(usual, 0.01f);
        // Who walks slowly makes shorter steps, not only slower ones. So does everybody uphill, downhill and on stairs.
        float stride = 1.0f;
        if (in.any_stride) {
            const float length = std::clamp(settings_.step_length, kShortest, kLongest);
            stride = std::clamp(length * std::sqrt(std::min(fast, 1.0f)) / (1.0f + 3.5f * in.gradient * in.gradient),
                                kShortest, std::max(length, 1.0f));
        }
        const float rate =
            std::clamp(fast / stride, settings_.min_rate, std::max(settings_.max_rate, settings_.min_rate));
        stride_ = in.any_stride ? std::clamp(fast / rate, kShortest, kLongest) : 1.0f;
        rate_ = rate / seconds;
        if (!find_phase_ || !started_) {
            const float last = phase_;
            phase_ = whole(phase_ + rate_ * in.dt);
            // Steps of the feet, at the moment in which they come down in the animation that counts most.
            const auto most =
                static_cast<std::size_t>(std::max_element(weights_.begin(), weights_.end()) - weights_.begin());
            const Move& move = set.moves[most];
            for (int f = 0; f < 2; ++f) {
                const float way = whole(phase_at(move, move.down[f]) - last);
                if (way > 0.0f && way <= whole(phase_ - last)) steps_.push_back({&clips_->at(move.clip).name, f == 0});
            }
        }
    }
    started_ = true;
}

void Walker::sample_now(const Poses& rest, Poses& out, float ahead) const {
    out = rest;
    const Set& set = sets_[set_];
    if (kind_ == Kind::Move) {
        Poses one;
        const float phase = whole(phase_ + rate_ * ahead);
        float sum = 0.0f;
        for (std::size_t i = 0; i < set.moves.size(); ++i) {
            const float weight = weights_[i];
            if (weight < 0.001f) continue;
            const Move& move = set.moves[i];
            one = rest;
            clips_->sample(move.clip, time_at(move, phase), one);
            sum += weight;
            if (sum == weight) {
                out.swap(one);
                continue;
            }
            for (std::size_t n = 0; n < out.size(); ++n)
                out[n] = lerp(out[n], one[n], weight / sum);
        }
        return;
    }
    if (kind_ == Kind::Turn) {
        const Turn& turn = set.turns[turn_];
        const float time = std::min(turn_seconds_ + (still_ > 0.05f ? ahead : 0.0f), turn.seconds);
        clips_->sample(turn.clip, time, out);
        // The entity turns itself: what the animation has turned is taken away.
        const float at = time / turn.seconds * static_cast<float>(turn.turned.size() - 1);
        const auto i = std::min(static_cast<std::size_t>(at), turn.turned.size() - 2);
        const float degrees = lerp(turn.turned[i], turn.turned[i + 1], at - static_cast<float>(i));
        const Quat back = Quat::from_axis_angle(kUp, -degrees);
        for (std::size_t n = 0; n < out.size(); ++n)
            if (clips_->model->nodes[n].parent < 0) {
                out[n].position = rotate(back, out[n].position);
                out[n].rotation = normalize(back * out[n].rotation);
            }
        return;
    }
    if (set.idle < 0) return;
    const float time = idle_time_ + ahead;
    clips_->sample(set.idle, set.idle_seconds > 0.0f ? std::fmod(time, set.idle_seconds) : 0.0f, out);
}

// Begins to walk with the foot that fits: the moment of the cycle whose feet are closest to where they are now.
void Walker::find_phase(const Poses& rest) {
    if (shown_.size() != rest.size() || feet_[0] < 0 || feet_[1] < 0) return;
    const ModelData& model = *clips_->model;
    const Rig now(model, shown_);
    const Vec3 left = now.place(feet_[0]).position, right = now.place(feet_[1]).position;
    float best = std::numeric_limits<float>::infinity(), found = phase_;
    Poses pose;
    for (int i = 0; i < 16; ++i) {
        phase_ = static_cast<float>(i) / 16.0f;
        sample_now(rest, pose, 0.0f);
        const Rig there(model, pose);
        const Vec3 a = there.place(feet_[0]).position - left, b = there.place(feet_[1]).position - right;
        const float error = dot(a, a) + dot(b, b);
        if (error < best) best = error, found = phase_;
    }
    phase_ = found;
}

void Walker::solve(const Poses& rest, Poses& out) {
    if (set_ >= sets_.size()) {
        out = rest;
        return;
    }
    if (std::exchange(find_phase_, false)) find_phase(rest);
    sample_now(rest, out, 0.0f);
    Poses soon;
    if (cut_) sample_now(rest, soon, dt_);
    inertia_.step(out, cut_, cut_ ? &soon : nullptr, settings_.blend_seconds, dt_);
    cut_ = false;
    dt_ = 0.0f;
    shown_ = out;
}

void Walker::peek(const Poses& rest, Poses& out, float ahead) const {
    if (set_ < sets_.size())
        sample_now(rest, out, ahead);
    else
        out = rest;
}

}  // namespace maze::motion

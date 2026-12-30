#include "mixer.hpp"

#include <algorithm>
#include <cmath>

#include "maze/animation3d/animation_system.hpp"
#include "maze/core/log.hpp"

namespace maze::motion {
namespace {

// More animations that change into each other at the same time are not told apart; the oldest ones stop moving.
constexpr std::size_t kMaxSources = 4;
constexpr float kMaxPasses = 100.0f;  // in one step; further ones give no events

float duration(const Clips& clips, int animation) { return animation < 0 ? 0.0f : clips.at(animation).duration; }

// The time of a source counts in this length: that of the first animation, or of the longest if the first is a single
// pose.
float length_of(const Clips& clips, const Source& source) {
    if (source.animations.empty()) return 0.0f;
    float length = duration(clips, source.animations[0]);
    if (length > 0.0f) return length;
    for (int animation : source.animations)
        length = std::max(length, duration(clips, animation));
    return length;
}

struct Place {  // between two animations of the list
    std::size_t first = 0, second = 0;
    float mix = 0.0f;
};
Place place_of(const Source& source) {
    const float last = static_cast<float>(source.animations.size() - 1);
    const float at = source.blend > 0.0f ? std::min(source.blend, last) : 0.0f;
    Place place;
    place.first = static_cast<std::size_t>(at);
    place.mix = at - static_cast<float>(place.first);
    place.second = place.mix > 0.0f ? place.first + 1 : place.first;
    return place;
}

// Finds the events that a source passes. In a mix, one animation speaks for all: the one with the larger part. Otherwise
// walk and run together would make four steps in each cycle.
class Events {
public:
    Events(const Clips& clips, Source& source, std::vector<const AnimationEvent*>* out)
        : clips_(clips), source_(source), length_(length_of(clips, source)), out_(out) {
        if (!out_) return;
        const Place place = place_of(source);
        const int speaker = source.animations[place.mix > 0.5f ? place.second : place.first];
        if (speaker == source.speaker) return;
        const int before = std::exchange(source.speaker, speaker);
        if (speaker < 0 || before < 0) return;
        // The new speaker may have the same event at another moment. It must not get lost when that is over already,
        // while it was still to come in the old one. `passed` keeps it from coming twice.
        for (const AnimationEvent& event : of(speaker).events) {
            if (place_in_source(speaker, event) > source.time) break;
            for (const AnimationEvent& old : of(before).events)
                if (same(event, old) && place_in_source(before, old) > source.time) report(event);
        }
    }

    // After `from`, or also at it, and up to `to`.
    void pass(float from, bool including, float to) {
        if (!out_ || source_.speaker < 0) return;
        for (const AnimationEvent& event : of(source_.speaker).events) {
            const float at = place_in_source(source_.speaker, event);
            if ((at > from || (including && at == from)) && at <= to) report(event);
        }
    }
    void begin_pass() { source_.passed.clear(); }

private:
    static bool same(const AnimationEvent& a, const AnimationEvent& b) {
        return a.number == b.number && a.name == b.name;
    }
    const ModelAnimation& of(int animation) const { return clips_.at(animation); }
    float place_in_source(int animation, const AnimationEvent& event) const {
        const float d = of(animation).duration;
        return d == length_ || !(d > 0.0f) ? event.time : event.time / d * length_;
    }
    void report(const AnimationEvent& event) {
        for (const AnimationEvent* passed : source_.passed)
            if (same(*passed, event)) return;
        source_.passed.push_back(&event);
        out_->push_back(&event);
    }

    const Clips& clips_;
    Source& source_;
    float length_;
    std::vector<const AnimationEvent*>* out_;
};

// The first moment of a new source, or of one that jumped.
void begin(const Clips& clips, Source& source, std::vector<const AnimationEvent*>* out) {
    if (source.animations.empty() || !(source.speed > 0.0f) || !std::exchange(source.at_start, false)) return;
    Events(clips, source, out).pass(source.time, true, source.time);
}

// True when it comes to its end, once. `out` gets the events, or is nullptr.
bool advance(const Clips& clips, Source& source, float dt, std::vector<const AnimationEvent*>* out) {
    if (source.animations.empty() || !(source.speed > 0.0f)) return false;
    const float length = length_of(clips, source);
    const Place place = place_of(source);
    const auto seconds = [&](std::size_t i) {
        const float d = duration(clips, source.animations[i]);
        return d > 0.0f ? d : length;
    };
    // A cycle of a mix takes as long as the mix of both lengths.
    const float cycle = lerp(seconds(place.first), seconds(place.second), place.mix);
    const float rate = cycle > 0.0f && cycle != length ? length / cycle : 1.0f;

    bool including = std::exchange(source.at_start, false);
    if (source.loop && length > 0.0f && source.time >= length) {  // it did not loop until now, or was set too far
        source.time = std::fmod(source.time, length);
        source.passed.clear();
        including = true;
    }
    Events events(clips, source, out);
    const float from = std::min(source.time, length);
    const float to = from + dt * source.speed * rate;
    if (to < length) {
        events.pass(from, including, to);
        source.time = to;
        source.ended = false;
        return false;
    }
    events.pass(from, including, length);
    if (!source.loop) {
        source.time = length;
        return !std::exchange(source.ended, true);
    }
    source.ended = false;
    source.time = 0.0f;
    if (!(length > 0.0f)) return false;
    const float rest = std::fmod(to, length);  // not a number when `to` is infinite
    if (rest > 0.0f) source.time = rest;
    const float passes = std::min(std::round((to - source.time) / length), kMaxPasses);
    for (float i = 1.0f; i < passes; i += 1.0f) {
        events.begin_pass();
        events.pass(0.0f, true, length);
    }
    events.begin_pass();
    events.pass(0.0f, true, source.time);
    return false;
}

void sample(const Clips& clips, const Source& source, const Poses& below, Poses& out, Poses& scratch, float ahead) {
    if (!source.frozen.empty()) {
        out = source.frozen;
        return;
    }
    out = below;
    if (source.animations.empty()) return;
    const float length = length_of(clips, source);
    float time = source.time;
    if (ahead > 0.0f && length > 0.0f) {
        time += ahead * source.speed;
        time = source.loop ? std::fmod(time, length) : std::min(time, length);
    }
    const auto one = [&](std::size_t i, Poses& pose) {
        const int index = source.animations[i];
        if (index < 0) return;
        const ModelAnimation& animation = clips.at(index);
        const bool same = animation.duration == length || !(length > 0.0f);
        clips.sample(index, same ? time : time / length * animation.duration, pose);
    };
    const Place place = place_of(source);
    one(place.first, out);
    if (!(place.mix > 0.0f)) return;
    scratch = below;
    one(place.second, scratch);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = lerp(out[i], scratch[i], place.mix);
}

int find_animation(const Clips& clips, const std::string& model, const std::string& name) {
    const int index = clips.find(name);
    if (index < 0) log::warn("model \"{}\" has no animation '{}'", model, name);
    return index;
}

}  // namespace

// The first one, and each following one mixed over those before it.
void mix_sources(const Clips& clips, std::span<const Source> sources, const Poses& below, Poses& out, float ahead) {
    Poses next, scratch;
    sample(clips, sources[0], below, out, scratch, ahead);
    for (const Source& source : sources.subspan(1)) {
        const float weight = source.weight();
        if (!(weight > 0.0f)) continue;
        sample(clips, source, below, next, scratch, ahead);
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = lerp(out[i], next[i], weight);
    }
}

// --- Layer ---

Source Layer::make_source(const Clips& clips, const std::string& model_name, const Wanted& wanted) const {
    Source source;
    if (!wanted.name.empty()) {
        source.animations.push_back(find_animation(clips, model_name, wanted.name));
        for (const std::string& name : wanted.more)
            source.animations.push_back(find_animation(clips, model_name, name));
    }
    source.blend = wanted.blend;
    source.speed = wanted.speed;
    source.loop = wanted.loop;
    return source;
}

void Layer::begin(const Clips& clips, const std::string& model_name, const Wanted& wanted, bool was_bound) {
    const bool same = name == wanted.name;
    const bool ended = same && !sources.empty() && sources.back().ended;
    if (was_bound && !same) wanted.time = 0.0f;
    name = wanted.name;
    more = wanted.more;
    sources.clear();
    sources.push_back(make_source(clips, model_name, wanted));
    sources.back().time = wanted.time >= 0.0f ? wanted.time : 0.0f;
    sources.back().ended = ended;
    sources.back().at_start = !(was_bound && same);  // a reload does not begin a new pass
}

bool Layer::change(const Clips& clips, const std::string& model_name, const Wanted& wanted, const Poses& below,
                   float seconds) {
    const bool again = std::exchange(restart, false);
    if (!again && name == wanted.name && more == wanted.more) return false;
    Source source = make_source(clips, model_name, wanted);
    if (again || name != wanted.name) {
        wanted.time = 0.0f;
    } else {  // only the list has changed: go on at the same place, in the same pass
        const Source& old = sources.back();
        source.time = old.time;
        source.ended = old.ended;
        source.at_start = old.at_start;
        source.speaker = old.speaker;
        source.passed = old.passed;
    }
    source.fade_seconds = seconds;
    name = wanted.name;
    more = wanted.more;
    if (!(seconds > 0.0f)) {
        sources.clear();
    } else if (sources.size() >= kMaxSources) {
        Source frozen;
        mix_sources(clips, std::span(sources).first(2), below, frozen.frozen);
        sources.erase(sources.begin());
        sources.front() = std::move(frozen);
    }
    sources.push_back(std::move(source));
    return true;
}

bool Layer::advance(const Clips& clips, const Wanted& wanted, bool playing, float dt, bool is_new,
                    std::vector<const AnimationEvent*>& events) {
    Source& last = sources.back();
    last.blend = wanted.blend;
    last.speed = playing ? wanted.speed : 0.0f;
    last.loop = wanted.loop;
    if (wanted.time != last.time) {  // the game jumped to another place
        last.time = wanted.time >= 0.0f ? wanted.time : 0.0f;
        last.at_start = true;
        last.passed.clear();
    }
    for (std::size_t i = 0; i + 1 < sources.size(); ++i) {
        maze::motion::advance(clips, sources[i], dt, nullptr);
        sources[i].fade += dt;
    }
    bool ended = false;
    if (is_new) {
        maze::motion::begin(clips, last, &events);
    } else {
        ended = maze::motion::advance(clips, last, dt, &events);
        last.fade += dt;
    }
    wanted.time = last.time;
    // What is covered completely is not needed any more.
    for (std::size_t i = sources.size(); i-- > 1;) {
        if (sources[i].weight() < 1.0f) continue;
        sources.erase(sources.begin(), sources.begin() + static_cast<std::ptrdiff_t>(i));
        break;
    }
    return ended;
}

float Layer::seconds_left(const Clips& clips) const {
    const Source& last = sources.back();
    if (last.loop || last.animations.empty()) return std::numeric_limits<float>::infinity();
    const float speed = last.speed > 0.0f ? last.speed : 1.0f;
    return (length_of(clips, last) - last.time) / speed;
}

// --- Clips ---

int Clips::find(std::string_view name) const {
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i]->name == name) return static_cast<int>(i);
    return -1;
}

std::shared_ptr<const Clips> Clips::make(std::shared_ptr<const ModelData> model,
                                         std::vector<std::shared_ptr<const ModelData>> from) {
    auto clips = std::make_shared<Clips>();
    clips->model = model;
    clips->from = std::move(from);
    for (const ModelAnimation& animation : model->animations)
        clips->list.push_back(&animation);
    clips->borrowed_.resize(clips->list.size());

    const Poses own_rest = rest_pose(*model);
    Poses own_places, places;
    places_of(*model, own_rest, own_places);
    const auto same = [](Vec3 a, Vec3 b) { return length(a - b) < 1e-5f; };
    for (const std::shared_ptr<const ModelData>& other : clips->from) {
        const Poses rest = rest_pose(*other);
        places_of(*other, rest, places);
        // The first joint above the ground, usually the hips, tells how much larger or smaller the model is.
        Library library;
        library.joints.resize(rest.size());
        float size = 0.0f;
        for (std::size_t i = 0; i < rest.size(); ++i) {
            Joint& joint = library.joints[i];
            joint.node = other->nodes[i].name.empty() ? -1 : model->find_node(other->nodes[i].name);
            if (joint.node < 0) continue;
            const Pose& own = own_rest[static_cast<std::size_t>(joint.node)];
            joint.turns = std::abs(dot(own.rotation, rest[i].rotation)) < 0.999999f;
            joint.turn = own.rotation * conjugate(rest[i].rotation);
            joint.from = rest[i].position;
            joint.to = own.position;
            if (size > 0.0f || !(places[i].position.y > 0.01f)) continue;
            size = own_places[static_cast<std::size_t>(joint.node)].position.y / places[i].position.y;
        }
        library.size = size > 0.0f ? size : 1.0f;
        for (const ModelAnimation& animation : other->animations) {
            if (clips->find(animation.name) >= 0) continue;  // an earlier one has this name
            Borrowed borrowed;
            borrowed.library = static_cast<int>(clips->libraries_.size());
            for (std::size_t c = 0; c < std::min<std::size_t>(animation.channels.size(), 65535); ++c) {
                const AnimationChannel& channel = animation.channels[c];
                const auto i = static_cast<std::size_t>(channel.node);
                if (i >= library.joints.size() || library.joints[i].node < 0) continue;
                // Many files have a place and a size for each joint, although only the hips move.
                bool moves = channel.path == ChannelPath::Rotation && !channel.values.empty();
                const bool cubic = channel.interpolation == Interpolation::Cubic;
                const Vec3 still = channel.path == ChannelPath::Position
                                       ? rest[i].position
                                       : own_rest[static_cast<std::size_t>(library.joints[i].node)].scale;
                for (std::size_t k = 0; k < channel.values.size() && !moves; ++k)
                    moves = !same(channel.values[k].xyz(), cubic && k % 3 != 1 ? Vec3{} : still);
                if (moves) borrowed.channels.push_back(static_cast<std::uint16_t>(c));
            }
            clips->list.push_back(&animation);
            clips->borrowed_.push_back(std::move(borrowed));
        }
        clips->libraries_.push_back(std::move(library));
    }
    return clips;
}

void Clips::sample(int i, float time, std::span<Pose> pose, const std::vector<bool>* only) const {
    const ModelAnimation& animation = at(i);
    const Borrowed& borrowed = borrowed_[static_cast<std::size_t>(i)];
    const auto wanted = [&](std::size_t node) { return node < pose.size() && (!only || (*only)[node]); };
    if (borrowed.library < 0) {
        for (const AnimationChannel& channel : animation.channels)
            if (const auto node = static_cast<std::size_t>(channel.node); wanted(node))
                sample_channel(channel, time, pose[node]);
        return;
    }
    const Library& library = libraries_[static_cast<std::size_t>(borrowed.library)];
    Pose one;
    for (const std::uint16_t c : borrowed.channels) {
        const AnimationChannel& channel = animation.channels[c];
        const Joint& joint = library.joints[static_cast<std::size_t>(channel.node)];
        if (!wanted(static_cast<std::size_t>(joint.node))) continue;
        Pose& to = pose[static_cast<std::size_t>(joint.node)];
        sample_channel(channel, time, one);
        switch (channel.path) {
        case ChannelPath::Rotation:
            to.rotation = joint.turns ? normalize(joint.turn * one.rotation) : one.rotation;
            break;
        case ChannelPath::Position: to.position = (one.position - joint.from) * library.size + joint.to; break;
        case ChannelPath::Scale: to.scale = one.scale; break;
        }
    }
}

// --- Inertia ---

namespace {

// The vector part of a rotation: half of the axis times the angle when the angle is small.
Vec3 small(Quat q) { return q.w < 0.0f ? Vec3{-q.x, -q.y, -q.z} : Vec3{q.x, q.y, q.z}; }
Quat large(Vec3 v) {
    const float n = dot(v, v);
    if (n > 0.999f) v = v * std::sqrt(0.999f / n);
    return {v.x, v.y, v.z, std::sqrt(1.0f - std::min(n, 0.999f))};
}

constexpr float kHurry = 0.2f;  // so much more for each change that interrupts another one
constexpr float kPull = 4.0f;  // at most, for the time of one change
// The old speed carries a joint on by almost a quarter of these. A faster one is slowed down in a shorter time, so that
// it goes no further, and still without a jump of the speed.
constexpr float kFastTurn = 0.6f;  // as in Rest: up to 16 degrees
constexpr float kFastWay = 0.4f;  // metres

}  // namespace

void Inertia::step(Poses& pose, bool cut, const Poses* soon, float seconds, float dt) {
    if (last_.size() != pose.size()) clear();
    if (cut && known_ > 0 && dt > 0.0f && seconds > 0.0f) {
        // Every change begins with the speed of the old movement. If changes interrupt each other all the time, that
        // speed never gets smaller, and the body is carried away. So the more of them there are, the more what is left
        // is pulled to the new pose, as by a spring without swinging. A single change is not touched.
        hurry_ = active_ ? std::min((hurry_ + kHurry) * (1.0f - time_), 1.0f) : 0.0f;
        const float pull = kPull * hurry_ / seconds * dt, left = decay(pull);
        rest_.resize(pose.size());
        seconds_ = seconds;
        time_ = 0.0f;
        active_ = true;
        for (std::size_t i = 0; i < pose.size(); ++i) {
            const Pose& last = last_[i];
            // How it would have gone on, compared with the new one.
            const Quat turned = known_ > 1 ? last.rotation * conjugate(before_[i].rotation) : Quat{};
            const Vec3 went = known_ > 1 ? last.position - before_[i].position : Vec3{};
            const Quat turns = soon ? (*soon)[i].rotation * conjugate(pose[i].rotation) : Quat{};
            const Vec3 goes = soon ? (*soon)[i].position - pose[i].position : Vec3{};
            Rest& rest = rest_[i];
            rest.turn = small(turned * last.rotation * conjugate(pose[i].rotation));
            rest.turn_speed = (small(turned) - small(turns)) * (seconds / dt);
            rest.way = last.position + went - pose[i].position;
            rest.way_speed = (went - goes) * (seconds / dt);
            if (pull > 0.0f) {
                const auto pulled = [&](Vec3& off, Vec3& speed) {
                    const Vec3 fast = speed * (dt / seconds);  // in one step
                    const Vec3 push = fast + (off - fast) * pull;
                    off = (off + (off - fast) * pull) * left;
                    speed = (fast - push * pull) * left * (seconds / dt);
                };
                pulled(rest.turn, rest.turn_speed);
                pulled(rest.way, rest.way_speed);
            }
            rest.turn_sooner = std::max(length(rest.turn_speed) / kFastTurn, 1.0f);
            rest.way_sooner = std::max(length(rest.way_speed) / kFastWay, 1.0f);
        }
    } else if (active_) {
        time_ += dt / seconds_;
        active_ = time_ < 1.0f;
    }
    if (active_) {
        // The curves with the smallest jerk: from 1 to 0 without speed at both ends, and from 0 to 0 with speed 1 at the
        // start. Both end without acceleration.
        const float t = time_;
        const float way = 1.0f + t * t * t * (-10.0f + t * (15.0f - 6.0f * t));
        const auto speed = [t](float sooner) {
            const float u = t * sooner;
            return u < 1.0f ? (u + u * u * u * (-6.0f + u * (8.0f - 3.0f * u))) / sooner : 0.0f;
        };
        for (std::size_t i = 0; i < pose.size(); ++i) {
            const Rest& rest = rest_[i];
            pose[i].rotation =
                normalize(large(rest.turn * way + rest.turn_speed * speed(rest.turn_sooner)) * pose[i].rotation);
            pose[i].position = pose[i].position + rest.way * way + rest.way_speed * speed(rest.way_sooner);
        }
    }
    std::swap(before_, last_);
    last_ = pose;
    known_ = std::min(known_ + 1, 2);
}

}  // namespace maze::motion

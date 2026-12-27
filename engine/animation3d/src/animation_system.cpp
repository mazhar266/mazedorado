#include "maze/animation3d/animation_system.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "maze/core/log.hpp"
#include "maze/ecs/hierarchy.hpp"

namespace maze {
namespace {

// More animations that change into each other at the same time are not told apart; the oldest ones stop moving.
constexpr std::size_t kMaxSources = 4;
constexpr std::size_t kEntitiesPerJob = 4;
constexpr float kMaxPasses = 100.0f;  // in one step; further ones give no events

using Poses = std::vector<Pose>;

// One animation, or several that run in step, or nothing. "Nothing" shows what lies below: the rest pose, or for an
// overlay the pose of the whole body.
struct Source {
    std::vector<int> animations;  // in the model; -1: missing, counts as nothing
    float blend = 0.0f;           // place in the list
    float time = 0.0f;            // seconds in the first one
    float speed = 1.0f;
    bool loop = true;
    bool ended = false;
    bool at_start = true;         // the moment `time` was not looked at for events yet
    int speaker = -1;             // the animation in the model whose events count, see Events
    std::vector<const AnimationEvent*> passed;  // in this pass; they belong to the model
    float fade = 0.0f;            // seconds since it began to replace the sources before it
    float fade_seconds = 0.0f;
    Poses frozen;                 // not empty: a fixed pose instead of animations

    float weight() const { return fade_seconds > 0.0f ? std::min(fade / fade_seconds, 1.0f) : 1.0f; }
};

// What the component asks for.
struct Wanted {
    const std::string& name;
    const std::vector<std::string>& more;
    float blend, speed;
    bool loop;
    float& time;
};

struct Layer {
    std::string name;
    std::vector<std::string> more;
    std::vector<Source> sources;  // the last one is what the component asks for
    bool restart = false;         // play it from the start in the next step
};

float duration(const ModelData& model, int animation) {
    return animation < 0 ? 0.0f : model.animations[static_cast<std::size_t>(animation)].duration;
}

// The time of a source counts in this length: that of the first animation, or of the longest if the first is a single
// pose.
float length_of(const ModelData& model, const Source& source) {
    if (source.animations.empty()) return 0.0f;
    float length = duration(model, source.animations[0]);
    if (length > 0.0f) return length;
    for (int animation : source.animations)
        length = std::max(length, duration(model, animation));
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
    Events(const ModelData& model, Source& source, std::vector<const AnimationEvent*>* out)
        : model_(model), source_(source), length_(length_of(model, source)), out_(out) {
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
    const ModelAnimation& of(int animation) const { return model_.animations[static_cast<std::size_t>(animation)]; }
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

    const ModelData& model_;
    Source& source_;
    float length_;
    std::vector<const AnimationEvent*>* out_;
};

// The first moment of a new source, or of one that jumped.
void begin(const ModelData& model, Source& source, std::vector<const AnimationEvent*>* out) {
    if (source.animations.empty() || !(source.speed > 0.0f) || !std::exchange(source.at_start, false)) return;
    Events(model, source, out).pass(source.time, true, source.time);
}

// True when it comes to its end, once. `out` gets the events, or is nullptr.
bool advance(const ModelData& model, Source& source, float dt, std::vector<const AnimationEvent*>* out) {
    if (source.animations.empty() || !(source.speed > 0.0f)) return false;
    const float length = length_of(model, source);
    const Place place = place_of(source);
    const auto seconds = [&](std::size_t i) {
        const float d = duration(model, source.animations[i]);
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
    Events events(model, source, out);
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

void sample(const ModelData& model, const Source& source, const Poses& below, Poses& out, Poses& scratch) {
    if (!source.frozen.empty()) {
        out = source.frozen;
        return;
    }
    out = below;
    if (source.animations.empty()) return;
    const float length = length_of(model, source);
    const auto one = [&](std::size_t i, Poses& pose) {
        const int index = source.animations[i];
        if (index < 0) return;
        const ModelAnimation& animation = model.animations[static_cast<std::size_t>(index)];
        const bool same = animation.duration == length || !(length > 0.0f);
        sample_animation(animation, same ? source.time : source.time / length * animation.duration, pose);
    };
    const Place place = place_of(source);
    one(place.first, out);
    if (!(place.mix > 0.0f)) return;
    scratch = below;
    one(place.second, scratch);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = lerp(out[i], scratch[i], place.mix);
}

// The first `count` sources, each one mixed over those before it.
void mix_sources(const ModelData& model, std::span<const Source> sources, const Poses& below, Poses& out) {
    Poses next, scratch;
    sample(model, sources[0], below, out, scratch);
    for (const Source& source : sources.subspan(1)) {
        const float weight = source.weight();
        if (!(weight > 0.0f)) continue;
        sample(model, source, below, next, scratch);
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = lerp(out[i], next[i], weight);
    }
}

int find_animation(const ModelData& model, AssetId id, const std::string& name) {
    const int index = model.find_animation(name);
    if (index < 0) log::warn("model \"{}\" has no animation '{}'", id.str(), name);
    return index;
}

struct State {
    AssetHandle<ModelData> handle;
    AssetId id;
    // The object that the numbers below belong to. A reload replaces the one in `handle`, and then everything here is
    // made again before it is used.
    std::shared_ptr<const ModelData> model;
    bool begins = false;  // made since the last step
    bool was_bound = false;
    Layer body, overlay;
    std::string overlay_node;
    std::vector<bool> overlaid;  // by node
    Poses rest, body_pose, previous, current;

    std::vector<Mat4> matrices;
    float alpha = -1.0f;  // of the matrices; -1: they are out of date

    Source make_source(const Wanted& wanted) const {
        Source source;
        if (!wanted.name.empty()) {
            source.animations.push_back(find_animation(*model, id, wanted.name));
            for (const std::string& name : wanted.more)
                source.animations.push_back(find_animation(*model, id, name));
        }
        source.blend = wanted.blend;
        source.speed = wanted.speed;
        source.loop = wanted.loop;
        return source;
    }

    // For a model that is new or was loaded again: only what the component asks for now, at its present time.
    void restart_layer(Layer& layer, const Wanted& wanted) {
        const bool same = layer.name == wanted.name;
        const bool ended = same && !layer.sources.empty() && layer.sources.back().ended;
        if (was_bound && !same) wanted.time = 0.0f;
        layer.name = wanted.name;
        layer.more = wanted.more;
        layer.sources.clear();
        layer.sources.push_back(make_source(wanted));
        layer.sources.back().time = wanted.time >= 0.0f ? wanted.time : 0.0f;
        layer.sources.back().ended = ended;
        layer.sources.back().at_start = !(was_bound && same);  // a reload does not begin a new pass
    }

    // Notices a change of the component. The new animation then replaces the old ones slowly.
    bool change_layer(Layer& layer, const Wanted& wanted, const Poses& below, float seconds) {
        const bool restart = std::exchange(layer.restart, false);
        if (!restart && layer.name == wanted.name && layer.more == wanted.more) return false;
        Source source = make_source(wanted);
        if (restart || layer.name != wanted.name) {
            wanted.time = 0.0f;
        } else {  // only the list has changed: go on at the same place, in the same pass
            const Source& old = layer.sources.back();
            source.time = old.time;
            source.ended = old.ended;
            source.at_start = old.at_start;
            source.speaker = old.speaker;
            source.passed = old.passed;
        }
        source.fade_seconds = seconds;
        layer.name = wanted.name;
        layer.more = wanted.more;
        if (!(seconds > 0.0f)) {
            layer.sources.clear();
        } else if (layer.sources.size() >= kMaxSources) {
            Source frozen;
            mix_sources(*model, std::span(layer.sources).first(2), below, frozen.frozen);
            layer.sources.erase(layer.sources.begin());
            layer.sources.front() = std::move(frozen);
        }
        layer.sources.push_back(std::move(source));
        return true;
    }

    // `is_new`: the last source began in this step and shows its first moment. True when the last one came to its end.
    bool advance_layer(Layer& layer, const Wanted& wanted, bool playing, float dt, bool is_new,
                       std::vector<const AnimationEvent*>& events) const {
        Source& last = layer.sources.back();
        last.blend = wanted.blend;
        last.speed = playing ? wanted.speed : 0.0f;
        last.loop = wanted.loop;
        if (wanted.time != last.time) {  // the game jumped to another place
            last.time = wanted.time >= 0.0f ? wanted.time : 0.0f;
            last.at_start = true;
            last.passed.clear();
        }
        for (std::size_t i = 0; i + 1 < layer.sources.size(); ++i) {
            advance(*model, layer.sources[i], dt, nullptr);
            layer.sources[i].fade += dt;
        }
        bool ended = false;
        if (is_new) {
            begin(*model, last, &events);
        } else {
            ended = advance(*model, last, dt, &events);
            last.fade += dt;
        }
        wanted.time = last.time;
        // What is covered completely is not needed any more.
        for (std::size_t i = layer.sources.size(); i-- > 1;) {
            if (layer.sources[i].weight() < 1.0f) continue;
            layer.sources.erase(layer.sources.begin(), layer.sources.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
        return ended;
    }

    void find_overlaid(const std::string& node) {
        overlay_node = node;
        overlaid.assign(model->nodes.size(), node.empty());
        if (node.empty()) return;
        const int top = model->find_node(node);
        if (top < 0) {
            log::warn("model \"{}\" has no node '{}' for the overlay", id.str(), node);
            return;
        }
        overlaid[static_cast<std::size_t>(top)] = true;
        for (std::size_t i = 0; i < overlaid.size(); ++i)  // parents come first
            if (const int parent = model->nodes[i].parent; parent >= 0 && overlaid[static_cast<std::size_t>(parent)])
                overlaid[i] = true;
    }

    void calculate(Poses& out) {
        mix_sources(*model, body.sources, rest, body_pose);
        out = body_pose;
        if (overlay.sources.size() == 1 && overlay.sources[0].animations.empty()) return;
        Poses top;
        mix_sources(*model, overlay.sources, body_pose, top);
        for (std::size_t i = 0; i < out.size(); ++i)
            if (overlaid[i]) out[i] = top[i];
    }

    // Of one node, relative to the entity.
    static Pose node_pose(const ModelData& model, const Poses& local, int node) {
        const auto at = [&](int i) { return local[static_cast<std::size_t>(i)].matrix(); };
        Mat4 matrix = at(node);
        for (int i = model.nodes[static_cast<std::size_t>(node)].parent; i >= 0;
             i = model.nodes[static_cast<std::size_t>(i)].parent)
            matrix = at(i) * matrix;
        return pose_from_matrix(matrix);
    }

    void calculate_matrices(float wanted_alpha) {
        if (alpha == wanted_alpha) return;
        Poses between(current.size());
        for (std::size_t i = 0; i < current.size(); ++i)
            between[i] = previous[i] == current[i] ? current[i] : lerp(previous[i], current[i], wanted_alpha);
        node_matrices(*model, between, matrices);
        alpha = wanted_alpha;
    }
};

const std::vector<std::string> kNoNames;
Wanted body_of(Animator& a) { return {a.animation, a.blend_with, a.blend, a.speed, a.loop, a.time}; }
Wanted overlay_of(Animator& a) { return {a.overlay, kNoNames, 0.0f, a.overlay_speed, a.overlay_loop, a.overlay_time}; }

}  // namespace

struct AnimationSystem3D::Impl {
    Registry& registry;
    AssetManager& assets;
    JobSystem& jobs;
    ModelOf model_of;
    std::unordered_map<std::uint32_t, State> states;  // by entity index
    std::vector<AnimationFinished3D> finished;
    std::vector<AnimationEvent3D> events;

    // What an entity with NodeAttachment followed in the last step.
    struct Attached {
        Entity parent;
        std::string node;
        bool found = false;
    };
    std::unordered_map<std::uint32_t, Attached> attached;  // by entity index
    Subscription removed, detached;

    Impl(Registry& r, AssetManager& a, JobSystem& j, ModelOf m)
        : registry(r), assets(a), jobs(j), model_of(std::move(m)),
          removed(r.on_remove<Animator>([this](Registry&, Entity e) { states.erase(e.index); })),
          detached(r.on_remove<NodeAttachment>([this](Registry&, Entity e) { attached.erase(e.index); })) {}

    // The state of an entity for the model as it is now, or nullptr without a loaded model.
    State* sync(Entity e, Animator& animator) {
        const AssetId id = model_of ? model_of(registry, e).model : AssetId{};
        State& state = states[e.index];
        if (id != state.id || !state.handle.id().index()) {
            state.handle = id.empty() ? AssetHandle<ModelData>() : assets.load<ModelData>(id);
            state.id = id;
        }
        std::shared_ptr<const ModelData> model = state.handle.share();
        if (!model) return nullptr;
        if (model != state.model) bind(state, animator, std::move(model));
        return &state;
    }

    // The model that an entity has now, with or without an Animator.
    AssetHandle<ModelData> model(Entity e) const {
        const AssetId id = model_of && registry.valid(e) ? model_of(registry, e).model : AssetId{};
        return id.empty() ? AssetHandle<ModelData>() : assets.load<ModelData>(id);
    }

    enum class Found { NoModel, NoNode, Yes };
    // Relative to the entity, after the last step.
    Found node_pose(Entity e, std::string_view name, Pose& pose) {
        const Found found = pose_in_model(e, name, pose);
        if (found != Found::Yes) return found;
        if (const Vec3 offset = model_of(registry, e).offset; offset != Vec3{}) pose.position = pose.position + offset;
        return found;
    }
    Found pose_in_model(Entity e, std::string_view name, Pose& pose) {
        const AssetHandle<ModelData> data = model(e);
        if (!data) return Found::NoModel;
        const int node = data->find_node(name);
        if (node < 0) return Found::NoNode;
        Animator* animator = registry.try_get<Animator>(e);
        if (const State* state = animator ? sync(e, *animator) : nullptr) {
            pose = State::node_pose(*data, state->current, node);
            return Found::Yes;
        }
        Poses rest;
        for (const ModelNode& n : data->nodes)
            rest.push_back(n.local);
        pose = State::node_pose(*data, rest, node);
        return Found::Yes;
    }

    // After the poses of a step. Only the Transform relative to the parent is set, so the order does not matter, also
    // when attached entities have attached ones of their own.
    void move_attached() {
        for (const Entity e : registry.view<NodeAttachment, Transform>().entities()) {
            const NodeAttachment& attachment = registry.get<NodeAttachment>(e);
            const Entity parent = registry.parent(e);
            if (!parent || attachment.node.empty()) {
                attached.erase(e.index);
                continue;
            }
            Pose node;
            const Found found = node_pose(parent, attachment.node, node);
            if (found == Found::NoModel) continue;  // perhaps still loading
            const auto [it, is_new] = attached.try_emplace(e.index);
            Attached& last = it->second;
            const bool changed = is_new || last.parent != parent || last.node != attachment.node;
            if (changed) last = {parent, attachment.node, false};
            if (found == Found::NoNode) {
                if (changed || last.found)
                    log::warn("NodeAttachment: the model of the parent has no node '{}'", attachment.node);
                last.found = false;
                continue;
            }
            const Pose place{node.position + rotate(node.rotation, attachment.position),
                             normalize(node.rotation * Quat::from_euler(attachment.rotation)), attachment.scale};
            Transform& transform = registry.get<Transform>(e);
            transform = to_transform(place);
            // Taken into the hand at once, without a slide from where it was before.
            if (!std::exchange(last.found, true))
                if (PreviousTransform* previous = registry.try_get<PreviousTransform>(e)) previous->value = transform;
        }
    }

    static void bind(State& state, Animator& animator, std::shared_ptr<const ModelData> model) {
        state.model = std::move(model);
        state.rest.clear();
        for (const ModelNode& node : state.model->nodes)
            state.rest.push_back(node.local);
        state.restart_layer(state.body, body_of(animator));
        state.restart_layer(state.overlay, overlay_of(animator));
        state.find_overlaid(animator.overlay_node);
        state.calculate(state.current);
        state.previous = state.current;
        state.alpha = -1.0f;
        state.begins = state.was_bound = true;
    }
};

AnimationSystem3D::AnimationSystem3D(Registry& registry, AssetManager& assets, JobSystem& jobs, ModelOf model_of)
    : impl_(std::make_unique<Impl>(registry, assets, jobs, std::move(model_of))) {}
AnimationSystem3D::~AnimationSystem3D() = default;

void AnimationSystem3D::step(float dt) {
    Impl& impl = *impl_;
    impl.finished.clear();
    impl.events.clear();
    std::vector<const AnimationEvent*> passed;
    std::vector<State*> active;
    // By index, so that events come in the same order in every run.
    for (const Entity e : impl.registry.view<Animator>().entities()) {
        Animator& animator = impl.registry.get<Animator>(e);
        State* state = impl.sync(e, animator);
        if (!state) continue;
        const bool begins = std::exchange(state->begins, false);
        const Wanted body = body_of(animator), overlay = overlay_of(animator);
        const bool new_body = state->change_layer(state->body, body, state->rest, animator.blend_seconds);
        const bool new_overlay = state->change_layer(state->overlay, overlay, state->body_pose, animator.blend_seconds);
        if (state->overlay_node != animator.overlay_node) state->find_overlaid(animator.overlay_node);
        const auto advance = [&](Layer& layer, const Wanted& wanted, bool is_new) {
            passed.clear();
            const bool ended = state->advance_layer(layer, wanted, animator.playing, dt, begins || is_new, passed);
            const int speaker = layer.sources.back().speaker;
            for (const AnimationEvent* event : passed)
                impl.events.push_back(
                    {e, state->model->animations[static_cast<std::size_t>(speaker)].name, event->name});
            if (ended) impl.finished.push_back({e, wanted.name});
        };
        advance(state->body, body, new_body);
        advance(state->overlay, overlay, new_overlay);
        active.push_back(state);
    }
    impl.jobs.parallel_for(active.size(), kEntitiesPerJob, [&active](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) {
            State& state = *active[i];
            std::swap(state.previous, state.current);
            state.calculate(state.current);
            state.alpha = -1.0f;
        }
    });
    impl.move_attached();
}

std::span<const AnimationFinished3D> AnimationSystem3D::finished() const { return impl_->finished; }

std::span<const AnimationEvent3D> AnimationSystem3D::events() const { return impl_->events; }

bool AnimationSystem3D::restart(Entity e, AnimationLayer3D layer) {
    Animator* animator = impl_->registry.try_get<Animator>(e);
    State* state = animator ? impl_->sync(e, *animator) : nullptr;
    if (!state) return false;
    const bool body = layer == AnimationLayer3D::Body;
    if (state->model->find_animation(body ? animator->animation : animator->overlay) < 0) return false;
    (body ? state->body : state->overlay).restart = true;
    return true;
}

std::optional<Pose> AnimationSystem3D::node_world_pose(Entity e, std::string_view node) const {
    Pose pose;
    if (impl_->node_pose(e, node, pose) != Impl::Found::Yes) return std::nullopt;
    return combine(world_pose(impl_->registry, e), pose);
}

std::optional<float> AnimationSystem3D::animation_length(Entity e, std::string_view animation) const {
    const AssetHandle<ModelData> model = impl_->model(e);
    const int index = model ? model->find_animation(animation) : -1;
    if (index < 0) return std::nullopt;
    return model->animations[static_cast<std::size_t>(index)].duration;
}

std::vector<std::string> AnimationSystem3D::animation_names(Entity e) const {
    std::vector<std::string> names;
    if (const AssetHandle<ModelData> model = impl_->model(e))
        for (const ModelAnimation& animation : model->animations)
            names.push_back(animation.name);
    return names;
}

std::span<const Mat4> AnimationSystem3D::node_matrices(Entity e, float alpha) const {
    Animator* animator = impl_->registry.try_get<Animator>(e);
    State* state = animator ? impl_->sync(e, *animator) : nullptr;
    if (!state) return {};
    state->calculate_matrices(alpha);
    return state->matrices;
}

void AnimationSystem3D::prepare_matrices(float alpha) {
    std::vector<State*> active;
    for (const Entity e : impl_->registry.view<Animator>().entities())
        if (State* state = impl_->sync(e, impl_->registry.get<Animator>(e))) active.push_back(state);
    impl_->jobs.parallel_for(active.size(), kEntitiesPerJob, [&active, alpha](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i)
            active[i]->calculate_matrices(alpha);
    });
}

}  // namespace maze

#include "maze/animation3d/animation_system.hpp"

#include <algorithm>
#include <unordered_map>

#include "body.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/hierarchy.hpp"

namespace maze {

using motion::Body;
using motion::Clips;
using motion::Layer;
using motion::Poses;
using motion::Wanted;

namespace {

constexpr std::size_t kEntitiesPerJob = 2;
// Up to which distance from the camera, in metres, and for how many of the nearest bodies.
constexpr float kFaceDistance = 14.0f, kSpringDistance = 25.0f, kFootDistance = 35.0f, kPoseDistance = 70.0f;
constexpr std::size_t kFaces = 10, kSpringBodies = 16, kFootBodies = 24;

}  // namespace

struct AnimationSystem3D::Impl {
    Registry& registry;
    AssetManager& assets;
    JobSystem& jobs;
    ModelOf model_of;
    std::unordered_map<std::uint32_t, Body> bodies;  // by entity index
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
    AnimationSurroundings surroundings;
    std::unordered_map<std::string, Entity> names;  // found in this step
    std::vector<std::weak_ptr<const Clips>> all_clips;
    motion::Measurements measurements;
    std::vector<std::pair<float, std::size_t>> order;  // distance and place in the list of the step
    std::uint64_t steps = 0;

    Impl(Registry& r, AssetManager& a, JobSystem& j, ModelOf m)
        : registry(r), assets(a), jobs(j), model_of(std::move(m)),
          removed(r.on_remove<Animator>([this](Registry&, Entity e) { bodies.erase(e.index); })),
          detached(r.on_remove<NodeAttachment>([this](Registry&, Entity e) { attached.erase(e.index); })) {}

    // The body of an entity for the models as they are now, or nullptr while one of them is not loaded.
    Body* sync(Entity e, Animator& animator) {
        const AssetId id = model_of ? model_of(registry, e).model : AssetId{};
        Body& body = bodies[e.index];
        if (id != body.id || !body.handle.id().index()) {
            body.handle = id.empty() ? AssetHandle<ModelData>() : assets.load<ModelData>(id);
            body.id = id;
        }
        const std::vector<AssetId>& from = animator.animations_from;
        const bool same = std::equal(from.begin(), from.end(), body.library.begin(), body.library.end(),
                                     [](AssetId a, const AssetHandle<ModelData>& b) { return a == b.id(); });
        if (!same) {
            body.library.clear();
            for (const AssetId other : from)
                body.library.push_back(other.empty() ? AssetHandle<ModelData>() : assets.load<ModelData>(other));
        }
        std::shared_ptr<const ModelData> model = body.handle.share();
        if (!model) return nullptr;
        bool changed = !same || model != body.model;
        std::size_t place = 0;
        for (const AssetHandle<ModelData>& other : body.library) {
            const std::shared_ptr<const ModelData> data = other.share();
            if (!data) {
                if (other.state() == AssetState::Loading) return nullptr;
                continue;  // the asset manager has logged why
            }
            changed = changed || !body.clips || place >= body.clips->from.size() || body.clips->from[place] != data;
            ++place;
        }
        if (changed) {
            std::vector<std::shared_ptr<const ModelData>> library;
            for (const AssetHandle<ModelData>& other : body.library)
                if (std::shared_ptr<const ModelData> data = other.share()) library.push_back(std::move(data));
            std::shared_ptr<const Clips> clips = clips_of(model, std::move(library));
            body.bind(animator, std::move(model), std::move(clips));
        }
        return &body;
    }

    // Entities with the same models share them.
    std::shared_ptr<const Clips> clips_of(const std::shared_ptr<const ModelData>& model,
                                          std::vector<std::shared_ptr<const ModelData>> library) {
        std::erase_if(all_clips, [](const std::weak_ptr<const Clips>& c) { return c.expired(); });
        for (const std::weak_ptr<const Clips>& known : all_clips)
            if (std::shared_ptr<const Clips> clips = known.lock(); clips->model == model && clips->from == library)
                return clips;
        measurements.forget_unused();
        std::shared_ptr<const Clips> clips = Clips::make(model, std::move(library));
        all_clips.push_back(clips);
        return clips;
    }

    // Everything that an entity can play, or nullptr.
    std::shared_ptr<const Clips> clips_of(Entity e) {
        if (Animator* animator = registry.try_get<Animator>(e)) {
            const Body* body = sync(e, *animator);
            return body ? body->clips : nullptr;
        }
        const AssetHandle<ModelData> data = model(e);
        return data ? clips_of(data.share(), {}) : nullptr;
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
        if (const Body* body = animator ? sync(e, *animator) : nullptr) {
            pose = Body::node_pose(*data, body->current, node);
            return Found::Yes;
        }
        Poses rest;
        for (const ModelNode& n : data->nodes)
            rest.push_back(n.local);
        pose = Body::node_pose(*data, rest, node);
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

    // An entity that a component names: something that belongs to `self` first, otherwise the first one with the name.
    Entity find_target(Entity self, const std::string& name) {
        std::vector<Entity> below = registry.children(self);
        for (std::size_t i = 0; i < below.size(); ++i) {  // grows while it is walked
            if (const Name* n = registry.try_get<Name>(below[i]); n && n->value == name) return below[i];
            const std::vector<Entity>& more = registry.children(below[i]);
            below.insert(below.end(), more.begin(), more.end());
        }
        const auto [it, is_new] = names.try_emplace(name);
        if (is_new)
            registry.view<Name>().each([&](Entity e, const Name& n) {
                if (n.value == name && (!it->second || e.index < it->second.index)) it->second = e;
            });
        return it->second;
    }

    // Where a hand has to be. What the entity itself holds is only moved after this, so its place comes from the node
    // that it is attached to.
    std::optional<motion::Hands::Goal> goal_of(Entity self, const Body& body, const HeldHand& hand) {
        motion::Hands::Goal goal;
        goal.local = {hand.position, Quat::from_euler(hand.rotation), {1, 1, 1}};
        if (!(hand.weight > 0.0f)) return std::nullopt;
        if (hand.world) {
            goal.in_world = true;
            return goal;
        }
        const bool own = !hand.entity && hand.target.empty();
        const Entity target = hand.entity ? hand.entity : own ? self : find_target(self, hand.target);
        if (!registry.valid(target)) return std::nullopt;
        if (target == self) {
            if (!hand.node.empty() && (goal.node = body.model->find_node(hand.node)) < 0) return std::nullopt;
            return goal;
        }
        if (!hand.node.empty()) {
            Pose node;
            if (node_pose(target, hand.node, node) != Found::Yes) return std::nullopt;
            goal.local = combine(node, goal.local);
        }
        for (Entity e = target; e; e = registry.parent(e)) {
            if (e == self) return goal;
            const NodeAttachment* held = registry.try_get<NodeAttachment>(e);
            if (held && registry.parent(e) == self && (goal.node = body.model->find_node(held->node)) >= 0) {
                goal.local = combine(Pose{held->position, Quat::from_euler(held->rotation), held->scale}, goal.local);
                return goal;
            }
            if (const Transform* t = registry.try_get<Transform>(e)) goal.local = combine(to_pose(*t), goal.local);
        }
        goal.in_world = true;
        return goal;
    }

    std::optional<Vec3> goal_of(Entity self, const LookAt& look) {
        if (!(look.weight > 0.0f)) return std::nullopt;
        if (!look.entity && look.target.empty()) return look.position;
        const Entity target = look.entity ? look.entity : find_target(self, look.target);
        if (!registry.valid(target)) return std::nullopt;
        Pose node;
        if (!look.node.empty() && node_pose(target, look.node, node) != Found::Yes) return std::nullopt;
        return combine(world_pose(registry, target), Pose{node.position + look.position, {}, {1, 1, 1}}).position;
    }

    void walk(Entity e, Body& body, float dt, bool new_model) {
        const Locomotion* settings = registry.try_get<Locomotion>(e);
        if (!settings) return body.walker.reset();
        const bool is_new = !body.walker;
        if (is_new) body.walker = std::make_unique<motion::Walker>();
        body.walker->plan(*settings, body.clips, body.id.str(), measurements, is_new || new_model);
        const Pose world = world_pose(registry, e);
        const Vec3 way = is_new || !(dt > 0.0f) ? Vec3{} : (world.position - body.last_position) / dt;
        body.last_position = world.position;
        std::optional<Vec3> velocity;
        if (settings->given)
            velocity = settings->velocity;
        else if (surroundings.velocity)
            velocity = surroundings.velocity(e);
        // Nobody runs at 30 metres per second: it was put somewhere else.
        if (!velocity) velocity = length(way) < 30.0f ? way : Vec3{};
        const float size = std::abs(world.scale.y);
        const Vec3 forward = rotate(world.rotation, {0, 0, -1});
        const float first = static_cast<float>(e.index % 16) * 0.37f;
        body.walker->advance({size > 0.0f ? *velocity / size : Vec3{}, motion::angles_of(forward).yaw, dt, first,
                              body.feet != nullptr, body.feet ? body.feet->gradient() : 0.0f});
        const bool shown = body.base.sources.back().animations.empty();
        body.stride.step(shown ? body.walker->stride() : 1.0f, 0.2f, dt);
        if (!shown) return;
        for (const motion::Walker::Step& step : body.walker->steps())
            events.push_back({e, *step.animation, step.left ? "step_left" : "step_right"});
    }

    void layers(Entity e, Body& body, bool inertial, float dt, bool new_model) {
        AnimationLayers* settings = registry.try_get<AnimationLayers>(e);
        if (!settings) return body.layers.reset();
        const bool is_new = !body.layers;
        if (is_new) body.layers = std::make_unique<motion::LayerStack>();
        body.layers->cut = false;
        body.layers->advance(*settings, *body.clips, body.id.str(), body.rest, inertial, dt, is_new || new_model);
        body.cut = body.cut || body.layers->cut;
        for (const motion::LayerStack::Passed& passed : body.layers->passed()) {
            if (passed.event)
                events.push_back({e, *passed.animation, *passed.event});
            else
                finished.push_back({e, *passed.animation});
        }
    }

    // Faces, springs and feet cost most and are seen only close to the camera. By distance, and at most for so many
    // bodies: the nearest ones.
    void choose_details(const std::vector<Body*>& active) {
        ++steps;
        const std::optional<Vec3> eye = surroundings.viewer ? surroundings.viewer() : std::nullopt;
        order.clear();
        for (std::size_t i = 0; i < active.size(); ++i) {
            Body& body = *active[i];
            body.detail = {};
            if (!eye || !(body.has_parts() || body.walker) || !(body.detail_scale > 0.0f)) continue;
            const Vec3 at = body.has_parts() ? body.place.world.position : body.last_position;
            order.push_back({length(at - *eye) / body.detail_scale, i});
        }
        std::sort(order.begin(), order.end());
        for (std::size_t rank = 0; rank < order.size(); ++rank) {
            const auto [distance, i] = order[rank];
            Body::Detail& detail = active[i]->detail;
            detail.face = distance < kFaceDistance && rank < kFaces;
            detail.springs = distance < kSpringDistance && rank < kSpringBodies;
            detail.feet = distance < kFootDistance && rank < kFootBodies;
            // Not all of them in the same step.
            detail.pose = distance < kPoseDistance || active[i]->first_step || (steps + i) % 3 == 0;
        }
    }

    // Everything that the parts of an entity need from the registry.
    void prepare_parts(Entity e, Body& body, float dt, bool new_model) {
        const auto plan = [&]<class Component, class Part>(std::unique_ptr<Part>& part, const Component* settings) {
            if (!settings) return part.reset();
            const bool is_new = !part;
            if (is_new) part = std::make_unique<Part>();
            part->plan(*settings, *body.model, body.id.str(), is_new || new_model);
        };
        plan(body.feet, registry.try_get<FootIK>(e));
        plan(body.aim, registry.try_get<Aim>(e));
        plan(body.look, registry.try_get<LookAt>(e));
        plan(body.hands, registry.try_get<HandIK>(e));
        plan(body.springs, registry.try_get<SpringBones>(e));
        if (Face* face = registry.try_get<Face>(e)) {
            const bool is_new = !body.face;
            if (is_new) body.face = std::make_unique<motion::FacePart>();
            body.face->plan(*face, *body.model, *body.clips, body.id.str(), e.index, is_new || new_model);
            body.face->blink_now = std::exchange(face->blink_now, false);
            // The mouth is a little ahead of the sound, as with people.
            body.voice = face->voice != 0 && surroundings.voice ? surroundings.voice(face->voice, 0.04f) : std::nullopt;
            if (!body.voice) face->voice = 0;  // it has ended
        } else {
            body.face.reset();
        }
        if (body.has_parts()) find_place(e, body, dt);
    }
    void find_place(Entity e, Body& body, float dt) {
        body.offset = model_of(registry, e).offset;
        body.place = {combine(world_pose(registry, e), Pose{body.offset, {}, {1, 1, 1}}), dt, e, &surroundings};
        // A script can have removed the components since the step.
        if (const FootIK* feet = registry.try_get<FootIK>(e); feet && body.feet) {
            const std::optional<bool> stands = surroundings.on_ground ? surroundings.on_ground(e) : std::nullopt;
            body.on_ground = feet->on_ground && stands.value_or(true);
        }
        if (const LookAt* look = registry.try_get<LookAt>(e); look && body.look) body.look->goal = goal_of(e, *look);
        if (const HandIK* held = registry.try_get<HandIK>(e); held && body.hands) {
            const std::vector<HeldHand>& hands = held->hands;
            body.hands->goals.resize(hands.size());
            for (std::size_t i = 0; i < hands.size(); ++i)
                body.hands->goals[i] = goal_of(e, body, hands[i]);
        }
    }
};

AnimationSystem3D::AnimationSystem3D(Registry& registry, AssetManager& assets, JobSystem& jobs, ModelOf model_of)
    : impl_(std::make_unique<Impl>(registry, assets, jobs, std::move(model_of))) {}
AnimationSystem3D::~AnimationSystem3D() = default;

void AnimationSystem3D::step(float dt) {
    Impl& impl = *impl_;
    impl.finished.clear();
    impl.events.clear();
    impl.names.clear();
    std::vector<const AnimationEvent*> passed;
    std::vector<Body*> active;
    // By index, so that events come in the same order in every run.
    for (const Entity e : impl.registry.view<Animator>().entities()) {
        Animator& animator = impl.registry.get<Animator>(e);
        Body* body = impl.sync(e, animator);
        if (!body) continue;
        const bool begins = std::exchange(body->begins, false);
        const Wanted base = motion::base_of(animator), overlay = motion::overlay_of(animator);
        const std::string& name = body->id.str();
        const float seconds = animator.inertial ? 0.0f : animator.blend_seconds;
        const bool new_base = body->base.change(*body->clips, name, base, body->rest, seconds);
        const bool new_overlay = body->overlay.change(*body->clips, name, overlay, body->base_pose, seconds);
        body->inertial = animator.inertial;
        body->inertia_seconds = animator.blend_seconds;
        body->cut = body->cut || (animator.inertial && (new_base || new_overlay));
        body->dt += dt;
        if (body->overlay_node != animator.overlay_node) body->find_overlaid(animator.overlay_node);
        const auto advance = [&](Layer& layer, const Wanted& wanted, bool is_new) {
            passed.clear();
            const bool ended = layer.advance(*body->clips, wanted, animator.playing, dt, begins || is_new, passed);
            const int speaker = layer.sources.back().speaker;
            for (const AnimationEvent* event : passed)
                impl.events.push_back({e, body->clips->at(speaker).name, event->name});
            if (ended) impl.finished.push_back({e, wanted.name});
            return ended;
        };
        const bool ended = advance(body->base, base, new_base);
        advance(body->overlay, overlay, new_overlay);
        impl.walk(e, *body, dt, begins);
        impl.layers(e, *body, animator.inertial, dt, begins);
        if (ended && !animator.hold) animator.animation.clear();  // shows its last moment, and gives the body back
        impl.prepare_parts(e, *body, body->dt, begins);
        body->first_step = begins;
        body->detail_scale = animator.detail;
        active.push_back(body);
    }
    impl.choose_details(active);
    impl.jobs.parallel_for(active.size(), kEntitiesPerJob, [&active](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) {
            Body& body = *active[i];
            if (!body.detail.pose) {
                body.previous = body.current;
                body.alpha = -1.0f;
                continue;
            }
            body.step_pose();
            if (body.has_parts()) {
                body.animated = body.current;
                body.each_part([](auto& part) { part.remember(); });
                if (body.face)
                    body.face->think(body.dt, body.voice, body.look && body.look->shifted(), body.detail.face);
                body.solve_parts();
            }
            // Before its first step it was in the rest pose: it must not come out of that.
            if (body.first_step) body.previous = body.current;
            body.dt = 0.0f;
        }
    });
    impl.move_attached();
}

void AnimationSystem3D::set_surroundings(AnimationSurroundings surroundings) {
    impl_->surroundings = std::move(surroundings);
}

void AnimationSystem3D::finish_step() {
    Impl& impl = *impl_;
    std::vector<Body*> moved;
    for (const Entity e : impl.registry.view<Animator>().entities()) {
        const auto it = impl.bodies.find(e.index);
        if (it == impl.bodies.end() || !it->second.has_parts() || it->second.animated.empty()) continue;
        Body& body = it->second;
        if (body.model != body.handle.share()) continue;  // was loaded again meanwhile
        const Pose before = body.place.world;
        impl.find_place(e, body, body.place.dt);
        if (!(body.place.world == before) && body.detail.pose) moved.push_back(&body);
    }
    if (moved.empty()) return;
    impl.jobs.parallel_for(moved.size(), kEntitiesPerJob, [&moved](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) {
            Body& body = *moved[i];
            body.each_part([](auto& part) { part.go_back(); });
            body.current = body.animated;
            body.alpha = -1.0f;
            body.solve_parts();
        }
    });
    impl.move_attached();
}

std::span<const AnimationFinished3D> AnimationSystem3D::finished() const { return impl_->finished; }

std::span<const AnimationEvent3D> AnimationSystem3D::events() const { return impl_->events; }

bool AnimationSystem3D::restart(Entity e, AnimationLayer3D layer) {
    Animator* animator = impl_->registry.try_get<Animator>(e);
    Body* body = animator ? impl_->sync(e, *animator) : nullptr;
    if (!body) return false;
    const bool base = layer == AnimationLayer3D::Body;
    if (body->clips->find(base ? animator->animation : animator->overlay) < 0) return false;
    (base ? body->base : body->overlay).restart = true;
    return true;
}

std::optional<Pose> AnimationSystem3D::node_world_pose(Entity e, std::string_view node) const {
    Pose pose;
    if (impl_->node_pose(e, node, pose) != Impl::Found::Yes) return std::nullopt;
    return combine(world_pose(impl_->registry, e), pose);
}

bool AnimationSystem3D::has_node(Entity e, std::string_view node) const {
    const AssetHandle<ModelData> model = impl_->model(e);
    return !model || model->find_node(node) >= 0;
}

std::optional<float> AnimationSystem3D::animation_length(Entity e, std::string_view animation) const {
    const std::shared_ptr<const Clips> clips = impl_->clips_of(e);
    const int index = clips ? clips->find(animation) : -1;
    if (index < 0) return std::nullopt;
    return clips->at(index).duration;
}

std::vector<std::string> AnimationSystem3D::animation_names(Entity e) const {
    std::vector<std::string> names;
    if (const std::shared_ptr<const Clips> clips = impl_->clips_of(e))
        for (const ModelAnimation* animation : clips->list)
            names.push_back(animation->name);
    return names;
}

std::optional<AnimationSpeed3D> AnimationSystem3D::animation_speed(Entity e, std::string_view animation) const {
    const std::shared_ptr<const Clips> clips = impl_->clips_of(e);
    const int index = clips ? clips->find(animation) : -1;
    const Locomotion* walk = impl_->registry.try_get<Locomotion>(e);
    if (index < 0 || !walk || walk->feet.size() < 2) return std::nullopt;
    const std::array<int, 2> feet{clips->model->find_node(walk->feet[0]), clips->model->find_node(walk->feet[1])};
    const motion::Measured& measured = impl_->measurements.of(*clips, index, feet);
    if (!measured.walks) return std::nullopt;
    return AnimationSpeed3D{measured.speed, measured.direction};
}

std::span<const Mat4> AnimationSystem3D::node_matrices(Entity e, float alpha) const {
    Animator* animator = impl_->registry.try_get<Animator>(e);
    Body* body = animator ? impl_->sync(e, *animator) : nullptr;
    if (!body) return {};
    body->calculate_matrices(alpha);
    return body->matrices;
}

void AnimationSystem3D::prepare_matrices(float alpha) {
    std::vector<Body*> active;
    for (const Entity e : impl_->registry.view<Animator>().entities())
        if (Body* body = impl_->sync(e, impl_->registry.get<Animator>(e))) active.push_back(body);
    impl_->jobs.parallel_for(active.size(), kEntitiesPerJob, [&active, alpha](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i)
            active[i]->calculate_matrices(alpha);
    });
}

}  // namespace maze

#include <cmath>
#include <fstream>
#include <functional>
#include <map>
#include <thread>

#include "../support/glb_writer.hpp"
#include "../support/temp_dir.hpp"
#include "maze/animation3d/animation_system.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/physics3d/physics_world.hpp"

#include <doctest/doctest.h>

using namespace maze;

namespace {

bool near(Vec3 a, Vec3 b, float limit = 1e-4f) { return length(a - b) <= limit; }

// hip (0) with leg (1), chest (2) and arm (3) below the chest. Each animation moves nodes along x in a straight line.
struct Move {
    int node;
    float from, to;
};
void add_moves(GlbWriter& w, const std::string& name, float seconds, const std::vector<Move>& moves) {
    Json samplers = Json::array(), channels = Json::array();
    const std::vector<float> times = seconds > 0 ? std::vector<float>{0, seconds} : std::vector<float>{0};
    for (const Move& move : moves) {
        std::vector<float> values{move.from, 0, 0};
        if (seconds > 0) values.insert(values.end(), {move.to, 0, 0});
        channels.push_back({{"sampler", samplers.size()}, {"target", {{"node", move.node}, {"path", "translation"}}}});
        samplers.push_back({{"input", w.accessor("SCALAR", times)}, {"output", w.accessor("VEC3", values)}});
    }
    w.add("animations", {{"name", name}, {"samplers", samplers}, {"channels", channels}});
}
GlbWriter body_model() {
    GlbWriter w;
    w.json["nodes"] = {{{"name", "hip"}, {"children", {1, 2}}},
                       {{"name", "leg"}},
                       {{"name", "chest"}, {"children", {3}}},
                       {{"name", "arm"}, {"translation", {0, 1, 0}}}};
    add_moves(w, "idle", 0, {{0, 0, 0}});  // a single pose
    add_moves(w, "walk", 1, {{0, 0, 8}, {1, 0, 1}, {3, 0, 1}});
    add_moves(w, "run", 0.5f, {{0, 0, 80}, {1, 0, 1}});
    add_moves(w, "still", 1, {{0, 100, 100}});
    add_moves(w, "attack", 0.5f, {{0, -50, -50}, {3, 10, 20}});
    return w;
}

struct World {
    TempDir dir;
    JobSystem jobs;
    EventBus events;
    AssetManager assets{jobs, events};
    Registry registry;
    AssetId shown{"models/body"};  // for all entities
    Vec3 offset;
    AnimationSystem3D system{registry, assets, jobs,
                             [this](const Registry&, Entity) { return AnimationSystem3D::ShownModel(shown, offset); }};
    Entity e = registry.create();

    explicit World(unsigned threads = 2) : jobs(threads) {
        register_model_assets(assets);
        write(body_model());
        dir.write("assets.json", R"({"version": 1, "assets": [
            {"id": "models/body", "type": "model", "path": "body.glb"},
            {"id": "models/events", "type": "model", "path": "body.glb", "options": {"events": {
                "walk": [{"time": 0.75, "name": "step"}, {"time": 0.25, "name": "step"}, {"time": 0, "name": "start"},
                         {"time": 1, "name": "end"}],
                "run": [{"time": 0.15, "name": "step"}, {"time": 0.35, "name": "step"}],
                "attack": [{"time": 0.2, "name": "hit"}],
                "idle": [{"time": 0, "name": "pose"}]}}},
            {"id": "models/other", "type": "model", "path": "other.glb"}]})");
        REQUIRE(assets.open_manifest(dir.path(), "assets.json").ok());
        assets.preload(shown);
        assets.wait_all();
    }
    void write(const GlbWriter& w, const char* name = "body.glb") const {
        const Bytes data = w.glb();
        std::ofstream(dir / name, std::ios::binary)
            .write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    Animator& play(const std::string& animation, bool loop = true) {
        Animator animator;
        animator.animation = animation;
        animator.loop = loop;
        return registry.add(e, animator);
    }
    Animator& animator() { return registry.get<Animator>(e); }
    void step(int count = 1, float dt = 0.125f) {
        for (int i = 0; i < count; ++i)
            system.step(dt);
    }
    float x(int node, float alpha = 1) {
        const std::span<const Mat4> matrices = system.node_matrices(e, alpha);
        REQUIRE(matrices.size() == 4);
        return matrices[static_cast<std::size_t>(node)].at(0, 3);
    }
};

struct EventWorld : World {
    EventWorld() {
        shown = AssetId("models/events");
        assets.preload(shown);
        assets.wait_all();
    }
    std::string last() const {
        std::string text;
        for (const AnimationEvent3D& event : system.events())
            text += (text.empty() ? "" : " ") + event.animation + ":" + event.name;
        return text;
    }
    // Events of many steps by name.
    std::map<std::string, int> count(int steps, float dt, const std::function<void(int)>& change = nullptr) {
        std::map<std::string, int> all;
        for (int i = 0; i < steps; ++i) {
            if (change) change(i);
            step(1, dt);
            for (const AnimationEvent3D& event : system.events())
                ++all[event.name];
        }
        return all;
    }
};

AnimationChannel channel(Interpolation interpolation, ChannelPath path, std::vector<Vec4> values) {
    return {0, path, interpolation, {1, 3}, std::move(values)};
}
Pose sample(const AnimationChannel& c, float time) {
    std::vector<Pose> pose(1);
    sample_animation({"a", 3, {c}, {}}, time, pose);
    return pose[0];
}

}  // namespace

TEST_CASE("interpolation between keys") {
    const AnimationChannel step = channel(Interpolation::Step, ChannelPath::Position, {{1, 0, 0, 0}, {2, 0, 0, 0}});
    CHECK(sample(step, 0).position.x == 1);
    CHECK(sample(step, 2.9f).position.x == 1);
    CHECK(sample(step, 3).position.x == 2);

    const AnimationChannel line = channel(Interpolation::Linear, ChannelPath::Scale, {{1, 0, 0, 0}, {2, 4, 0, 0}});
    CHECK(sample(line, 1.5f).scale == Vec3{1.25f, 1, 0});
    CHECK(sample(line, 9).scale == Vec3{2, 4, 0});
    CHECK(sample(line, -1).scale == Vec3{1, 0, 0});

    // Hermite curve with a slope of 1 per second at the start and 0 at the end.
    const AnimationChannel curve =
        channel(Interpolation::Cubic, ChannelPath::Position,
                {{9, 9, 9, 0}, {0, 0, 0, 0}, {1, 0, 0, 0}, {0, 0, 0, 0}, {4, 0, 0, 0}, {9, 9, 9, 0}});
    CHECK(sample(curve, 1).position == Vec3{});
    CHECK(sample(curve, 2).position.x == doctest::Approx(2.25));
    CHECK(sample(curve, 3).position == Vec3{4, 0, 0});
    CHECK((sample(curve, 1.01f).position.x) == doctest::Approx(0.01).epsilon(0.05));

    // From 170 to -170 degrees about y: 20 degrees, not 340. The same with the other sign of the quaternion.
    const Quat a = Quat::from_euler({0, 170, 0}), b = Quat::from_euler({0, -170, 0});
    for (const float sign : {1.0f, -1.0f}) {
        const AnimationChannel turn = channel(Interpolation::Linear, ChannelPath::Rotation,
                                              {{a.x, a.y, a.z, a.w}, {b.x * sign, b.y * sign, b.z * sign, b.w * sign}});
        CHECK(near(rotate(sample(turn, 2).rotation, {0, 0, 1}), {0, 0, -1}));
    }
    // A cubic rotation has length 1 between the keys too.
    const AnimationChannel swing =
        channel(Interpolation::Cubic, ChannelPath::Rotation, {{}, {0, 0, 0, 1}, {}, {}, {0, 1, 0, 0}, {}});
    const Quat q = sample(swing, 2).rotation;
    CHECK(dot(q, q) == doctest::Approx(1));

    // Two keys at the same time, and nodes that the pose does not have.
    AnimationChannel jump = line;
    jump.times = {2, 2};
    CHECK(sample(jump, 2).scale == Vec3{2, 4, 0});
    jump.node = 5;
    CHECK(sample(jump, 2) == Pose{});
}

TEST_CASE_FIXTURE(World, "an animation loops, and one without loop reports its end once") {
    play("walk");
    CHECK(x(0) == 0);  // also before the first step
    step();
    CHECK(x(0) == 0);  // the first step shows the first moment
    step(3);
    CHECK(x(0) == 3);
    CHECK(x(3) == doctest::Approx(3.375));  // below the hip
    CHECK(animator().time == 0.375f);
    CHECK(x(0, 0.5f) == 2.5f);  // between the last two steps
    CHECK(x(0, 0) == 2);
    step(5);
    CHECK(x(0) == 0);  // after one second again from the start
    CHECK(system.finished().empty());

    animator().loop = false;
    animator().speed = 2;
    step(3);
    CHECK(system.finished().empty());
    step();
    REQUIRE(system.finished().size() == 1);
    CHECK(system.finished()[0] == AnimationFinished3D{e, "walk"});
    CHECK(x(0) == 8);
    step();
    CHECK(system.finished().empty());
    CHECK(x(0) == 8);

    animator().time = 0;  // once more
    step(4);
    CHECK(system.finished().size() == 1);
    animator().playing = false;
    animator().time = 0.25f;
    step(3);
    CHECK(x(0) == 2);
}

TEST_CASE_FIXTURE(World, "a single pose without loop ends in the second step") {
    play("idle", false);
    step();
    CHECK(system.finished().empty());
    step();
    CHECK(system.finished().size() == 1);
    step();
    CHECK(system.finished().empty());
}

TEST_CASE_FIXTURE(World, "a new animation replaces the old one slowly") {
    play("walk").blend_seconds = 0.5f;
    step(3);
    CHECK(x(0) == 2);
    animator().animation = "still";
    step();
    CHECK(x(0) == 3);  // the old one goes on
    step();
    CHECK(x(0) == doctest::Approx(4 * 0.75 + 100 * 0.25));
    step(3);
    CHECK(x(0) == 100);
    CHECK(animator().time == 0.5f);

    animator().blend_seconds = 0;
    animator().animation = "walk";
    step();
    CHECK(x(0) == 0);
    animator().animation = "";  // rest pose
    step();
    CHECK(x(0) == 0);
    CHECK(near(system.node_matrices(e, 1)[3].column(3).xyz(), {0, 1, 0}));
}

TEST_CASE_FIXTURE(World, "changes that interrupt each other never jump") {
    play("still").blend_seconds = 0.5f;
    step();
    const char* names[] = {"walk", "still", "run", "", "attack", "walk", "idle", "still", "run", "walk"};
    float before = x(0);
    for (const char* name : names) {
        animator().animation = name;
        for (int i = 0; i < 6; ++i) {
            step(1, 1 / 64.0f);
            const float now = x(0);
            CAPTURE(name);
            CAPTURE(i);
            CHECK(std::abs(now - before) < 12);  // at most: 150 metres in half a second, and the run
            before = now;
        }
    }
    step(64, 1 / 64.0f);
    CHECK(x(0) == doctest::Approx(animator().time * 8));  // only the last one is left
}

TEST_CASE_FIXTURE(World, "a mix of animations by a number") {
    Animator& a = play("walk");
    a.blend_with = {"run"};
    a.blend = 0.5f;
    step();
    CHECK(x(0) == 0);
    step();
    // Both run through one cycle in the mean of their lengths, 0.75 seconds.
    const float cycle = 0.125f / 0.75f;
    CHECK(animator().time == doctest::Approx(cycle));
    CHECK(x(0) == doctest::Approx((8 + 80) / 2 * cycle));
    CHECK(x(1) - x(0) == doctest::Approx(cycle));  // the legs move in step

    animator().blend = 1;
    const float time = animator().time;
    step();
    CHECK(animator().time == doctest::Approx(time + 0.25));  // as fast as the run
    CHECK(x(0) == doctest::Approx(80 * animator().time));
    animator().blend = 7;  // the last one
    step();
    CHECK(x(0) == doctest::Approx(80 * animator().time));

    // Idle is a single pose here. It has no length of its own and does not stop the others.
    animator().animation = "idle";
    animator().blend_with = {"walk", "run"};
    animator().blend_seconds = 0;
    animator().blend = 0.5f;
    step(3);
    CHECK(x(0) == doctest::Approx(0.25 * 8 / 2));
    animator().blend = 1.5f;
    step();
    CHECK(x(0) > 2);
    animator().loop = false;
    step(20);
    CHECK(x(0) == 44);
}

TEST_CASE_FIXTURE(World, "an overlay for a part of the body") {
    Animator& a = play("walk");
    a.blend_seconds = 0.25f;
    a.overlay_node = "chest";
    step(2);
    CHECK(x(0) == 1);
    animator().overlay = "attack";
    step();
    CHECK(x(3) - x(0) == doctest::Approx(0.25));  // weight 0
    step();
    CHECK(x(3) - x(0) == doctest::Approx(0.5 * 0.375 + 0.5 * 12.5));
    step();
    CHECK(x(0) == 4);  // the hip is not below the chest: it goes on walking
    CHECK(x(1) - x(0) == doctest::Approx(0.5));
    CHECK(x(2) == x(0));  // the attack does not move the chest itself
    CHECK(x(3) - x(0) == doctest::Approx(15));
    CHECK(system.finished().empty());
    step(2);
    REQUIRE(system.finished().size() == 1);
    CHECK(system.finished()[0].animation == "attack");
    step(2);
    CHECK(x(3) - x(0) == doctest::Approx(20));  // the last pose stays
    animator().overlay = "";
    step(3);
    CHECK(x(3) - x(0) == doctest::Approx(animator().time));  // back to the walk
    step();
    CHECK(x(3) - x(0) == doctest::Approx(animator().time));

    animator().overlay_node = "";  // everything
    animator().overlay = "attack";
    animator().overlay_loop = true;
    step(4);
    CHECK(x(0) == -50);
    animator().overlay_node = "tail";
    step();
    CHECK(x(0) >= 0);
}

TEST_CASE_FIXTURE(World, "names that the model does not have show the rest pose, with one warning") {
    play("fly");
    const std::uint64_t before = log::recent().empty() ? 0 : log::recent().back().sequence;
    step(5);
    CHECK(x(0) == 0);
    CHECK(system.finished().empty());
    const std::vector<log::Message> messages = log::recent(before);
    REQUIRE(messages.size() == 1);
    CHECK(messages[0].text == "model \"models/body\" has no animation 'fly'");
}

TEST_CASE_FIXTURE(World, "entities without a model or an Animator") {
    CHECK(system.node_matrices(e, 1).empty());
    play("walk");
    step(3);
    CHECK(x(0) == 2);
    registry.remove<Animator>(e);
    CHECK(system.node_matrices(e, 1).empty());
    step();
    registry.destroy(e);
    CHECK(system.node_matrices(e, 1).empty());
    const Entity next = registry.create();  // the same index: nothing of the old one is left
    CHECK(next.index == e.index);
    e = next;
    play("walk");
    step();
    CHECK(x(0) == 0);
    shown = {};
    step();
    CHECK(system.node_matrices(e, 1).empty());
    shown = AssetId("models/other");  // no such file
    step();
    CHECK(system.node_matrices(e, 1).empty());
    shown = AssetId("models/body");
    step();
    CHECK(system.node_matrices(e, 1).size() == 4);
}

TEST_CASE_FIXTURE(World, "a model that changes while it is played") {
    play("walk").blend_seconds = 1;
    step(3);
    animator().animation = "run";
    animator().overlay = "attack";
    animator().overlay_node = "chest";
    step(2);
    const Entity still = registry.create();
    registry.add(still, Animator{});
    step();

    // Fewer nodes, and an animation less.
    GlbWriter smaller;
    smaller.json["nodes"] = {{{"name", "hip"}, {"children", {1}}}, {{"name", "leg"}}};
    add_moves(smaller, "run", 1, {{0, 0, 40}});
    write(smaller);
    assets.reload(shown);
    assets.wait_all();
    const auto model = assets.load<ModelData>(shown);
    REQUIRE(model->nodes.size() == 2);
    // Drawn before the next step: the matrices belong to the new model already.
    CHECK(system.node_matrices(e, 0.5f).size() == 2);
    CHECK(system.node_matrices(still, 0.5f).size() == 2);
    CHECK(system.node_matrices(e, 1)[0].at(0, 3) == doctest::Approx(40 * animator().time));
    step(2);
    CHECK(system.node_matrices(e, 1)[0].at(0, 3) == doctest::Approx(40 * animator().time));

    // More again, and the step comes first.
    write(body_model());
    assets.reload(shown);
    assets.wait_all();
    step();
    CHECK(system.node_matrices(e, 1).size() == 4);
    // A broken file changes nothing.
    dir.write("body.glb", "broken");
    assets.reload(shown);
    assets.wait_all();
    step();
    CHECK(system.node_matrices(e, 1).size() == 4);
}

TEST_CASE_FIXTURE(EventWorld, "events come once in each pass") {
    play("walk");
    step();
    CHECK(last() == "walk:start");
    step();
    CHECK(last().empty());
    step();
    CHECK(last() == "walk:step");  // exactly at 0.25
    step();
    CHECK(last().empty());
    step(1, 0.6f);  // to 0.975
    CHECK(last() == "walk:step");
    step(1, 0.125f);
    CHECK(last() == "walk:end walk:start");
    step(1, 3);  // three passes at once
    CHECK(last() == "walk:step walk:step walk:end walk:start walk:step walk:step walk:end walk:start "
                    "walk:step walk:step walk:end walk:start");

    animator().playing = false;
    step(5);
    CHECK(last().empty());
    animator().playing = true;
    animator().time = 0;  // from the start once more
    step(1, 0.1f);
    CHECK(last() == "walk:start");
    animator().loop = false;
    step(1, 5);
    CHECK(last() == "walk:step walk:step walk:end");
    CHECK(system.finished().size() == 1);
    step(3);
    CHECK(last().empty());
    animator().loop = true;
    step();
    CHECK(last() == "walk:start");

    animator().speed = 1e30f;
    step();
    CHECK(system.events().size() < 1000);
    CHECK(animator().time >= 0);
    CHECK(animator().time < 1);

    animator().speed = 1;
    animator().animation = "idle";
    step();
    CHECK(last() == "idle:pose");
    step(20);
    CHECK(last().empty());
}

TEST_CASE_FIXTURE(EventWorld, "any speed and length of steps give the same number of events") {
    for (const float dt : {1 / 60.0f, 0.1f, 0.7f, 2.3f}) {
        CAPTURE(dt);
        play("still").speed = 0;
        step();
        play("walk");
        double time = 0;
        const std::map<std::string, int> all = count(301, dt, [&](int i) {
            animator().speed = 0.25f + static_cast<float>(i % 7) / 3;
            if (i > 0) time += dt * animator().speed;
        });
        const double phase = time - std::floor(time);
        REQUIRE((phase > 0.01 && phase < 0.99));  // otherwise rounding decides
        const int passes = static_cast<int>(time);
        CHECK(all.at("start") == passes + 1);
        CHECK(all.at("end") == passes);
        CHECK(all.at("step") == passes * 2 + (phase >= 0.25) + (phase >= 0.75));
    }
}

TEST_CASE_FIXTURE(EventWorld, "in a mix, one animation gives the events, and none is lost or doubled by a change") {
    Animator& a = play("walk");
    a.blend_with = {"run"};
    a.blend = 0.25f;
    CHECK(count(1, 0)["start"] == 1);
    // The steps are at 0.25 and 0.75 in the cycle of the walk, and at 0.3 and 0.7 in that of the run.
    animator().time = 0.24f;
    step(1, 0.03f);
    CHECK(last() == "walk:step");
    animator().blend = 1;  // the step of the run is still ahead, but belongs to the same foot
    CHECK(count(4, 0.02f).empty());
    CHECK(animator().time > 0.3f);
    animator().time = 0.65f;
    step(1, 0.02f);  // to 0.69
    CHECK(last().empty());
    step(1, 0.01f);  // to 0.71
    CHECK(last() == "run:step");
    animator().blend = 0;
    CHECK(count(5, 0.02f).empty());
    animator().time = 0.7f;
    animator().blend = 1;  // jumped behind the step of the run, exactly to it
    step(1, 0.01f);
    CHECK(last() == "run:step");
    animator().blend = 0;
    animator().time = 0.71f;
    step(1, 0);
    animator().blend = 1;  // the step of the walk was still ahead, that of the run is over: it comes now
    step(1, 0);
    CHECK(last() == "run:step");
    CHECK(count(5, 0.01f).empty());

    // Wild changes: in every full cycle, two steps.
    animator().time = 0;
    int cycles = 0;
    float before = 0;
    const std::map<std::string, int> all = count(2000, 1 / 60.0f, [&](int i) {
        cycles += animator().time < before ? 1 : 0;
        before = animator().time;
        animator().blend = static_cast<float>((i * 7919) % 100) / 99;
    });
    cycles += animator().time < before ? 1 : 0;
    CHECK(cycles > 30);
    CHECK(all.at("step") >= cycles * 2);
    CHECK(all.at("step") <= cycles * 2 + 2);
}

TEST_CASE_FIXTURE(EventWorld, "events of overlays, and restarts") {
    play("walk").overlay = "attack";
    CHECK(count(4, 0.1f)["hit"] == 1);
    CHECK(count(20, 0.1f)["hit"] == 0);
    CHECK(system.restart(e, AnimationLayer3D::Overlay));
    animator().blend_seconds = 0.25f;
    step(1, 0.05f);
    CHECK(animator().overlay_time == 0);
    CHECK(x(3) - x(0) == doctest::Approx(20));  // still the last pose of the attack
    int hits = 0, ends = 0;
    for (int i = 0; i < 20; ++i) {
        step(1, 0.05f);
        for (const AnimationEvent3D& event : system.events())
            hits += event.name == "hit" ? 1 : 0;
        ends += static_cast<int>(system.finished().size());
    }
    CHECK(hits == 1);
    CHECK(ends == 1);

    CHECK(system.restart(e));
    step();
    CHECK(animator().time == 0);
    CHECK(last() == "walk:start");
    animator().overlay = "";
    CHECK_FALSE(system.restart(e, AnimationLayer3D::Overlay));
    CHECK_FALSE(system.restart(registry.create()));
}

TEST_CASE_FIXTURE(World, "questions of scripts") {
    CHECK(system.animation_names(e) == std::vector<std::string>{"idle", "walk", "run", "still", "attack"});
    CHECK(system.animation_length(e, "run") == 0.5f);
    CHECK_FALSE(system.animation_length(e, "fly"));
    registry.add(e, Transform{{10, 0, 0}, {0, 90, 0}, {2, 2, 2}});
    std::optional<Pose> arm = system.node_world_pose(e, "arm");  // no Animator: rest pose
    REQUIRE(arm);
    CHECK(near(arm->position, {10, 2, 0}));
    CHECK_FALSE(system.node_world_pose(e, "tail"));
    play("walk");
    step(5);
    arm = system.node_world_pose(e, "arm");
    REQUIRE(arm);
    CHECK(near(arm->position, {10, 0, -9}));  // 4.5 metres along x, twice as large, turned to -z
    CHECK(near(rotate(arm->rotation, {1, 0, 0}), {0, 0, -1}));
    shown = {};
    CHECK_FALSE(system.node_world_pose(e, "arm"));
    CHECK(system.animation_names(e).empty());
    CHECK_FALSE(system.animation_length(e, "run"));
}

TEST_CASE_FIXTURE(World, "an entity follows a node of its parent") {
    registry.add(e, Transform{{0, 0, 5}, {0, 90, 0}, {1, 1, 1}});
    play("walk");
    const Entity sword = registry.create(), tip = registry.create();
    registry.add(sword, Transform{{7, 7, 7}, {}, {1, 1, 1}});
    registry.add(tip, Transform{{0, 1, 0}, {}, {1, 1, 1}});
    NodeAttachment attachment;
    attachment.node = "arm";
    attachment.position = {0, 0.5f, 0};
    attachment.rotation = {0, 0, 90};
    attachment.scale = {2, 2, 2};
    registry.add(sword, attachment);
    REQUIRE(registry.set_parent(sword, e).ok());
    REQUIRE(registry.set_parent(tip, sword).ok());

    const auto frame = [&] {
        store_previous_transforms(registry);
        step();
    };
    frame();
    // Taken at once: no slide from 7, 7, 7.
    CHECK(registry.get<PreviousTransform>(sword).value == registry.get<Transform>(sword));
    for (int i = 0; i < 12; ++i) {
        frame();
        const Pose arm = *system.node_world_pose(e, "arm");
        const Pose world = world_pose(registry, sword);
        CHECK(near(world.position, arm.position + rotate(arm.rotation, {0, 0.5f, 0})));
        CHECK(world.scale == Vec3{2, 2, 2});
        CHECK(near(world_pose(registry, tip).position, world.position + rotate(world.rotation, {0, 2, 0})));
        // Between two steps, both are at the same place too.
        WorldPoses drawn;
        drawn.update(registry, 0.25f);
        const Vec3 node =
            transform_point(world_pose(registry, e).matrix(), system.node_matrices(e, 0.25f)[3].column(3).xyz());
        CHECK(near(drawn.get(sword).position, node + Vec3{0, 0.5f, 0}, 1e-3f));
    }

    // The model is drawn higher than its entity: what it holds moves along.
    registry.get<Animator>(e).playing = false;
    frame();
    const Vec3 still = world_pose(registry, sword).position;
    offset = {0, 1, 0.5f};
    frame();
    CHECK(near(world_pose(registry, sword).position, still + Vec3{0.5f, 1, 0}));  // the entity is turned by 90 degrees
    offset = {};
    registry.get<Animator>(e).playing = true;
    frame();

    // Let go: it stays where it is.
    const Transform held = registry.get<Transform>(sword);
    registry.remove<NodeAttachment>(sword);
    frame();
    CHECK(registry.get<Transform>(sword) == held);

    attachment.node = "tail";
    registry.add(sword, attachment);
    const std::uint64_t before = log::recent().empty() ? 0 : log::recent().back().sequence;
    for (int i = 0; i < 3; ++i)
        frame();
    CHECK(registry.get<Transform>(sword) == held);
    REQUIRE(log::recent(before).size() == 1);
    CHECK(log::recent(before)[0].text == "NodeAttachment: the model of the parent has no node 'tail'");

    // The parent goes away, and what is attached with it; without a parent nothing happens.
    const Entity alone = registry.create();
    registry.add(alone, Transform{});
    registry.add(alone, attachment);
    frame();
    CHECK(registry.get<Transform>(alone) == Transform{});
    registry.destroy(e);
    frame();
    CHECK_FALSE(registry.valid(sword));
}

TEST_CASE_FIXTURE(World, "physics finds what an animation moves, one step later") {
    for (const bool body : {false, true}) {  // a collider alone, and one with a kinematic body
        CAPTURE(body);
        PhysicsWorld3D physics(registry, assets, jobs, {});
        const Entity walker = registry.create(), sword = registry.create(), enemy = registry.create();
        registry.add(walker, Transform{});
        Animator animator;
        animator.animation = "walk";
        registry.add(walker, animator);
        registry.add(sword, Transform{});
        NodeAttachment attachment;
        attachment.node = "leg";  // from 0 to 9 metres in one second
        registry.add(sword, attachment);
        REQUIRE(registry.set_parent(sword, walker).ok());
        Collider3D blade;
        blade.sensor = true;
        registry.add(sword, blade);
        RigidBody3D kinematic;
        kinematic.type = BodyType3D::Kinematic;
        if (body) registry.add(sword, kinematic);
        registry.add(enemy, Transform{{5, 0, 0}, {}, {1, 1, 1}});
        registry.add(enemy, Collider3D{});

        std::vector<int> begins, ends;
        QueryFilter3D sensors;
        sensors.sensors = true;
        sensors.ignore = enemy;
        for (int i = 0; i < 9; ++i) {
            const float before = world_pose(registry, sword).position.x;
            physics.step(0.125f);
            const auto hit = physics.raycast({before, 5, 0}, {before, -5, 0}, sensors);
            REQUIRE(hit);
            CHECK(hit->entity == sword);
            for (const ContactEvent3D& contact : physics.contacts()) {
                CHECK(contact.sensor);
                (contact.kind == ContactEvent3D::Kind::Begin ? begins : ends).push_back(i);
            }
            system.step(0.125f);
        }
        // At 4.5 after the fifth step of the animation, at 6.75 after the seventh.
        CHECK(begins == std::vector<int>{5});
        CHECK(ends == std::vector<int>{7});
        registry.destroy(walker);
        registry.destroy(enemy);
    }
}

TEST_CASE_FIXTURE(World, "attached entities follow a model without an Animator, and one that is loaded later") {
    shown = {};
    const Entity hat = registry.create();
    registry.add(e, Transform{});
    registry.add(hat, Transform{});
    registry.add(hat, NodeAttachment{"arm", {}, {}, {1, 1, 1}});
    REQUIRE(registry.set_parent(hat, e).ok());
    step();
    CHECK(registry.get<Transform>(hat) == Transform{});
    shown = AssetId("models/body");
    step();
    CHECK(registry.get<Transform>(hat).position == Vec3{0, 1, 0});
}

TEST_CASE("the same result with any number of threads, and with matrices made in advance") {
    const auto run = [](unsigned threads, bool prepare) {
        World w(threads);
        const char* names[] = {"walk", "run", "still", "idle", "attack", ""};
        std::vector<Entity> entities;
        for (int i = 0; i < 100; ++i) {
            const Entity e = w.registry.create();
            Animator a;
            a.animation = names[i % 6];
            a.blend_with = {names[(i + 1) % 5]};
            a.blend = static_cast<float>(i % 7) / 6;
            a.loop = i % 3 != 0;
            a.speed = 0.5f + static_cast<float>(i) / 50;
            a.overlay_node = "chest";
            w.registry.add(e, a);
            entities.push_back(e);
        }
        std::vector<Mat4> matrices;
        std::vector<std::string> events;
        for (int frame = 0; frame < 60; ++frame) {
            for (std::size_t i = static_cast<std::size_t>(frame % 5); i < entities.size(); i += 7) {
                w.registry.get<Animator>(entities[i]).animation = names[(static_cast<std::size_t>(frame) + i) % 6];
                w.registry.get<Animator>(entities[i]).overlay = names[(static_cast<std::size_t>(frame) * 3 + i) % 6];
            }
            w.system.step(1 / 60.0f);
            for (const AnimationFinished3D& f : w.system.finished())
                events.push_back(std::to_string(f.entity.index) + f.animation);
            if (prepare) w.system.prepare_matrices(0.3f);
            if (frame % 10 != 9) continue;
            for (Entity e : entities)
                for (const Mat4& m : w.system.node_matrices(e, 0.3f))
                    matrices.push_back(m);
        }
        return std::pair(matrices, events);
    };
    const auto expected = run(1, false);
    CHECK(expected.first.size() == 100 * 4 * 6);
    CHECK_FALSE(expected.second.empty());
    CHECK(run(5, false) == expected);
    CHECK(run(3, true) == expected);
}

TEST_CASE("the component as JSON") {
    ComponentRegistry components;
    register_animation3d_components(components);
    const ComponentInfo* info = components.find("Animator");
    REQUIRE(info);
    CHECK(info->only_in == Dimension::Three);
    CHECK(info->since == 2);
    Registry registry;
    const Entity e = registry.create();
    CHECK(
        components
            .apply(registry, e, *info, Json::parse(R"({"animation": "idle", "blend_with": ["walk", "run"], "blend": 1.5,
                                     "overlay": "aim", "overlay_node": "spine", "overlay_loop": true})"))
            .ok());
    CHECK(registry.get<Animator>(e).blend_with == std::vector<std::string>{"walk", "run"});
    CHECK(components.save(registry, e, *info)["overlay_node"] == "spine");
    CHECK_FALSE(components.save(registry, e, *info).contains("time"));
    const ComponentInfo* attachment = components.find("NodeAttachment");
    REQUIRE(attachment);
    CHECK(attachment->only_in == Dimension::Three);
    CHECK(attachment->since == 2);
    CHECK(components.apply(registry, e, *attachment, {{"node", "hand"}, {"rotation", {0, 90, 0}}}).ok());
    CHECK(registry.get<NodeAttachment>(e).rotation == Vec3{0, 90, 0});
    CHECK(components.apply(registry, e, *info, {{"speed", -1}})
              .error()
              .starts_with("Animator.speed: must be at least 0"));
}

// Many people with everything that motion.hpp has: the same result on any number of threads, less work far away, and
// what it costs.
#include <chrono>
#include <functional>

#include "people.hpp"

using namespace person;

namespace {

void add_everything(People& w, Entity e, int i) {
    Registry& r = w.registry;
    r.add(e, Name{"p" + std::to_string(i)});
    r.get<Animator>(e).inertial = i % 2 == 0;
    r.get<Animator>(e).animation = i % 3 == 0 ? "walk" : "";
    Locomotion walk;
    walk.feet = {"foot_l", "foot_r"};
    walk.stances = {{"", "idle", {{"walk"}}, "", ""}};
    r.add(e, walk);
    AnimationLayers layers;
    layers.layers.resize(2);
    layers.layers[0].name = "upper";
    layers.layers[0].mask = {{"spine_01", 0.5f}, {"spine_02", 1}};
    layers.layers[0].model_space = true;
    layers.layers[1].name = "add";
    layers.layers[1].additive = true;
    layers.layers[1].reference = "idle";
    r.add(e, layers);
    r.add(e, People::feet());
    Aim aim;
    aim.chain = {{"spine_02", 0.5f, 90, 90}, {"spine_03", 1, 90, 90}};
    aim.weight = 0.5f;
    r.add(e, aim);
    LookAt look;
    look.chain = {{"neck", 0.5f, 30, 20}, {"head", 1, 50, 30}};
    look.eyes = {"eye_l", "eye_r"};
    look.target = "p" + std::to_string((i + 1) % 30);
    look.node = "head";
    look.weight = 1;
    r.add(e, look);
    HeldHand hand;
    hand.hand = "hand_l";
    hand.node = "hand_r";
    hand.position = {0.05f, 0.1f, 0};
    r.add(e, HandIK{{hand}});
    maze::Face face;
    face.shapes.resize(2);
    face.shapes[0] = {"blink", "", {{"eye_l", {}, {0, -0.02f, 0}}}, 0, 0.25f};
    face.shapes[1] = {"open", "", {{"jaw", {-20, 0, 0}, {}}}, 0, 0.25f};
    face.blink = "blink";
    face.mouth = "open";
    r.add(e, face);
    SpringBones springs;
    springs.chains.resize(1);
    springs.chains[0].root = "scarf_1";
    springs.colliders.resize(1);
    springs.colliders[0] = {"spine_02", {}, {}, "spine_03", 0.1f};
    r.add(e, springs);
}

struct Crowd : People {
    std::vector<Entity> people;
    std::optional<Vec3> eye;
    explicit Crowd(unsigned threads, int count = 30) : People(threads) {
        floor({4, 0, 2});
        for (int i = 0; i < 20; ++i)
            box({static_cast<float>(i % 5) * 3 - 6, 0, static_cast<float>(i / 5) * -4}, {1.5f, 0.3f, 1.5f},
                {0, 20.0f * static_cast<float>(i), 0});
        for (int i = 0; i < count; ++i) {
            people.push_back(person({static_cast<float>(i % 6) * 2 - 5, 0, static_cast<float>(i / 6) * -3},
                                    40.0f * static_cast<float>(i)));
            add_everything(*this, people.back(), i);
        }
        AnimationSurroundings around;
        around.ground = [this](Entity, Vec3 from, Vec3 to, const std::vector<std::string>& layers) {
            std::optional<GroundHit> ground;
            if (const auto hit = physics.raycast(from, to, {layers, {}, false}))
                ground = GroundHit{hit->point, hit->normal, {}};
            return ground;
        };
        around.wind = [](Vec3 at) { return Vec3{3 * std::sin(at.x), 0, 1}; };
        around.voice = [](std::uint64_t voice, float) { return std::optional(static_cast<float>(voice % 7) / 7); };
        around.viewer = [this] { return eye; };
        system.set_surroundings(around);
    }
    void live(int frame, bool finish = true) {
        store_previous_transforms(registry);
        for (std::size_t i = 0; i < people.size(); ++i) {
            const Entity e = people[i];
            const int k = frame + static_cast<int>(i) * 17;
            if (k % 100 < 60) {
                Transform& t = registry.get<Transform>(e);
                t.rotation.y += 0.7f;
                t.position = t.position + rotate(Quat::from_euler(t.rotation), {0, 0, -1.1f / 60});
            }
            if (k % 45 == 0) registry.get<AnimationLayers>(e).layers[0].animation = k % 90 == 0 ? "rifle" : "";
            if (k % 70 == 0) registry.get<AnimationLayers>(e).layers[1].animation = "walk";
            if (k % 55 == 0) registry.get<HandIK>(e).hands[0].weight = k % 110 == 0 ? 1.0f : 0.0f;
            if (k % 40 == 0) registry.get<Aim>(e).yaw = static_cast<float>(k % 120) - 60;
            if (k % 80 == 0) registry.get<maze::Face>(e).voice = static_cast<std::uint64_t>(k);
            if (k % 130 == 0) registry.get<Animator>(e).animation = k % 260 == 0 ? "" : "walk";
        }
        physics.step(kStep);
        system.step(kStep);
        if (finish) system.finish_step();
    }
};

}  // namespace

TEST_CASE("thirty people with everything: the same with any number of threads") {
    const auto run = [](unsigned threads, bool prepare) {
        Crowd w(threads);
        w.eye = Vec3{0, 2, 20};
        std::vector<Mat4> all;
        for (int frame = 0; frame < 200; ++frame) {
            w.live(frame);
            if (prepare) w.system.prepare_matrices(0.4f);
            if (frame % 20 != 19) continue;
            for (const Entity e : w.people)
                for (const Mat4& m : w.system.node_matrices(e, 0.4f))
                    all.push_back(m);
        }
        for (const Mat4& m : all)
            for (const float v : m.m)
                REQUIRE(std::isfinite(v));
        return all;
    };
    const std::vector<Mat4> expected = run(1, false);
    CHECK(expected.size() == 30 * 10 * joints().size());
    CHECK(run(4, true) == expected);
    CHECK(run(2, false) == expected);
}

TEST_CASE("far from the camera less is done, without a jump") {
    Crowd close(2, 4), far(2, 4);
    close.eye = Vec3{0, 2, 5};
    far.eye = Vec3{0, 2, 40};
    for (int i = 0; i < 90; ++i) {
        close.live(i);
        far.live(i);
    }
    // The feet are not on the uneven ground any more, but the body is the same within some centimetres.
    for (int k = 0; k < 4; ++k)
        CHECK(length(close.at(close.people[static_cast<std::size_t>(k)], "head") -
                     far.at(far.people[static_cast<std::size_t>(k)], "head")) < 0.25f);
    // The camera comes closer: feet, face and springs come back slowly.
    const Entity e = far.people[1];
    Vec3 last = far.at(e, "foot_l") - far.registry.get<Transform>(e).position;
    float jump = 0;
    for (int i = 90; i < 180; ++i) {
        far.eye = Vec3{0, 2, 40 - 0.5f * static_cast<float>(i - 90)};
        far.live(i);
        const Vec3 now = far.at(e, "foot_l") - far.registry.get<Transform>(e).position;
        jump = std::max(jump, length(now - last));
        last = now;
    }
    CHECK(jump < 0.15f);
    // Very far away the poses change in every third step, but the time goes on.
    far.eye = Vec3{0, 2, 200};
    int same = 0;
    const auto in_body = [&](const char* node) {
        return relative(world_pose(far.registry, e), Pose{far.at(e, node), {}, {1, 1, 1}}).position;
    };
    Vec3 hand;
    for (int i = 180; i < 240; ++i) {
        far.registry.get<Animator>(e).animation = "walk";
        far.live(i);
        const Vec3 now = in_body("hand_l");
        same += near(now, hand, 1e-5f) ? 1 : 0;
        hand = now;
    }
    CHECK(same >= 35);
    // Always everything, if somebody wants it.
    far.registry.get<Animator>(e).detail = 0;
    same = 0;
    for (int i = 240; i < 280; ++i) {
        far.live(i);
        const Vec3 now = in_body("hand_l");
        same += near(now, hand, 1e-5f) ? 1 : 0;
        hand = now;
    }
    CHECK(same == 0);
}

TEST_CASE("what thirty people cost") {
    for (const unsigned threads : {1u, 3u}) {
        Crowd w(threads);
        w.eye = Vec3{0, 2, 6};
        for (int i = 0; i < 30; ++i)
            w.live(i);
        double steps = 0, drawing = 0;
        constexpr int kSteps = 200;
        for (int i = 0; i < kSteps; ++i) {
            store_previous_transforms(w.registry);
            const auto begin = std::chrono::steady_clock::now();
            w.system.step(kStep);
            w.system.finish_step();
            const auto middle = std::chrono::steady_clock::now();
            w.system.prepare_matrices(0.5f);
            steps += std::chrono::duration<double, std::milli>(middle - begin).count();
            drawing += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - middle).count();
        }
        MESSAGE(threads << " threads: one step " << steps / kSteps << " ms, matrices " << drawing / kSteps << " ms");
    }
}

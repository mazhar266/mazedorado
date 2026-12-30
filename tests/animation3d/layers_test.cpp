// The component AnimationLayers.
#include "people.hpp"

using namespace person;

namespace {

struct Layered : People {
    Layered() {
        Writer w;
        add_usual_animations(w);
        const auto lean = [](float degrees) {
            Moment m = standing();
            m.turned["spine_02"] = Quat::from_euler({degrees, 0, 0});
            return m;
        };
        w.animation("lean", 0, [=](float) { return lean(30); });
        // Hips that swing from side to side, as in a run.
        w.animation("swing", 1, [](float t) {
            Moment m = standing();
            m.turned["pelvis"] = Quat::from_euler({0, 40 * std::sin(t * 2 * kPi), 0});
            return m;
        });
        // Begins turned by 10 degrees and goes to 30: the movement is 20.
        w.animation("kick", 0.5f, [=](float t) { return lean(-10 - 40 * t); });
        w.animation("nod", 1,
                    [](float t) {
                        Moment m;
                        m.turned["head"] = Quat::from_euler({20 * std::sin(t * 2 * kPi), 0, 0});
                        return m;
                    },
                    {"head"});
        write(w, "other.glb");
        load("models/other");
        shown = AssetId("models/other");
    }
    AnimationLayers& layers(Entity e, std::vector<AnimationLayer> list) {
        return registry.add(e, AnimationLayers{std::move(list)});
    }
    static AnimationLayer layer(const char* name, const char* animation = "", std::vector<MaskEntry> mask = {}) {
        AnimationLayer layer;
        layer.name = name;
        layer.animation = animation;
        layer.mask = std::move(mask);
        return layer;
    }
    AnimationLayer& first(Entity e) { return registry.get<AnimationLayers>(e).layers[0]; }
    float pitch(Entity e, const char* node) const {  // forward is negative
        const Vec3 up = rotate(turned(e, node), {0, 1, 0});
        return to_degrees(std::atan2(up.z, up.y));
    }
    float yaw(Entity e, const char* node) const {
        const Vec3 d = rotate(turned(e, node), {0, 0, -1});
        return to_degrees(std::atan2(-d.x, -d.z));
    }
};

}  // namespace

TEST_CASE_FIXTURE(Layered, "a layer for a part of the body, with soft edges") {
    const Entity e = person();
    layers(e, {layer("upper", "", {{"spine_02", 0.5f}, {"head", 0}, {"upperarm_l", 1}})});
    step(3);
    CHECK(pitch(e, "spine_02") == doctest::Approx(0).epsilon(0.01));
    first(e).animation = "lean";
    step(6);
    const float half_way = pitch(e, "spine_02");
    CHECK(half_way > 3);
    CHECK(half_way < 13);
    step(10);
    CHECK(pitch(e, "spine_02") == doctest::Approx(15).epsilon(0.01));  // half of 30 degrees
    CHECK(pitch(e, "spine_01") == doctest::Approx(0).epsilon(0.01));   // below the mask
    first(e).weight = 0.4f;
    step(20);
    CHECK(pitch(e, "spine_02") == doctest::Approx(6).epsilon(0.01));
    first(e).animation = "";
    step(20);
    CHECK(pitch(e, "spine_02") == doctest::Approx(0).epsilon(0.01));
}

TEST_CASE_FIXTURE(Layered, "additive layers add the movement of an animation") {
    const Entity e = person({}, 0, "lean");
    AnimationLayer kick = layer("recoil", "kick");
    kick.additive = true;
    kick.loop = false;
    kick.hold = true;
    kick.fade = 0;
    layers(e, {kick});
    step();
    CHECK(pitch(e, "spine_02") == doctest::Approx(30).epsilon(0.01));  // its own first moment does not count
    step(31);
    CHECK(pitch(e, "spine_02") == doctest::Approx(10).epsilon(0.01));  // 20 degrees back
    REQUIRE(first(e).animation == "kick");
    first(e).weight = 0.5f;
    step();
    CHECK(pitch(e, "spine_02") == doctest::Approx(20).epsilon(0.01));
    first(e).reference = "idle";  // counted from the upright body: 30 degrees back
    step();
    CHECK(pitch(e, "spine_02") == doctest::Approx(15).epsilon(0.01));
    // Aiming does not work against it.
    first(e).reference = "";
    first(e).weight = 1;
    Aim aim;
    aim.chain = {{"spine_01", 1, 90, 90}};
    aim.node = "spine_03";
    aim.weight = 1;
    aim.seconds = 0;
    registry.add(e, aim);
    step(3);
    CHECK(pitch(e, "spine_03") == doctest::Approx(-20).epsilon(0.01));
}

TEST_CASE_FIXTURE(Layered, "a layer without loop goes away by itself, and says so") {
    const Entity e = person();
    AnimationLayer kick = layer("recoil", "kick");
    kick.additive = true;
    kick.loop = false;
    kick.fade = 0.1f;
    layers(e, {kick, layer("face", "nod")});
    int ended = 0;
    float largest = 0, last = pitch(e, "spine_02"), jump = 0;
    for (int i = 0; i < 60; ++i) {
        step();
        const float now = pitch(e, "spine_02");
        largest = std::max(largest, -now);
        jump = std::max(jump, std::abs(now - last));
        last = now;
        for (const AnimationFinished3D& f : system.finished())
            ended += f == AnimationFinished3D{e, "kick"} ? 1 : 0;
    }
    CHECK(ended == 1);
    CHECK(largest > 14);
    CHECK(jump < 5);
    CHECK(last == doctest::Approx(0).epsilon(0.01));
    CHECK(first(e).animation.empty());
    CHECK(registry.get<AnimationLayers>(e).layers[1].animation == "nod");  // loops
    // Once more, twice as fast.
    first(e).animation = "kick";
    first(e).speed = 2;
    step(8);
    CHECK(pitch(e, "spine_02") < -5);
    // From the start in the middle of it: no jump either.
    first(e).restart = true;
    const float before = pitch(e, "spine_02");
    step();
    CHECK(std::abs(pitch(e, "spine_02") - before) < 5);
    step(40);
    CHECK(first(e).animation.empty());
}

TEST_CASE_FIXTURE(Layered, "the direction of the upper body, whatever the hips do") {
    const Entity local = person({}, 0, "swing"), model = person({3, 0, 0}, 0, "swing");
    AnimationLayer upper = layer("upper", "rifle", {{"spine_01", 1}});
    upper.fade = 0;
    layers(local, {upper});
    upper.model_space = true;
    layers(model, {upper});
    float swings = 0, stays = 0;
    for (int i = 0; i < 60; ++i) {
        step();
        swings = std::max(swings, std::abs(yaw(local, "spine_03")));
        stays = std::max(stays, std::abs(yaw(model, "spine_03")));
        CHECK(std::abs(yaw(local, "pelvis") - yaw(model, "pelvis")) < 0.1f);
    }
    CHECK(swings > 38);
    CHECK(stays < 0.1f);
}

TEST_CASE_FIXTURE(Layered, "layers change their animations with the movement of the body") {
    const Entity e = person();
    registry.get<Animator>(e).inertial = true;
    layers(e, {layer("upper", "rifle", {{"spine_01", 1}})});
    step(30);
    const float rifle = at(e, "hand_r").y;
    first(e).animation = "lean";
    float jump = 0, last = rifle;
    for (int i = 0; i < 20; ++i) {
        step();
        const float now = at(e, "hand_r").y;
        jump = std::max(jump, std::abs(now - last));
        last = now;
    }
    CHECK(jump < 0.1f);
    CHECK(std::abs(last - rifle) > 0.2f);

    // Names that do not exist: one warning, and nothing else happens.
    const std::uint64_t before = log::recent().empty() ? 0 : log::recent().back().sequence;
    layers(e, {layer("upper", "", {{"tail", 1}})});
    step(3);
    CHECK(log::recent(before).size() == 1);
}

// Feet on the ground and hands that hold something: FootIK and HandIK.
#include "people.hpp"

using namespace person;

namespace {

constexpr float kCentimetre = 0.01f;
constexpr const char* kFootNodes[] = {"foot_l", "ball_l", "foot_r", "ball_r"};

HeldHand left_hand(Vec3 place, float seconds) {
    HeldHand hand;
    hand.hand = "hand_l";
    hand.position = place;
    hand.world = true;
    hand.weight = 1;
    hand.seconds = seconds;
    return hand;
}

// The largest change of the speed of some nodes from step to step, in metres per second. A jump of the picture shows
// here first.
class Smoothness {
public:
    explicit Smoothness(std::vector<const char*> nodes) : nodes_(std::move(nodes)), last_(nodes_.size()) {}
    void look(const People& w, Entity e) {
        for (std::size_t i = 0; i < nodes_.size(); ++i) {
            const Vec3 now = w.at(e, nodes_[i]);
            const Vec3 speed = (now - last_[i].place) / kStep;
            if (count_ > 1) largest = std::max(largest, length(speed - last_[i].speed));
            last_[i] = {now, speed};
        }
        ++count_;
    }
    float largest = 0;

private:
    struct Last {
        Vec3 place, speed;
    };
    std::vector<const char*> nodes_;
    std::vector<Last> last_;
    int count_ = 0;
};

}  // namespace

TEST_CASE("feet stand on slopes, turned with them") {
    for (const Vec3 slope :
         {Vec3{}, Vec3{12, 0, 0}, Vec3{-12, 0, 0}, Vec3{0, 0, 15}, Vec3{25, 0, 0}, Vec3{-20, 0, 10}}) {
        for (const float yaw : {0.0f, 70.0f}) {
            CAPTURE(slope.x);
            CAPTURE(slope.z);
            CAPTURE(yaw);
            People w;
            w.floor(slope);
            const Entity e = w.person({}, yaw);
            w.registry.add(e, People::feet());
            w.step(40);
            for (const char* node : kFootNodes) {
                CAPTURE(node);
                CHECK(std::abs(w.above(e, node)) < kCentimetre);
            }
            const Vec3 normal = rotate(Quat::from_euler(slope), {0, 1, 0});
            for (const char* foot : {"foot_l", "foot_r"})
                CHECK(dot(rotate(w.turned(e, foot), {0, 1, 0}), normal) > 0.999f);
            // Knees bend forward, and the upper body stays upright.
            CHECK(rotate(w.turned(e, "spine_01"), {0, 1, 0}).y > 0.9999f);
            const Vec3 forward = rotate(Quat::from_euler({0, yaw, 0}), {0, 0, -1});
            for (const char* side : {"l", "r"}) {
                const std::string s(side);
                const Vec3 hip = w.at(e, ("thigh_" + s).c_str()), knee = w.at(e, ("calf_" + s).c_str()),
                           ankle = w.at(e, ("foot_" + s).c_str());
                CHECK(dot(knee - (hip + ankle) * 0.5f, forward) > 0);
            }
        }
    }
}

TEST_CASE("one foot on a step: the pelvis goes down, and both feet are on the ground") {
    People w;
    w.floor();
    w.box({0.5f, 0.09f, 0}, {1, 0.18f, 2});  // under the right foot
    const Entity e = w.person({0, 0.18f, 0});  // as high as the step, where a capsule would stand
    w.step(5);
    const float before = w.at(e, "pelvis").y;
    CHECK(w.above(e, "foot_l") > 0.17f);
    w.registry.add(e, People::feet());
    w.step(60);
    for (const char* node : kFootNodes)
        CHECK(std::abs(w.above(e, node)) < kCentimetre);
    CHECK(w.at(e, "pelvis").y < before - 0.05f);
    // From the height of the floor, the right foot goes up instead.
    w.registry.get<Transform>(e).position.y = 0;
    w.step(60);
    for (const char* node : kFootNodes)
        CHECK(std::abs(w.above(e, node)) < kCentimetre);

    // Half of the weight, half of the way.
    w.registry.get<FootIK>(e).weight = 0;
    w.step(2);
    CHECK(w.at(e, "foot_l").y == doctest::Approx(0.08f).epsilon(0.01));
}

TEST_CASE("a walk: standing feet do not slide, and nothing jumps") {
    struct Case {
        std::string name;
        float played, slope;  // metres per second, degrees uphill
        bool steps;
    };
    for (const Case& c : {Case{"flat", kWalk, 0, false}, Case{"too fast for the animation", 1.2f, 0, false},
                          Case{"too slow", 0.8f, 0, false}, Case{"uphill", kWalk, 12, false},
                          Case{"downhill", kWalk, -12, false}, Case{"stairs", kWalk, 0, true}}) {
        CAPTURE(c.name);
        People w;
        w.floor({c.slope, 0, 0});  // forward is -z: positive goes up
        if (c.steps)
            for (int i = 0; i < 8; ++i)
                w.box({0, 0.07f * static_cast<float>(i + 1), -3 - 0.4f * static_cast<float>(i) - 5},
                      {4, 0.14f * static_cast<float>(i + 1), 10});
        const Entity e = w.person({}, 0, "walk");
        w.registry.add(e, People::feet());
        const float up = std::tan(to_radians(c.slope));
        Smoothness body({"pelvis", "head"}), feet({"foot_l", "foot_r"});
        float slides = 0, wrong = 0, lifted = 0;
        std::map<std::string, Vec3> stood;
        for (int i = 0; i < 300; ++i) {
            const float way = c.played * kStep * static_cast<float>(i);
            Vec3 at{0, up * way, -way};
            if (c.steps) {  // as a round capsule goes up: over 15 centimetres
                float height = 0;
                for (int s = 0; s < 8; ++s)
                    height += 0.14f * std::clamp((way - 2.9f - 0.4f * static_cast<float>(s)) / 0.15f, 0.0f, 1.0f);
                at.y = height;
            }
            w.registry.get<Transform>(e).position = at;
            w.step();
            body.look(w, e);
            feet.look(w, e);
            const float phase = w.registry.get<Animator>(e).time / kWalkSeconds;
            for (const char* side : {"l", "r"}) {
                float p = phase - (*side == 'l' ? 0.0f : 0.5f);
                p -= std::floor(p);
                const std::string foot = std::string("foot_") + side, ball = std::string("ball_") + side;
                if (p < 0.08f || p > 0.52f) {
                    stood.erase(foot);
                    continue;
                }
                // The toes stay where they are. The heel, too, until the leg behind needs it.
                const Vec3 now = w.at(e, ball.c_str());
                const auto [it, is_new] = stood.try_emplace(foot, now);
                if (!is_new) slides = std::max(slides, length(now - it->second));
                // On stairs one end of the foot can be over the edge.
                const float heel = w.above(e, foot.c_str()), toes = std::abs(w.above(e, ball.c_str()));
                if (p < 0.25f)
                    wrong = std::max(wrong, c.steps ? std::min(std::abs(heel), toes) : std::max(std::abs(heel), toes));
                else if (!c.steps)
                    wrong = std::max({wrong, toes, -heel});
                lifted = std::max(lifted, heel);
            }
        }
        MESSAGE(c.name << ": slides " << slides * 1000 << " mm, off the ground " << wrong * 1000 << " mm, heel up to "
                       << lifted * 1000 << " mm, largest changes of speed " << body.largest << " and " << feet.largest
                       << " m/s");
        CHECK(slides < 0.5f * kCentimetre);
        CHECK(wrong < kCentimetre);
        CHECK(body.largest < 0.8f);
        CHECK(feet.largest < (c.steps ? 3.5f : 1.8f));  // here a foot goes up by 28 centimetres in 0.4 seconds
    }
}

TEST_CASE("in the air the legs move as in the animation") {
    People w;
    w.floor();
    const Entity e = w.person({0, 0.15f, 0}), free = w.person({5, 0.15f, 0});
    w.registry.add(e, People::feet());
    w.step(30);
    CHECK(std::abs(w.above(e, "foot_l")) < kCentimetre);
    w.registry.get<FootIK>(e).on_ground = false;
    Smoothness jumps({"foot_l", "pelvis"});
    for (int i = 0; i < 40; ++i) {
        w.step();
        jumps.look(w, e);
    }
    CHECK(jumps.largest < 0.6f);
    CHECK(near(w.at(e, "foot_l") + Vec3{5, 0, 0}, w.at(free, "foot_l")));
    w.registry.get<FootIK>(e).on_ground = true;
    w.step(30);
    CHECK(std::abs(w.above(e, "foot_l")) < kCentimetre);
}

TEST_CASE("feet of somebody who turns on the spot make steps, one after the other") {
    People w;
    w.floor();
    const Entity e = w.person();
    w.registry.add(e, People::feet());
    w.step(30);
    const Vec3 left = w.at(e, "foot_l");
    int moving_together = 0, steps = 0;
    bool was_up[2] = {};
    std::map<std::string, Vec3> last;
    for (int i = 0; i < 120; ++i) {
        w.registry.get<Transform>(e).rotation.y = std::min(180.0f, 2.0f * static_cast<float>(i));
        w.step();
        int moving = 0;
        for (int side = 0; side < 2; ++side) {
            const char* foot = side == 0 ? "foot_l" : "foot_r";
            const Vec3 now = w.at(e, foot);
            const bool up = now.y > 0.09f;
            if (last.contains(foot) && length(now - last[foot]) > 0.004f) ++moving;
            last[foot] = now;
            steps += up && !was_up[side] ? 1 : 0;
            was_up[side] = up;
        }
        if (moving == 2) ++moving_together;
        if (i == 15) CHECK(near(w.at(e, "foot_l"), left, 0.002f));  // 30 degrees: it still stands
    }
    CHECK(moving_together == 0);
    CHECK(steps >= 4);
    CHECK(steps <= 14);
    w.step(120);
    // In the end they stand as in the animation, on the other side.
    CHECK(near(w.at(e, "foot_l"), {0.1f, 0.08f, 0}, 0.05f));
    CHECK(near(w.at(e, "foot_r"), {-0.1f, 0.08f, 0}, 0.05f));
}

TEST_CASE("feet go with a platform") {
    People w;
    const Entity platform = w.box({0, -0.5f, 0}, {4, 1, 4});
    RigidBody3D body;
    body.type = BodyType3D::Kinematic;
    w.registry.add(platform, body);
    const Entity e = w.person();
    w.registry.add(e, People::feet());
    w.step(20);
    const Vec3 foot = w.at(e, "foot_l");
    for (int i = 0; i < 60; ++i) {
        w.registry.get<Transform>(platform).position.x += 0.03f;
        w.registry.get<Transform>(e).position.x += 0.03f;
        w.step();
    }
    CHECK(near(w.at(e, "foot_l"), foot + Vec3{1.8f, 0, 0}, 0.004f));
}

TEST_CASE("an entity that scripts move after the animation: the feet are on the ground in the same step") {
    People w;
    w.floor({10, 0, 0});
    const Entity e = w.person();
    w.registry.add(e, People::feet());
    const HeldHand hand = left_hand({-0.3f, 1.3f, -0.4f}, 0);
    w.registry.add(e, HandIK{{hand}});
    w.step(20);
    const float up = std::tan(to_radians(10.0f));
    for (int i = 0; i < 20; ++i) {
        store_previous_transforms(w.registry);
        w.physics.step(kStep);
        w.system.step(kStep);
        const float x = 0.002f * static_cast<float>(i);
        w.registry.get<Transform>(e).position = {0, up * x, -x};
        w.system.finish_step();
        CHECK(std::abs(w.above(e, "foot_l")) < kCentimetre);
        CHECK(near(w.at(e, "hand_l"), hand.position));
    }
}

TEST_CASE("models of another size, and joints with other names") {
    People w;
    w.floor();
    Writer tall(1.0f, 1.25f);
    add_usual_animations(tall);
    w.write(tall, "other.glb");
    w.load("models/other");
    w.shown = AssetId("models/other");
    const Entity e = w.person({0, 0.2f, 0});
    w.registry.get<Transform>(e).scale = {0.5f, 0.5f, 0.5f};
    FootIK feet = People::feet();
    feet.knees = {"calf_l", "calf_r"};
    feet.thighs = {"thigh_l", "thigh_r"};
    feet.pelvis = "pelvis";
    w.registry.add(e, feet);
    w.step(60);
    for (const char* foot : {"foot_l", "foot_r"})
        CHECK(w.at(e, foot).y == doctest::Approx(0.04f).epsilon(0.05));

    // A name that is wrong gives one warning, and the rest still works.
    feet.feet = {"foot_l", "hoof"};
    w.registry.add(e, feet);
    const std::uint64_t before = log::recent().empty() ? 0 : log::recent().back().sequence;
    w.step(60);
    const auto messages = log::recent(before);
    REQUIRE(messages.size() == 1);
    CHECK(messages[0].text == "FootIK: model \"models/other\" has no node 'hoof'");
    CHECK(w.at(e, "foot_l").y == doctest::Approx(0.04f).epsilon(0.05));
    w.registry.remove<FootIK>(e);
    w.step(2);
    CHECK(w.at(e, "foot_l").y == doctest::Approx(0.24f).epsilon(0.02));
}

TEST_CASE("a hand holds what the other one carries") {
    People w;
    const Entity e = w.person({3, 1, 2}, 60, "rifle");
    const Entity rifle = w.registry.create();
    w.registry.add(rifle, Name{"rifle"});
    w.registry.add(rifle, Transform{});
    NodeAttachment held;
    held.node = "hand_r";
    held.position = {0.02f, -0.03f, 0.04f};
    held.rotation = {10, 20, 30};
    w.registry.add(rifle, held);
    REQUIRE(w.registry.set_parent(rifle, e).ok());
    // The place on the rifle is where the left hand can reach it.
    w.step();
    const Vec3 wanted = w.at(e, "hand_l") + Vec3{0.05f, 0.04f, -0.03f};
    const Pose there = relative(world_pose(w.registry, rifle), Pose{wanted, {}, {1, 1, 1}});
    HeldHand hand = left_hand(there.position, 0.2f);
    hand.world = false;
    hand.target = "rifle";
    hand.rotation = {0, 90, 0};
    w.registry.add(e, HandIK{{hand}});
    Smoothness jumps({"hand_l", "lowerarm_l"});
    for (int i = 0; i < 20; ++i) {
        w.step();
        jumps.look(w, e);
    }
    CHECK(jumps.largest < 0.5f);
    const auto on_rifle = [&] {
        const Pose place =
            combine(world_pose(w.registry, rifle), Pose{there.position, Quat::from_euler({0, 90, 0}), {1, 1, 1}});
        return length(place.position - w.at(e, "hand_l")) < 1e-3f &&
               std::abs(dot(place.rotation, w.rotation(e, "hand_l"))) > 0.99999f;
    };
    CHECK(on_rifle());
    // The body moves, and the other hand with it: still in the same step.
    for (int i = 0; i < 30; ++i) {
        w.registry.get<Transform>(e).rotation.y += 5;
        w.registry.get<Transform>(e).position.x += 0.05f;
        w.registry.get<NodeAttachment>(rifle).position.y += 0.001f;
        w.step();
        CHECK(on_rifle());
    }
    // Let go: as in the animation again.
    const Entity other =
        w.person(w.registry.get<Transform>(e).position, w.registry.get<Transform>(e).rotation.y, "rifle");
    w.registry.get<HandIK>(e).hands[0].weight = 0;
    w.step(20);
    CHECK(near(w.at(e, "hand_l"), w.at(other, "hand_l"), 1e-4f));
}

TEST_CASE("places in the world, elbows, and what is too far away") {
    People w;
    const Entity e = w.person();
    const Vec3 door{-0.35f, 1.2f, -0.35f};
    HeldHand hand = left_hand(door, 0);
    hand.turn = false;
    w.registry.add(e, HandIK{{hand}});
    const float upper = length(joints()[11].at - joints()[10].at), lower = length(joints()[12].at - joints()[11].at);
    for (const Vec3 pole : {Vec3{-1, 0, 0}, Vec3{0, -1, 0}, Vec3{0, 0.2f, 1}}) {
        w.registry.get<HandIK>(e).hands[0].pole = pole;
        w.step(2);
        CHECK(near(w.at(e, "hand_l"), door));
        const Vec3 shoulder = w.at(e, "upperarm_l"), elbow = w.at(e, "lowerarm_l");
        CHECK(length(elbow - shoulder) == doctest::Approx(upper));
        CHECK(length(door - elbow) == doctest::Approx(lower));
        // The elbow is as far in the direction of the pole as it can be.
        const Vec3 line = normalize(door - shoulder),
                   out = normalize(elbow - shoulder - line * dot(elbow - shoulder, line));
        CHECK(dot(out, normalize(pole - line * dot(pole, line))) > 0.9999f);
    }
    // Out of reach: a straight arm towards it, never stretched, without a jump on the way.
    Smoothness jumps({"hand_l", "lowerarm_l"});
    for (int i = 0; i < 120; ++i) {
        w.registry.get<HandIK>(e).hands[0].position = door + Vec3{-0.01f * static_cast<float>(i), 0, 0};
        w.step();
        jumps.look(w, e);
    }
    CHECK(jumps.largest < 0.5f);
    const Vec3 far = door + Vec3{-1.19f, 0, 0}, shoulder = w.at(e, "upperarm_l"), wrist = w.at(e, "hand_l");
    CHECK(length(wrist - shoulder) < upper + lower);
    CHECK(length(wrist - shoulder) > (upper + lower) * 0.99f);
    CHECK(dot(normalize(wrist - shoulder), normalize(far - shoulder)) > 0.9999f);

    // From one thing to another: over there within the time, without a jump.
    const Entity cup = w.registry.create();
    w.registry.add(cup, Name{"cup"});
    w.registry.add(cup, Transform{{-0.1f, 1.1f, -0.4f}, {}, {1, 1, 1}});
    w.registry.get<HandIK>(e).hands[0] = hand;
    w.step(60);
    w.registry.get<HandIK>(e).hands[0].seconds = 0.4f;
    w.registry.get<HandIK>(e).hands[0].world = false;
    w.registry.get<HandIK>(e).hands[0].target = "cup";
    w.registry.get<HandIK>(e).hands[0].position = {};
    Vec3 last = w.at(e, "hand_l");
    for (int i = 0; i < 40; ++i) {
        w.step();
        CHECK(length(w.at(e, "hand_l") - last) < 0.05f);
        last = w.at(e, "hand_l");
    }
    CHECK(near(last, {-0.1f, 1.1f, -0.4f}, 0.002f));
    // It goes away: the hand comes back.
    w.registry.destroy(cup);
    w.step(40);
    CHECK(w.at(e, "hand_l").y < 1.0f);
}

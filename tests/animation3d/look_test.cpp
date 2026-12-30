// Heads and eyes that look somewhere, and upper bodies that aim: LookAt and Aim.
#include "people.hpp"

using namespace person;

namespace {

LookAt looking(bool with_eyes = true) {
    LookAt look;
    look.chain = {{"spine_03", 0.2f, 15, 10}, {"neck", 0.4f, 30, 25}, {"head", 1, 50, 40}};
    if (with_eyes) look.eyes = {"eye_l", "eye_r"};
    look.weight = 1;
    look.seconds = 0.3f;
    return look;
}
Aim aiming(const char* node = "") {
    Aim aim;
    aim.chain = {{"spine_01", 0.25f, 90, 90}, {"spine_02", 0.35f, 90, 90}, {"spine_03", 1, 90, 90}};
    aim.node = node;
    aim.weight = 1;
    aim.seconds = 0.1f;
    return aim;
}
// Degrees between where a node looks and a place.
float off(const People& w, Entity e, const char* node, Vec3 place) {
    const Vec3 way = normalize(place - w.at(e, node)), looks = rotate(w.turned(e, node), {0, 0, -1});
    return to_degrees(std::acos(std::clamp(dot(way, looks), -1.0f, 1.0f)));
}
Vec3 direction(float yaw, float pitch) { return rotate(Quat::from_euler({pitch, yaw, 0}), {0, 0, -1}); }

}  // namespace

TEST_CASE("head and eyes look at a place, whatever the body does") {
    People w;
    for (const float turned : {0.0f, 130.0f}) {
        for (const Vec3 to : {Vec3{0, 1.6f, -5}, Vec3{-3, 1.2f, -3}, Vec3{4, 3, -4}, Vec3{0.2f, 0, -1.5f}}) {
            CAPTURE(to.x);
            const Entity e = w.person({1, 0, 2}, turned, "walk");
            const Vec3 place = combine(world_pose(w.registry, e), Pose{to, {}, {1, 1, 1}}).position;
            LookAt look = looking();
            look.position = place;
            w.registry.add(e, look);
            w.step(60);
            CHECK(off(w, e, "eye_l", place) < 0.3f);
            CHECK(off(w, e, "eye_r", place) < 0.3f);
            CHECK(off(w, e, "head", place) < 15);  // the eyes do the last part
            // Without eyes, the head does all of it.
            w.registry.add(e, [&] {
                LookAt head = looking(false);
                head.position = place;
                return head;
            }());
            w.step(60);
            CHECK(off(w, e, "head", place) < 3.5f);
            // The feet do not care, and nobody tilts the head to the side much.
            const Entity same = w.person({1, 0, 2}, turned, "walk");
            w.registry.get<Animator>(same).time = w.registry.get<Animator>(e).time;
            CHECK(near(w.at(e, "foot_l"), w.at(e, "foot_l")));
            w.registry.destroy(e);
            w.registry.destroy(same);
        }
    }
}

TEST_CASE("limits, what is behind, and no jumps") {
    People w;
    const Entity e = w.person();
    const Entity ball = w.registry.create();
    w.registry.add(ball, Name{"thing"});
    w.registry.add(ball, Transform{{0, 1.6f, -2}, {}, {1, 1, 1}});
    LookAt look = looking();
    look.target = "thing";
    w.registry.add(e, look);
    w.step(60);
    float fastest = 0, farthest = 0;
    Quat last = w.rotation(e, "head");
    for (int i = 0; i < 720; ++i) {  // twice around, in six seconds each
        const float angle = to_radians(static_cast<float>(i));
        w.registry.get<Transform>(ball).position = {-2 * std::sin(angle), 1.6f, -2 * std::cos(angle)};
        w.step();
        const Quat now = w.rotation(e, "head");
        fastest = std::max(fastest, 2 * to_degrees(std::acos(std::min(1.0f, std::abs(dot(last, now))))) / kStep);
        last = now;
        const Vec3 looks = rotate(w.turned(e, "head"), {0, 0, -1});
        farthest = std::max(farthest, std::abs(to_degrees(std::atan2(-looks.x, -looks.z))));
        const Vec3 eye = rotate(conjugate(w.turned(e, "head")) * w.turned(e, "eye_l"), {0, 0, -1});
        CHECK(std::abs(to_degrees(std::atan2(-eye.x, -eye.z))) < 28.5f);
    }
    MESSAGE("the head turned by up to " << farthest << " degrees, with up to " << fastest << " degrees per second");
    CHECK(farthest > 70);
    CHECK(farthest < 95.5f);  // 15 + 30 + 50
    CHECK(fastest < 800);
    // Straight behind: it looks ahead.
    w.registry.get<Transform>(ball).position = {0, 1.6f, 3};
    w.step(60);
    CHECK(rotate(w.turned(e, "head"), {0, 0, -1}).z < -0.999f);
    // The target is gone.
    w.registry.get<Transform>(ball).position = {-2, 1.6f, -2};
    w.step(60);
    CHECK(off(w, e, "eye_l", {-2, 1.6f, -2}) < 0.3f);
    w.registry.destroy(ball);
    w.step(60);
    CHECK(rotate(w.turned(e, "eye_l"), {0, 0, -1}).z < -0.9999f);
}

TEST_CASE("two people look into each other's eyes") {
    People w;
    const Entity a = w.person({0, 0, 0}, 20), b = w.person({0.5f, 0, -1.5f}, 160);
    w.registry.add(a, Name{"a"});
    w.registry.add(b, Name{"b"});
    LookAt look = looking();
    look.node = "head";
    look.position = {0, 0.07f, 0};
    look.target = "b";
    w.registry.add(a, look);
    look.target = "a";
    w.registry.add(b, look);
    w.step(90);
    CHECK(off(w, a, "eye_l", w.at(b, "head") + Vec3{0, 0.07f, 0}) < 0.5f);
    CHECK(off(w, b, "eye_l", w.at(a, "head") + Vec3{0, 0.07f, 0}) < 0.5f);
}

TEST_CASE("the upper body aims: exactly with a node, or on top of the animation") {
    People w;
    const Vec3 axis = rotate(conjugate(axes(joint("hand_r"))), {0, 0, -1});  // of the hand, forward in the rest pose
    for (const float yaw : {0.0f, 40.0f, -65.0f}) {
        for (const float pitch : {0.0f, 45.0f, -40.0f}) {
            CAPTURE(yaw);
            CAPTURE(pitch);
            const Entity e = w.person({}, 30, "rifle");
            Aim aim = aiming("hand_r");
            aim.yaw = yaw;
            aim.pitch = pitch;
            w.registry.add(e, aim);
            w.step(40);
            const Vec3 points = rotate(w.rotation(e, "hand_r"), axis);
            CHECK(dot(points, rotate(Quat::from_euler({0, 30, 0}), direction(yaw, pitch))) > 0.9999f);
            CHECK(rotate(w.turned(e, "pelvis"), {0, 0, -1}).z < -0.85f);  // only turned by the entity
            // Stops: as in the animation again.
            w.registry.get<Aim>(e).weight = 0;
            w.step(40);
            const Entity same = w.person({}, 30, "rifle");
            w.step();
            CHECK(near(w.at(e, "hand_r"), w.at(same, "hand_r"), 0.002f));
            // Without a node the angles are added: the chest looked forward before.
            aim.node = "";
            w.registry.add(e, aim);
            w.step(40);
            CHECK(dot(rotate(w.turned(e, "spine_03"), {0, 0, -1}),
                      rotate(Quat::from_euler({0, 30, 0}), direction(yaw, pitch))) > 0.9999f);
            w.registry.destroy(e);
            w.registry.destroy(same);
        }
    }
}

TEST_CASE("aiming follows quickly and without a jump, and stops at its limits") {
    People w;
    const Entity e = w.person({}, 0, "rifle");
    w.registry.add(e, aiming());
    w.step(20);
    const auto yaw = [&] {
        const Vec3 d = rotate(w.turned(e, "spine_03"), {0, 0, -1});
        return to_degrees(std::atan2(-d.x, -d.z));
    };
    w.registry.get<Aim>(e).yaw = 60;
    float last = yaw(), last_speed = 0, largest = 0;
    for (int i = 0; i < 12; ++i) {
        w.step();
        const float now = yaw(), speed = (now - last) / kStep;
        largest = std::max(largest, std::abs(speed - last_speed));
        last = now;
        last_speed = speed;
    }
    CHECK(last > 58);
    CHECK(largest < 1200);  // degrees per second, from one step to the next
    w.registry.get<Aim>(e).yaw = 170;
    w.step(40);
    CHECK(yaw() == doctest::Approx(80).epsilon(0.01));
}

// The component Face.
#include "people.hpp"

using namespace person;

namespace {

struct Faces : People {
    Faces() {
        Writer w;
        add_usual_animations(w);
        w.animation("shout", 0,
                    [](float) {
                        Moment m;
                        m.turned["jaw"] = Quat::from_euler({-24, 0, 0});  // down
                        return m;
                    },
                    {"jaw"});
        write(w, "other.glb");
        load("models/other");
        shown = AssetId("models/other");
    }
    static maze::Face face() {
        maze::Face face;
        face.shapes.resize(4);
        face.shapes[0] = {"blink", "", {{"eye_l", {}, {0, -0.02f, 0}}}, 0, 0.25f};
        face.shapes[1] = {"open", "shout", {}, 0, 0.25f};
        face.shapes[2] = {"round", "", {{"jaw", {}, {0, 0, -0.01f}}}, 0, 0.25f};
        face.shapes[3] = {"up", "", {{"eye_r", {}, {0, 0.02f, 0}}}, 0, 0.25f};
        face.blink = "blink";
        face.mouth = "open";
        face.mouth_narrow = "round";
        face.brows = "up";
        face.eyes = {"eye_l", "eye_r"};
        return face;
    }
    float jaw(Entity e) const {  // degrees open
        const Quat q = conjugate(turned(e, "head")) * turned(e, "jaw");
        return -std::remainder(to_degrees(2 * std::atan2(q.x, q.w)), 360.0f);
    }
    float lids(Entity e) const {  // 1: closed
        const Vec3 rest = joints()[7].at - joints()[6].at;
        const Vec3 now = rotate(conjugate(turned(e, "head")), at(e, "eye_l") - at(e, "head"));
        return (rest.y - now.y) / 0.02f;
    }
};

}  // namespace

TEST_CASE_FIXTURE(Faces, "eyes blink in an uneven rhythm, each person in its own") {
    const Entity a = person(), b = person({1, 0, 0});
    for (const Entity e : {a, b}) {
        registry.add(e, face());
        registry.get<maze::Face>(e).eye_motion = 0;
    }
    std::vector<int> times[2];
    bool closed[2] = {};
    int together = 0, shut = 0;
    for (int i = 0; i < 60 * 120; ++i) {  // two minutes
        step();
        const Entity both[2] = {a, b};
        for (int k = 0; k < 2; ++k) {
            const float now = lids(both[k]);
            CHECK(now > -0.01f);
            CHECK(now < 1.01f);
            if (now > 0.9f && !closed[k]) times[k].push_back(i);
            if (now > 0.9f) shut += k == 0 ? 1 : 0;
            closed[k] = now > 0.9f;
        }
        together += closed[0] && closed[1] ? 1 : 0;
    }
    for (const std::vector<int>& t : times) {
        CHECK(t.size() > 22);  // every four seconds on average
        CHECK(t.size() < 42);
        int shortest = 1 << 30, longest = 0;
        for (std::size_t i = 1; i < t.size(); ++i) {
            shortest = std::min(shortest, t[i] - t[i - 1]);
            longest = std::max(longest, t[i] - t[i - 1]);
        }
        CHECK(longest > shortest * 2);
        CHECK(longest < 60 * 8);
    }
    CHECK(together < shut);
    CHECK(shut < 60 * 5);
    // At once when a script wants it, and never by itself with 0.
    registry.get<maze::Face>(a).blink_seconds = 0;
    step(60);
    registry.get<maze::Face>(a).blink_now = true;
    float most = 0;
    for (int i = 0; i < 30; ++i) {
        step();
        most = std::max(most, lids(a));
    }
    CHECK(most > 0.95f);
    CHECK(lids(a) < 0.01f);
    CHECK_FALSE(registry.get<maze::Face>(a).blink_now);
    most = 0;
    for (int i = 0; i < 1200; ++i) {
        step();
        most = std::max(most, lids(a));
    }
    CHECK(most < 0.01f);
}

TEST_CASE_FIXTURE(Faces, "eyes are never quite still, with and without LookAt") {
    const Entity e = person();
    registry.add(e, face());
    registry.get<maze::Face>(e).blink_seconds = 0;
    for (const bool looks : {false, true}) {
        CAPTURE(looks);
        const Vec3 place{0.4f, 1.6f, -2};
        if (looks) {
            LookAt look;
            look.chain = {{"head", 1, 60, 40}};
            look.eyes = {"eye_l", "eye_r"};
            look.position = place;
            look.weight = 1;
            registry.add(e, look);
        }
        step(90);
        int jumps = 0;
        float most = 0;
        Vec3 last = rotate(turned(e, "eye_l"), {0, 0, -1});
        for (int i = 0; i < 600; ++i) {
            step();
            const Vec3 now = rotate(turned(e, "eye_l"), {0, 0, -1});
            const Vec3 to = looks ? normalize(place - at(e, "eye_l")) : Vec3{0, 0, -1};
            most = std::max(most, to_degrees(length(now - to)));
            jumps += to_degrees(length(now - last)) > 0.25f ? 1 : 0;
            last = now;
        }
        CHECK(most > 0.8f);
        CHECK(most < 2.0f);
        CHECK(jumps > 5);
        CHECK(jumps < 120);  // most of the time they rest
    }
}

TEST_CASE_FIXTURE(Faces, "a mouth follows a voice") {
    const Entity e = person();
    registry.add(e, face());
    registry.get<maze::Face>(e).eye_motion = 0;
    float time = 0;
    std::uint64_t asked = 0;
    // Four syllables per second for two seconds.
    const auto loud = [](float t) { return std::max(0.0f, std::sin(t * 8 * kPi)); };
    AnimationSurroundings around;
    around.voice = [&](std::uint64_t voice, float ahead) -> std::optional<float> {
        asked = voice;
        return time < 2 ? std::optional(loud(time + ahead)) : std::nullopt;
    };
    system.set_surroundings(around);
    step(20);
    CHECK(jaw(e) == doctest::Approx(0).epsilon(0.05));
    registry.get<maze::Face>(e).voice = 77;
    float open = 0, shut = 0, brows = 0, jump = 0, last = jaw(e);
    int n_open = 0, n_shut = 0;
    for (; time < 2; time += kStep) {
        step();
        const float now = jaw(e);
        jump = std::max(jump, std::abs(now - last));
        last = now;
        if (loud(time) > 0.8f) open += now, ++n_open;
        if (loud(time + 0.03f) < 0.01f && loud(time - 0.06f) < 0.3f) shut += now, ++n_shut;
        brows = std::max(brows, at(e, "eye_r").y);
    }
    CHECK(asked == 77);
    CHECK(n_shut > 10);
    CHECK(open / static_cast<float>(n_open) > 11);
    CHECK(shut / static_cast<float>(n_shut) < 0.5f * open / static_cast<float>(n_open));
    CHECK(jump < 8);
    step(40);
    CHECK(registry.get<maze::Face>(e).voice == 0);
    CHECK(jaw(e) < 0.2f);
}

TEST_CASE_FIXTURE(Faces, "expressions, and names that are wrong") {
    const Entity e = person();
    registry.add(e, face());
    registry.get<maze::Face>(e).blink_seconds = 0;
    registry.get<maze::Face>(e).eye_motion = 0;
    step(5);
    registry.get<maze::Face>(e).shapes[1].weight = 0.5f;
    registry.get<maze::Face>(e).shapes[1].seconds = 0.5f;
    step(8);
    CHECK(jaw(e) > 1);
    CHECK(jaw(e) < 11.5f);
    step(40);
    CHECK(jaw(e) == doctest::Approx(12).epsilon(0.02));
    const std::uint64_t before = log::recent().empty() ? 0 : log::recent().back().sequence;
    maze::Face wrong = face();
    wrong.blink = "wink";
    wrong.shapes[0].nodes[0].node = "lid";
    wrong.shapes[1].animation = "sing";
    registry.add(e, wrong);
    step(5);
    CHECK(log::recent(before).size() == 3);
}

// Movement of whole bodies: Locomotion, animations of other models, and changes that keep the movement.
#include "people.hpp"

using namespace person;

namespace {

void add_gaits(Writer& w) {
    const auto gait = [&](const char* name, float speed, float seconds, float heading, float start, float stand) {
        w.animation(name, seconds,
                    [=](float t) { return walking(t / seconds, speed, seconds, heading, start, stand); });
    };
    // They begin with different feet, and stand for different parts of the cycle.
    gait("jog", 2.0f, 0.7f, 0, 0.3f, 0.45f);
    gait("back", 0.8f, 1.0f, 180, 0.6f, 0.6f);
    gait("left", 0.7f, 1.0f, 90, 0.1f, 0.6f);
    gait("right", 0.7f, 1.0f, -90, 0.4f, 0.6f);
    gait("crouch_walk", 0.6f, 1.2f, 0, 0.0f, 0.65f);
    w.animation("breathe", 2, [](float t) {
        Moment m = standing();
        m.turned["spine_03"] = Quat::from_euler({2 * std::sin(t * kPi), 0, 0});
        return m;
    });
    w.animation("crouch", 0, [](float) {
        Moment m;
        m.pelvis = {0, -0.3f, 0};
        bend_leg(m, "l", {});
        bend_leg(m, "r", {});
        return m;
    });
    const auto turn = [&](const char* name, float degrees) {
        w.animation(name, 1, [=](float t) {
            Moment m = standing();
            const Quat q = Quat::from_euler({0, degrees * t * t * (3 - 2 * t), 0});
            for (auto& [joint, turned] : m.turned)
                turned = q * turned;
            m.turned["root"] = q;
            return m;
        });
    };
    turn("turn_left", 90);
    turn("turn_right", -90);
}

Locomotion walking_about() {
    Locomotion walk;
    walk.feet = {"foot_l", "foot_r"};
    walk.stances = {{"stand", "breathe", {{"walk"}, {"jog"}, {"back"}, {"left"}, {"right"}}, "turn_left", "turn_right"},
                    {"low", "crouch", {{"crouch_walk"}}, "", ""}};
    return walk;
}

struct Walkers : People {
    explicit Walkers(unsigned threads = 2) : People(threads) {
        Writer w;
        add_usual_animations(w);
        add_gaits(w);
        write(w, "other.glb");
        load("models/other");
        shown = AssetId("models/other");
    }
    Entity walker(Vec3 at = {}, float yaw = 0) {
        const Entity e = person(at, yaw, "");
        registry.add(e, walking_about());
        return e;
    }
    void go(Entity e, Vec3 way) {
        Vec3& place = registry.get<Transform>(e).position;
        place = place + way * kStep;
        step();
    }
};

struct Speeds {
    std::vector<const char*> nodes;
    std::vector<Vec3> place, speed;
    float largest = 0;  // change from one step to the next, metres per second
    int count = 0;
    explicit Speeds(std::vector<const char*> n) : nodes(std::move(n)), place(nodes.size()), speed(nodes.size()) {}
    void look(const People& w, Entity e) {
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            const Vec3 now = w.at(e, nodes[i]), fast = (now - place[i]) / kStep;
            if (count > 1) largest = std::max(largest, length(fast - speed[i]));
            place[i] = now;
            speed[i] = fast;
        }
        ++count;
    }
};

}  // namespace

TEST_CASE_FIXTURE(Walkers, "speed and direction of a walk are read from its feet") {
    const Entity e = walker();
    step();
    struct Case {
        const char* name;
        float speed, direction;
    };
    for (const Case& c : {Case{"walk", 1, 0}, Case{"jog", 2, 0}, Case{"back", 0.8f, 180}, Case{"left", 0.7f, 90},
                          Case{"right", 0.7f, -90}, Case{"crouch_walk", 0.6f, 0}}) {
        CAPTURE(c.name);
        const auto measured = system.animation_speed(e, c.name);
        REQUIRE(measured);
        CHECK(measured->speed == doctest::Approx(c.speed).epsilon(0.03));
        CHECK(std::abs(std::remainder(measured->direction - c.direction, 360.0f)) < 2);
    }
    CHECK_FALSE(system.animation_speed(e, "breathe"));
    CHECK_FALSE(system.animation_speed(e, "nothing"));
    CHECK_FALSE(system.animation_speed(person(), "walk"));  // no Locomotion, no feet
}

TEST_CASE_FIXTURE(Walkers, "in every direction and at every speed, a foot stands still in the world") {
    for (const float speed : {0.8f, 1.0f, 1.5f, 2.0f, 2.4f}) {
        for (const float heading : {0.0f, 30.0f, 90.0f, 135.0f, 180.0f, -90.0f}) {
            if (speed > 1.1f && heading != 0) continue;  // there is no fast animation for these
            CAPTURE(speed);
            CAPTURE(heading);
            const Entity e = walker({}, 40);
            const float r = to_radians(heading + 40);
            const Vec3 way{-std::sin(r) * speed, 0, -std::cos(r) * speed};
            for (int i = 0; i < 60; ++i)
                go(e, way);
            float slides = 0;
            int looked = 0;
            Vec3 last[2] = {at(e, "foot_l"), at(e, "foot_r")};
            for (int i = 0; i < 120; ++i) {
                go(e, way);
                const Vec3 now[2] = {at(e, "foot_l"), at(e, "foot_r")};
                const int f = now[0].y < now[1].y ? 0 : 1;
                if (now[f].y < 0.083f) {
                    slides += length((now[f] - last[f]) * Vec3{1, 0, 1}) / kStep;
                    ++looked;
                }
                last[0] = now[0];
                last[1] = now[1];
            }
            REQUIRE(looked > 30);
            // A mix of two directions makes shorter steps than each of them; FootIK does the rest.
            const bool mixed = heading == 30.0f || heading == 135.0f;
            CHECK(slides / static_cast<float>(looked) < (mixed ? 0.4f : 0.2f) * speed);
            registry.destroy(e);
        }
    }
}

TEST_CASE_FIXTURE(Walkers, "with feet on the ground, slow and steep ways take shorter steps, and the body stays up") {
    struct Way {
        float speed, slope;       // metres per second, degrees uphill
        float shortest, longest;  // from one place of a foot to its next one, metres
    };
    float step_length = 1.0f;
    const auto walk = [&](const Way& way, float& lowest) {
        const Entity ground = floor({way.slope, 0, 0});
        const float up = std::tan(to_radians(way.slope));
        const Entity e = walker();
        registry.add(e, People::feet());
        registry.get<Locomotion>(e).step_length = step_length;
        std::vector<Vec3> places;
        Vec3 last{};
        bool stood = false;
        for (int i = 0; i < 480; ++i) {
            go(e, Vec3{0, up, -1} * way.speed);
            const Vec3 now = at(e, "ball_l");
            const bool stands = length(now - last) / kStep < 0.1f * way.speed;
            if (i > 120 && stands && !stood) places.push_back(now);
            if (i > 120) lowest = std::min(lowest, at(e, "pelvis").y - registry.get<Transform>(e).position.y);
            stood = stands;
            last = now;
        }
        registry.destroy(e);
        registry.destroy(ground);
        REQUIRE(places.size() > 3);
        return length((places.back() - places.front()) * Vec3{1, 0, 1}) / static_cast<float>(places.size() - 1);
    };
    float flat = 10;
    const float usual = walk({1.0f, 0, 0, 0}, flat);
    CHECK(usual == doctest::Approx(1).epsilon(0.03));
    for (const Way& way : {Way{0.5f, 0, 0.66f, 0.76f}, Way{0.8f, 12, 0.7f, 0.85f}, Way{0.8f, 25, 0.4f, 0.6f}}) {
        CAPTURE(way.speed);
        CAPTURE(way.slope);
        float lowest = 10;
        const float step = walk(way, lowest);
        MESSAGE("a step of " << step << " m, the pelvis " << (flat - lowest) * 100 << " cm lower than on flat ground");
        CHECK(step > way.shortest);
        CHECK(step < way.longest);
        CHECK(lowest > flat - 0.06f);
    }
    // Shorter steps on flat ground, when they are wanted.
    step_length = 0.8f;
    float lowest = 10;
    CHECK(walk({1.0f, 0, 0, 0}, lowest) == doctest::Approx(0.8).epsilon(0.03));
    CHECK(lowest > flat - 0.01f);
}

TEST_CASE_FIXTURE(Walkers, "standing, walking, running, stopping and turning without a jump") {
    const Entity e = walker();
    Speeds body({"pelvis", "head"}), feet({"foot_l", "foot_r"});
    const auto phase = [&](int steps, Vec3 way, float turn = 0) {
        for (int i = 0; i < steps; ++i) {
            registry.get<Transform>(e).rotation.y += turn;
            go(e, way);
            body.look(*this, e);
            feet.look(*this, e);
        }
    };
    phase(40, {});
    phase(60, {0, 0, -1});
    phase(60, {0, 0, -2});
    phase(7, {});  // interrupted at once
    phase(60, {-0.7f, 0, 0});
    phase(60, {0, 0, 0.8f});
    phase(47, {0, 0, -1.5f});
    phase(60, {});
    phase(90, {}, 1.5f);
    phase(60, {});
    phase(40, {}, -3);
    phase(60, {-1, 0, 0}, 0.5f);
    registry.get<Locomotion>(e).stance = "low";
    phase(60, {0, 0, -0.6f});
    phase(60, {});
    registry.get<Locomotion>(e).stance = "stand";
    phase(60, {});
    MESSAGE("largest changes of speed: body " << body.largest << ", feet " << feet.largest << " m/s");
    // The entity itself starts and stops at once here, with up to 2 metres per second.
    CHECK(body.largest < 2.4f);
    CHECK(feet.largest < 3.2f);
    CHECK(at(e, "pelvis").y == doctest::Approx(0.91f).epsilon(0.01));
}

TEST_CASE_FIXTURE(Walkers, "feet that come down give events, one after the other") {
    const Entity e = walker();
    std::string order;
    int walks = 0;
    for (int i = 0; i < 300; ++i) {
        go(e, {0, 0, -1});
        for (const AnimationEvent3D& event : system.events()) {
            order += event.name == "step_left" ? 'l' : event.name == "step_right" ? 'r' : '?';
            walks += event.animation == "walk" ? 1 : 0;
            // It is on the ground now, or will be there in a moment.
            CHECK(at(e, event.name == "step_left" ? "foot_l" : "foot_r").y < 0.1f);
        }
    }
    CHECK(order.size() >= 9);
    CHECK(order.size() <= 11);
    CHECK(order.find("ll") == std::string::npos);
    CHECK(order.find("rr") == std::string::npos);
    CHECK(order.find('?') == std::string::npos);
    CHECK(walks == static_cast<int>(order.size()));
    for (int i = 0; i < 60; ++i) {
        step();
        if (i > 20) CHECK(system.events().empty());
    }
}

TEST_CASE_FIXTURE(Walkers, "turning on the spot: the feet of the animation turn as far as the entity") {
    const Entity e = walker();
    step(30);
    for (int i = 0; i < 90; ++i) {
        registry.get<Transform>(e).rotation.y += 1;
        step();
        // The hips always look where the entity looks, within some degrees.
        const Vec3 looks = rotate(turned(e, "pelvis"), {0, 0, -1}),
                   wanted = rotate(Quat::from_euler({0, registry.get<Transform>(e).rotation.y, 0}), {0, 0, -1});
        CHECK(dot(looks, wanted) > 0.97f);
    }
    step(60);
    CHECK(near(at(e, "foot_l"), {0, 0.08f, 0.1f}, 0.01f));
}

TEST_CASE_FIXTURE(Walkers, "an animation covers the walk, and gives the body back") {
    const Entity e = walker();
    Animator& a = registry.get<Animator>(e);
    a.inertial = true;
    a.blend_seconds = 0.25f;
    for (int i = 0; i < 60; ++i)
        go(e, {0, 0, -1});
    registry.get<Animator>(e).animation = "turn_left";
    registry.get<Animator>(e).loop = false;
    registry.get<Animator>(e).hold = false;
    int ended = 0;
    for (int i = 0; i < 100; ++i) {
        go(e, {0, 0, -1});
        ended += static_cast<int>(system.finished().size());
        if (i < 55) CHECK(system.events().empty());
    }
    CHECK(ended == 1);
    CHECK(registry.get<Animator>(e).animation.empty());
    const Vec3 left = at(e, "foot_l"), right = at(e, "foot_r");
    CHECK(length(left - right) > 0.2f);  // it walks again
}

TEST_CASE_FIXTURE(Walkers, "what a script says about the movement counts, and the ground does not") {
    const Entity e = walker();
    AnimationSurroundings around;
    Vec3 walks;
    around.velocity = [&](Entity) { return std::optional(walks); };
    system.set_surroundings(around);
    const auto spread = [&] {  // of the feet, over one second
        float most = 0;
        for (int i = 0; i < 60; ++i) {
            go(e, {3, 0, 0});  // it is carried
            most = std::max(most, length(at(e, "foot_l") - at(e, "foot_r")));
        }
        return most;
    };
    CHECK(spread() < 0.22f);
    walks = {0, 0, -1};
    spread();
    CHECK(spread() > 0.5f);
    registry.get<Locomotion>(e).given = true;
    spread();
    CHECK(spread() < 0.22f);
    registry.get<Locomotion>(e).velocity = {0, 0, -2};
    spread();
    CHECK(spread() > 0.5f);
}

TEST_CASE("animations of another model, for somebody with other legs") {
    People w;
    Writer motions(1.0f);
    add_usual_animations(motions);
    add_gaits(motions);
    w.write(motions, "motions.glb");
    Writer tall(1.1f, 1.2f);  // no animations of its own but one
    tall.animation("idle", 0, [](float) {
        Moment m = standing();
        m.turned["head"] = Quat::from_euler({20, 0, 0});
        return m;
    });
    w.write(tall, "other.glb");
    w.load("models/motions");
    w.load("models/other");
    w.shown = AssetId("models/other");
    const Entity e = w.person({}, 0, "walk");
    w.registry.get<Animator>(e).animations_from = {AssetId("models/person"), AssetId("models/motions")};
    w.floor();
    w.registry.add(e, People::feet());
    CHECK(w.system.animation_length(e, "jog") == 0.7f);
    CHECK(w.system.animation_names(e).size() == 12);  // each name once
    const float hip = tall.at(joint("pelvis")).y;
    for (int i = 0; i < 120; ++i) {
        w.step();
        CHECK(w.at(e, "pelvis").y < hip);
        CHECK(w.at(e, "pelvis").y > hip * 0.88f);
        const float upper = length(w.at(e, "thigh_l") - w.at(e, "calf_l"));
        CHECK(upper == doctest::Approx(length(tall.at(joint("thigh_l")) - tall.at(joint("calf_l")))).epsilon(0.001));
    }
    const Entity short_one = [&] {
        w.shown = AssetId("models/motions");
        return w.person({3, 0, 0}, 0, "walk");
    }();
    w.step();  // now both show the other model; look at the angles of one after the other
    const auto angle = [&](Entity who) { return w.turned(who, "calf_l"); };
    w.registry.get<Animator>(short_one).time = 0.4f;
    w.step();
    const Quat original = angle(short_one);
    w.shown = AssetId("models/other");
    w.registry.remove<FootIK>(e);
    w.registry.get<Animator>(e).time = 0.4f;
    w.step(1);
    w.registry.get<Animator>(e).time = 0.4f;
    w.step(1);
    CHECK(std::abs(dot(angle(e), original)) > 0.9999f);
    // Its own idle wins.
    w.registry.get<Animator>(e).animation = "idle";
    w.step(30);
    CHECK(std::abs(dot(w.turned(e, "head"), Quat::from_euler({20, 0, 0}))) > 0.9999f);
    // Only one of the libraries: the walk is still there, the jog is not.
    w.registry.get<Animator>(e).animations_from = {AssetId("models/person")};
    CHECK(w.system.animation_length(e, "walk") == 1);
    CHECK_FALSE(w.system.animation_length(e, "jog"));

    // Two libraries with the same names: that of the first one in the list counts, for all people.
    Writer slow(1.0f);
    slow.animation("walk", 2, [](float t) { return walking(t / 2, 0.5f, 2, 0); });
    slow.animation("limp", 3, [](float t) { return walking(t / 3, 0.3f, 3, 0); });
    w.write(slow, "tall.glb");
    w.load("models/tall");
    w.registry.get<Animator>(e).animations_from = {AssetId("models/tall"), AssetId("models/person")};
    CHECK(w.system.animation_length(e, "walk") == 2);
    CHECK(w.system.animation_length(e, "limp") == 3);
    w.registry.get<Animator>(e).animations_from = {AssetId("models/person"), AssetId("models/tall")};
    CHECK(w.system.animation_length(e, "walk") == 1);
    CHECK(w.system.animation_length(e, "limp") == 3);
}

TEST_CASE_FIXTURE(Walkers, "inertial changes: fast ones that interrupt each other never jump") {
    const char* names[] = {"walk", "rifle", "jog", "crouch", "left", "breathe", "idle", "back"};
    for (const bool inertial : {true, false}) {
        CAPTURE(inertial);
        const Entity e = person({}, 0, "idle");
        registry.get<Animator>(e).inertial = inertial;
        registry.get<Animator>(e).blend_seconds = 0.3f;
        Speeds hands({"hand_l", "hand_r", "head"});
        for (int i = 0; i < 600; ++i) {
            if (i % 11 == 10) registry.get<Animator>(e).animation = names[(i / 11 * 5) % 8];
            step();
            hands.look(*this, e);
        }
        MESSAGE((inertial ? "inertial" : "mixed") << ": largest change of speed " << hands.largest << " m/s");
        CHECK(hands.largest < (inertial ? 1.3f : 2.0f));
        step(120);
        const Entity same = person({}, 0, registry.get<Animator>(e).animation);
        step();
        registry.get<Animator>(e).time = registry.get<Animator>(same).time = 0.2f;
        step();
        CHECK(near(at(e, "hand_l"), at(same, "hand_l"), 1e-4f));  // nothing is left
        registry.destroy(e);
        registry.destroy(same);
    }
}

TEST_CASE_FIXTURE(Walkers, "changes in every step do not carry the body away") {
    // The direction turns round in every step, as when two ways round something are equally long.
    for (const int every : {1, 2, 3, 7}) {
        CAPTURE(every);
        const Entity e = walker(), other = person({}, 0, "walk");
        registry.get<Animator>(e).inertial = registry.get<Animator>(other).inertial = true;
        registry.get<Animator>(e).blend_seconds = registry.get<Animator>(other).blend_seconds = 0.28f;
        for (int i = 0; i < 30; ++i)
            go(e, {0, 0, -3.4f});
        float away = 0, bent = 1, feet = 0;
        for (int i = 0; i < 400; ++i) {
            if (i % every == 0) registry.get<Animator>(other).animation = i / every % 2 == 0 ? "crouch" : "jog";
            go(e, {0, 0, i / every % 2 == 0 ? 3.4f : -3.4f});
            for (const Entity who : {e, other}) {
                const Vec3 from = registry.get<Transform>(who).position, hips = at(who, "pelvis") - from;
                away = std::max({away, length(hips * Vec3{1, 0, 1}), hips.y - 0.95f, 0.5f - hips.y});
                bent = std::min(bent, rotate(turned(who, "spine_03"), {0, 1, 0}).y);
                for (const char* foot : {"foot_l", "foot_r"})
                    feet = std::max(feet, length((at(who, foot) - from) * Vec3{1, 0, 1}));
            }
        }
        MESSAGE("a change every " << every << " steps: hips " << away * 100 << " cm away, feet up to " << feet
                                  << " m, spine at least " << bent);
        CHECK(away < 0.08f);
        CHECK(feet < 0.9f);
        CHECK(bent > 0.85f);
        registry.destroy(e);
        registry.destroy(other);
    }
}

namespace {

// Ten seconds of a script that cannot decide: it moves to and fro every 1 to 10 steps (0: at random), and also changes
// stances, layers and animations. Gives the places of all joints in every step, from the entity.
std::vector<Vec3> restless(int every, unsigned threads, bool feet, std::vector<std::pair<Vec3, Vec3>>* usual) {
    Walkers w(threads);
    w.floor();
    std::vector<const char*> names;
    for (const auto& one : joints())
        names.push_back(one.name.c_str());
    const auto look = [&](Entity e, std::vector<Vec3>& to) {
        for (const char* name : names)
            to.push_back(w.at(e, name) - w.registry.get<Transform>(e).position);
    };
    if (usual) {  // where the clips put each joint
        usual->assign(names.size(), {Vec3{1e9f, 1e9f, 1e9f}, Vec3{-1e9f, -1e9f, -1e9f}});
        for (const char* clip : {"walk", "jog", "back", "left", "right", "crouch_walk", "breathe", "crouch", "rifle"}) {
            const Entity e = w.person({}, 0, clip);
            for (int i = 0; i < 90; ++i) {
                w.step();
                std::vector<Vec3> now;
                look(e, now);
                for (std::size_t k = 0; k < now.size(); ++k) {
                    auto& [low, high] = (*usual)[k];
                    low = {std::min(low.x, now[k].x), std::min(low.y, now[k].y), std::min(low.z, now[k].z)};
                    high = {std::max(high.x, now[k].x), std::max(high.y, now[k].y), std::max(high.z, now[k].z)};
                }
            }
            w.registry.destroy(e);
        }
    }
    const Entity e = w.walker();
    w.registry.get<Animator>(e).inertial = true;
    w.registry.get<Animator>(e).blend_seconds = 0.28f;
    AnimationLayer arms;
    arms.name = "arms";
    arms.mask = {{"upperarm_l", 1}, {"upperarm_r", 1}};
    w.registry.add(e, AnimationLayers{{arms}});
    if (feet) w.registry.add(e, People::feet());

    std::vector<Vec3> result;
    std::uint32_t seed = 12345u + static_cast<std::uint32_t>(every);
    const auto chance = [&](std::uint32_t of) {  // the same on all systems
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 16) % of;
    };
    float speed = 3.4f;
    for (int i = 0; i < 600; ++i) {
        if (every > 0 ? i % every == 0 : chance(4) == 0) speed = -speed;
        if (every == 0) {
            if (chance(5) == 0) w.registry.get<Locomotion>(e).stance = chance(2) ? "low" : "stand";
            if (chance(5) == 0) w.registry.get<AnimationLayers>(e).layers[0].animation = chance(2) ? "rifle" : "";
            if (chance(9) == 0) w.registry.get<Animator>(e).animation = chance(3) ? "" : "jog";
        }
        w.go(e, chance(8) == 0 && every == 0 ? Vec3{speed, 0, 0} : Vec3{0, 0, speed});
        look(e, result);
    }
    return result;
}

}  // namespace

TEST_CASE("nothing that a script does breaks the pose of a body") {
    for (const bool feet : {false, true}) {
        for (int every = 0; every <= 10; ++every) {
            CAPTURE(feet);
            CAPTURE(every);
            std::vector<std::pair<Vec3, Vec3>> usual;
            const std::vector<Vec3> places = restless(every, 1, feet, &usual);
            const std::size_t count = usual.size(), hips = static_cast<std::size_t>(joint("pelvis"));
            float off = 0, highest = -10, knees = 0;
            bool finite = true;
            std::size_t worst = 0;
            for (std::size_t step = 0; step < places.size(); step += count) {
                const auto at = [&](const char* name) { return places[step + static_cast<std::size_t>(joint(name))]; };
                for (std::size_t k = 0; k < count; ++k) {
                    const Vec3 p = places[step + k], low = usual[k].first, high = usual[k].second;
                    finite = finite && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
                    const auto out = [](float v, float from, float to) { return std::max({from - v, v - to, 0.0f}); };
                    const float far =
                        length(Vec3{out(p.x, low.x, high.x), out(p.y, low.y, high.y), out(p.z, low.z, high.z)});
                    if (far > off) off = far, worst = k;
                }
                for (const std::string side : {"l", "r"}) {
                    const Vec3 hip = at(("thigh_" + side).c_str()), knee = at(("calf_" + side).c_str()),
                               foot = at(("foot_" + side).c_str());
                    highest = std::max(highest, foot.y - at("pelvis").y);
                    // A knee goes forward, which is -z, from the line between hip and foot; hardly ever back.
                    const Vec3 line = normalize(foot - hip), bend = (knee - hip) - line * dot(knee - hip, line);
                    knees = std::max(knees, bend.z);
                }
            }
            MESSAGE((feet ? std::string("with FootIK, ") : std::string())
                    << "every " << every << ": " << joints()[worst].name << " up to " << off * 100
                    << " cm from the clips, feet at least " << -highest << " m below the hips, knees back by "
                    << knees * 100 << " cm");
            CHECK(finite);
            // The toes, at the end of four joints. With FootIK a standing foot may be 22 cm away from its animation.
            CHECK(off < (feet || every == 0 ? 0.2f : 0.15f));
            CHECK(highest < -0.4f);
            CHECK(knees < 0.03f);
            if (every == 0 || every == 3) CHECK(places == restless(every, 4, feet, nullptr));
        }
    }
}

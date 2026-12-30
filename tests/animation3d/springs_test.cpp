// The component SpringBones.
#include "people.hpp"

using namespace person;

namespace {

constexpr const char* kScarf[] = {"scarf_1", "scarf_2", "scarf_3", "scarf_4"};

SpringBones scarf(float stiffness = 0, float damping = 0.03f) {
    SpringBones springs;
    springs.chains.resize(1);
    springs.chains[0].root = "scarf_1";
    springs.chains[0].stiffness = stiffness;
    springs.chains[0].damping = damping;
    springs.chains[0].max_angle = 180;
    return springs;
}

struct Hanging : People {
    Vec3 blows;
    Hanging() {
        AnimationSurroundings around;
        around.wind = [this](Vec3) { return blows; };
        system.set_surroundings(around);
    }
    std::vector<Vec3> points(Entity e) const {
        std::vector<Vec3> p;
        for (const char* node : kScarf)
            p.push_back(at(e, node));
        return p;
    }
    // Of the points below the first one, for one kilogram each, from their lowest places.
    float energy(const std::vector<Vec3>& now, const std::vector<Vec3>& before) const {
        float sum = 0;
        for (std::size_t i = 1; i < now.size(); ++i) {
            const Vec3 speed = (now[i] - before[i]) / kStep;
            sum += 0.5f * dot(speed, speed) + 9.81f * (now[i].y + before[i].y) * 0.5f;
        }
        return sum;
    }
};

}  // namespace

TEST_CASE_FIXTURE(Hanging, "a chain hangs down, swings, and comes to rest: its energy falls") {
    const Entity e = person();
    registry.add(e, scarf());
    blows = {12, 0, 0};
    step(90);
    CHECK(at(e, "scarf_4").x > 0.12f);  // blown to the side
    blows = {};
    std::vector<Vec3> last = points(e);
    std::vector<float> each_half;
    float most = -1e9f;
    for (int i = 0; i < 60 * 12; ++i) {
        step();
        const std::vector<Vec3> now = points(e);
        const float energy_now = energy(now, last);
        if (i > 0) most = std::max(most, energy_now);
        last = now;
        for (std::size_t k = 1; k < now.size(); ++k) {  // bones keep their lengths
            const float length_at_rest = length(joints()[24 + k].at - joints()[23 + k].at);
            CHECK(length(now[k] - now[k - 1]) == doctest::Approx(length_at_rest).epsilon(0.002));
        }
        if (i % 30 == 29) {
            each_half.push_back(most);
            most = -1e9f;
        }
    }
    MESSAGE("energy after " << each_half[0] << ", " << each_half[4] << ", " << each_half.back());
    for (std::size_t i = 1; i < each_half.size(); ++i)
        CHECK(each_half[i] <= each_half[i - 1] + 0.002f);
    CHECK(each_half.front() - each_half.back() > 0.05f);
    // Straight down below the first joint.
    for (int k = 1; k < 4; ++k)
        CHECK(near(last[static_cast<std::size_t>(k)] * Vec3{1, 0, 1}, last[0] * Vec3{1, 0, 1}, 0.01f));
}

TEST_CASE_FIXTURE(Hanging, "stiffness holds the shape of the animation, and weight 0 is the animation") {
    const Entity e = person(), animated = person({4, 0, 0});
    const auto off = [&] { return length(at(e, "scarf_4") + Vec3{4, 0, 0} - at(animated, "scarf_4")); };
    float before = 1;
    for (const float stiffness : {0.02f, 0.1f, 0.4f, 1.0f}) {
        registry.add(e, scarf(stiffness));
        step(240);
        CHECK(off() < before);
        before = off();
    }
    CHECK(before < 1e-3f);
    registry.add(e, scarf(0));
    registry.get<SpringBones>(e).weight = 0;
    step(5);
    CHECK(off() < 1e-5f);
}

TEST_CASE_FIXTURE(Hanging, "a chain stays outside of the body, and within its angle") {
    const Entity e = person();
    SpringBones springs = scarf(0.02f, 0.1f);
    springs.chains[0].radius = 0.02f;
    springs.colliders.resize(1);
    springs.colliders[0].node = "spine_02";
    springs.colliders[0].to_node = "spine_03";
    springs.colliders[0].radius = 0.1f;
    registry.add(e, springs);
    blows = {0, 0, -25};  // from behind, into the back
    for (int i = 0; i < 200; ++i) {
        registry.get<Transform>(e).rotation.y = 40 * std::sin(static_cast<float>(i) * 0.1f);
        blows = rotate(Quat::from_euler(registry.get<Transform>(e).rotation), {0, 0, -25});
        step();
        const Vec3 a = at(e, "spine_02"), b = at(e, "spine_03");
        for (const char* node : {"scarf_3", "scarf_4"}) {
            const Vec3 p = at(e, node), line = b - a;
            const Vec3 nearest = a + line * std::clamp(dot(p - a, line) / dot(line, line), 0.0f, 1.0f);
            if (i > 5) CHECK(length(p - nearest) > 0.115f);
        }
    }
    // No collider: only the angle limits it.
    springs.colliders.clear();
    springs.chains[0].max_angle = 25;
    registry.add(e, springs);
    registry.get<Transform>(e).rotation = {};
    blows = {40, 0, 0};
    step(200);
    const Vec3 bone = normalize(at(e, "scarf_2") - at(e, "scarf_1")),
               rest = normalize(joints()[25].at - joints()[24].at);
    const float angle = to_degrees(std::acos(dot(bone, rest)));
    CHECK(angle > 15);
    CHECK(angle < 25.5f);
}

TEST_CASE_FIXTURE(Hanging, "movement of the body, jumps, and how much of it is felt") {
    const Entity loose = person(), calm = person({5, 0, 0});
    SpringBones springs = scarf(0.02f, 0.05f);
    registry.add(loose, springs);
    springs.chains[0].inertia = 0;
    registry.add(calm, springs);
    step(200);
    const Vec3 still = at(calm, "scarf_4") - at(calm, "scarf_1");
    float most_loose = 0, most_calm = 0;
    for (int i = 0; i < 60; ++i) {
        for (const Entity e : {loose, calm})
            registry.get<Transform>(e).position.z -= 0.07f;
        step();
        most_loose = std::max(most_loose, length(at(loose, "scarf_4") - at(loose, "scarf_1") - still));
        most_calm = std::max(most_calm, length(at(calm, "scarf_4") - at(calm, "scarf_1") - still));
    }
    CHECK(most_loose > 0.1f);
    CHECK(most_calm < 0.01f);
    // Put somewhere else: the chain goes along, as if nothing had happened.
    step(200);
    const Vec3 hangs = at(loose, "scarf_4") - at(loose, "scarf_1");
    registry.get<Transform>(loose).position = {100, 20, -50};
    step();
    CHECK(near(at(loose, "scarf_4") - at(loose, "scarf_1"), hangs, 0.02f));
}

TEST_CASE_FIXTURE(Hanging, "chains that are joined keep their distances") {
    // Two chains side by side, made from the same person: arms that hang.
    const Entity e = person();
    SpringBones cloth;
    cloth.chains.resize(2);
    cloth.chains[0].root = "upperarm_l";
    cloth.chains[1].root = "upperarm_r";
    for (SpringChain& chain : cloth.chains) {
        chain.stiffness = 0.01f;
        chain.max_angle = 180;
    }
    cloth.chains[1].linked = true;
    registry.add(e, cloth);
    const Entity free = person({5, 0, 0});
    cloth.chains[1].linked = false;
    registry.add(free, cloth);
    // Wind that blows only on one half of the world.
    AnimationSurroundings around;
    around.wind = [](Vec3 at) { return at.x < 0 || (at.x > 2.5f && at.x < 5) ? Vec3{-25, 0, 0} : Vec3{}; };
    system.set_surroundings(around);
    step(120);
    const float joined = at(e, "hand_r").x - at(e, "hand_l").x, apart = at(free, "hand_r").x - at(free, "hand_l").x;
    const float rest = joints()[15].at.x - joints()[12].at.x;
    CHECK(apart > rest * 1.25f);
    CHECK(joined < rest * 1.08f);
    CHECK(at(e, "hand_r").x < at(free, "hand_r").x - 5 - 0.02f);  // pulled along
}

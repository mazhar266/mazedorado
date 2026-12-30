// The Lua functions for bodies on top of animations: movement, layers, hands, eyes, aiming, faces.
#ifdef MAZE_ENABLE_3D
#include "../animation3d/person.hpp"
#include "world_3d.hpp"

#include <doctest/doctest.h>

using namespace maze;
using namespace maze::test;

namespace {

// A person called "hero" with everything, made by a script as a game would do it.
struct Hero : World3 {
    std::shared_ptr<const AssetSlot> kept;
    Hero() {
        person::Writer w;
        w.animation("idle", 0, [](float) { return person::standing(); });
        w.animation("walk", 1, [](float t) { return person::walking(t, 1, 1, 0); });
        w.animation("kick", 0.5f, [](float t) {
            person::Moment m = person::standing();
            m.turned["spine_02"] = Quat::from_euler({-40 * t, 0, 0});
            return m;
        });
        const Bytes data = w.glb();
        std::ofstream(dir / "person.glb", std::ios::binary)
            .write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        REQUIRE(assets.add_entry({AssetId("models/person"), "model", "person.glb", Json::object()}).ok());
        kept = assets.preload(AssetId("models/person"));
        assets.wait_all();
        actor("hero", R"(
            local T = {}
            function T:on_animation_event(name, animation) self.steps = (self.steps or "") .. name .. " " end
            function T:on_animation_end(animation) self.ended = animation end
            return T)");
        lua(R"(
            local e = maze.find("hero")
            maze.state.e = e
            e:add("Model", { model = "models/person" })
            e:add("Animator", { inertial = true })
            e:add("Locomotion", { feet = { "foot_l", "foot_r" }, stances = {
                { name = "stand", idle = "idle", moves = { { animation = "walk" } } },
                { name = "low", idle = "idle" } } })
            e:add("AnimationLayers", { layers = {
                { name = "upper", mask = { { node = "spine_01", weight = 0.5 }, { node = "head" } } },
                { name = "recoil", additive = true } } })
            e:add("Aim", { chain = { { node = "spine_02", share = 0.4 }, { node = "spine_03" } } })
            e:add("LookAt", { chain = { { node = "head", max_yaw = 70 } }, eyes = { "eye_l", "eye_r" }, seconds = 0.1 })
            e:add("Face", { shapes = { { name = "open", nodes = { { node = "jaw", rotation = { -20, 0, 0 } } } } },
                            mouth = "open", blink_seconds = 0, eye_motion = 0 })
        )");
        step3();
    }
    Vec3 at(const char* node) { return animations->node_world_pose(find_by_name(registry, "hero"), node)->position; }
    template <class T> T& part() { return registry.get<T>(find_by_name(registry, "hero")); }
};

}  // namespace

TEST_CASE_FIXTURE(Hero, "motion in Lua: components with lists") {
    lua(R"(
        local e = maze.state.e
        local layers = e:get("AnimationLayers", "layers")
        assert(#layers == 2 and layers[1].name == "upper" and layers[1].mask[1].weight == 0.5)
        assert(layers[1].mask[2].weight == nil and layers[2].additive == true)  -- what has its default is left out
        layers[2].weight = 0.25
        e:set("AnimationLayers", { layers = layers })                           -- can be given back
        assert(e:get("AnimationLayers", "layers")[2].weight == 0.25)
        assert(#e:get("Locomotion").stances == 2)
    )");
    lua(R"(
        local e = maze.state.e
        e:add("SpringBones", { chains = { { root = "scarf_1", stiffness = 0.2 } } })
        assert(e:get("SpringBones", "chains")[1].stiffness == 0.2)
        assert(e:get("SpringBones").colliders == nil)                           -- an empty list
        e:set("SpringBones", { chains = {} })
    )");
    fails(R"(maze.state.e:set("AnimationLayers", { layers = { { name = "a" }, { nam = "b" } } }))",
          "AnimationLayers.layers[1]: unknown field \"nam\"");
    fails(R"(maze.state.e:set("AnimationLayers", { layers = { { weight = 2 } } }))",
          "AnimationLayers.layers[0].weight: must be at most 1, got 2");
    fails(R"(maze.state.e:set("AnimationLayers", { layers = "upper" }))", "expected a list of objects");
}

TEST_CASE_FIXTURE(Hero, "motion in Lua: walking") {
    lua(R"(
        local e = maze.state.e
        local speed, direction = e:animation_speed("walk")
        assert(math.abs(speed - 1) < 0.05 and math.abs(direction) < 2)
        assert(e:animation_speed("idle") == nil)
        assert(e:stance() == "stand")
        e:set_movement(0, -1)
    )");
    step3(130);
    CHECK(part<Locomotion>().given);
    lua(R"(
        local e = maze.state.e
        local steps = e:script().steps
        assert(steps:find("step_left step_right step_left"), steps)
        e:play("kick", { loop = false, hold = false, fade = 0.1 })
    )");
    step3(60);
    CHECK(part<Animator>().animation.empty());
    lua(R"(
        local e = maze.state.e
        assert(e:script().ended == "kick")
        e:play("idle")
        e:stop_animation(0.2)
        assert(e:get("Animator", "animation") == "")
        e:set_movement()
        e:set_stance("low", 0.1)
        assert(e:stance() == "low")
    )");
    CHECK_FALSE(part<Locomotion>().given);
    fails("maze.state.e:set_stance('fly')", "entity \"hero\" has no stance \"fly\", it has: stand low");
    fails("maze.state.e:set_movement(1)", "entity:set_movement: argument 2 (z)");
    fails("maze.state.e:animation_speed('fly')", "has no animation \"fly\"");
}

TEST_CASE_FIXTURE(Hero, "motion in Lua: layers") {
    lua(R"(maze.state.e:play_layer("recoil", "kick", { loop = false, hold = true, fade = 0 }))");
    step3(40);
    CHECK(rotate(animations->node_world_pose(find_by_name(registry, "hero"), "spine_02")->rotation *
                     conjugate(person::axes(person::joint("spine_02"))),
                 {0, 1, 0})
              .z < -0.3f);
    lua(R"(
        local e = maze.state.e
        e:set_layer_weight("recoil", 0.5)
        assert(e:get("AnimationLayers").layers[2].weight == 0.5)
        e:stop_layer("recoil", 0.1)
        e:play_layer("upper", "idle", { weight = 0.7, speed = 2, restart = true })
    )");
    step3(20);
    CHECK(part<AnimationLayers>().layers[0].weight == 0.7f);
    CHECK(part<AnimationLayers>().layers[1].animation.empty());
    fails("maze.state.e:play_layer('lower', 'idle')", "entity \"hero\" has no layer \"lower\", it has: upper recoil");
    fails("maze.state.e:play_layer('upper', 'fly')", "has no animation \"fly\"");
    fails("maze.state.e:play_layer('upper', 'idle', { weight = 3 })", "options.weight must be from 0 to 1");
    fails("maze.state.e:set_layer_weight('upper', -1)", "weight must be from 0 to 1");
    fails("maze.state.e:stop_layer('upper', -1)", "seconds must not be negative");
}

TEST_CASE_FIXTURE(Hero, "motion in Lua: hands") {
    lua(R"(
        local e = maze.state.e
        maze.state.cup = maze.create({ name = "cup", components = { Transform = { position = { -0.3, 1.2, -0.3 } } } })
        e:hold("hand_l", { target = maze.state.cup, y = 0.1, seconds = 0.1 })
        e:hold("hand_r", { world = true, x = 0.3, y = 1.3, z = -0.35, pole_x = 1, seconds = 0 })
    )");
    step3(12);
    CHECK(length(at("hand_l") - Vec3{-0.3f, 1.3f, -0.3f}) < 1e-3f);
    CHECK(length(at("hand_r") - Vec3{0.3f, 1.3f, -0.35f}) < 1e-3f);
    lua(R"(
        local e = maze.state.e
        e:let_go("hand_l")
        e:let_go("hand_r", 0.5)
        e:hold("hand_l", { node = "head", z = -0.2, turn = false })  -- of the same body
    )");
    step3(40);
    CHECK(length(at("hand_l") - at("head")) == doctest::Approx(0.2f).epsilon(0.01));
    CHECK(part<HandIK>().hands.size() == 2);
    fails("maze.state.e:hold('paw', {})", "the model of entity \"hero\" has no node \"paw\"");
    fails("maze.state.e:hold('hand_l', { world = true, node = 'head' })",
          "options.world does not go with target and node");
    fails("maze.state.cup:hold('hand_l', {})", "entity \"cup\" has no Animator");
    lua("maze.state.cup:let_go('hand_l')");  // nothing to do
}

TEST_CASE_FIXTURE(Hero, "motion in Lua: eyes and aiming") {
    lua(R"(maze.state.e:watch(-2, 1.6, -2))");
    step3(40);
    const auto looks = [&](const char* node) {
        return rotate(animations->node_world_pose(find_by_name(registry, "hero"), node)->rotation *
                          conjugate(person::axes(person::joint(node))),
                      {0, 0, -1});
    };
    CHECK(dot(looks("eye_l"), normalize(Vec3{-2, 1.6f, -2} - at("eye_l"))) > 0.9999f);
    lua(R"(
        local e = maze.state.e
        maze.state.ball = maze.create({ name = "ball", components = { Transform = { position = { 2, 1, -2 } } } })
        e:watch(maze.state.ball, { y = 0.5, seconds = 0.15 })
        e:aim(30, 10)
    )");
    step3(40);
    CHECK(dot(looks("eye_l"), normalize(Vec3{2, 1.5f, -2} - at("eye_l"))) > 0.9999f);
    CHECK(dot(looks("spine_03"), rotate(Quat::from_euler({10, 30, 0}), {0, 0, -1})) > 0.999f);
    lua(R"(
        local e = maze.state.e
        e:stop_watching()
        e:set_rotation(0, 90, 0)
        e:aim_at(-10, 1.32, -5, { seconds = 0.05 })
    )");
    step3(60);
    CHECK(dot(looks("spine_03"), normalize(Vec3{-10, 1.32f, -5} - Vec3{0, 1.32f, 0})) > 0.999f);
    lua("maze.state.e:stop_aiming(0)");
    step3(3);
    CHECK(dot(looks("spine_03"), {-1, 0, 0}) > 0.999f);
    CHECK(dot(looks("eye_l"), {-1, 0, 0}) > 0.999f);
    fails("maze.state.e:watch('ball')", "argument 1 (target)");
    fails("maze.state.e:watch(1, 2)", "argument 3 (z)");
    fails("maze.state.e:aim(1)", "argument 2 (pitch)");
    fails("maze.state.e:aim(1, 2, { weigth = 1 })", "unknown key \"weigth\"");
}

TEST_CASE_FIXTURE(Hero, "motion in Lua: faces") {
    lua(R"(
        local e = maze.state.e
        e:set_expression("open", 1, 0.1)
        e:blink()
        e:speak(12345)
    )");
    CHECK(part<Face>().blink_now);
    CHECK(part<Face>().voice == 12345);
    step3(20);
    CHECK(part<Face>().voice == 0);  // nobody knows this voice
    const auto jaw = animations->node_world_pose(find_by_name(registry, "hero"), "jaw")->rotation;
    CHECK(std::abs(dot(jaw * conjugate(person::axes(person::joint("jaw"))), Quat::from_euler({-20, 0, 0}))) > 0.9999f);
    lua("maze.state.e:speak() assert(maze.audio.level(5) == 0)");
    fails("maze.state.e:set_expression('smile', 1)",
          "the face of entity \"hero\" has no shape \"smile\", it has: open");
    fails("maze.state.e:set_expression('open', 2)", "weight must be from 0 to 1");
    fails("maze.state.e:speak('hello')", "a voice from maze.audio.play");
    fails("maze.audio.level('hello')", "a voice from maze.audio.play");
}
#endif

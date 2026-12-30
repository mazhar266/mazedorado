// --draw-every in a 3D game: everything but the picture is the same.
#include <fstream>

#include "../animation3d/person.hpp"
#include "../support/glb_writer.hpp"
#include "../support/replay_states.hpp"
#include "../support/temp_dir.hpp"
#include "support.hpp"

using namespace test;

namespace {

// Uses everything that could notice drawing: a model and pictures that are only named by a prefab from a script,
// animation, the camera, particles, the mouse, contacts and a scene change.
void write_game(const TempDir& dir) {
    GlbWriter w;
    const int positions = w.accessor("VEC3", std::vector<float>{0, 0, 0, 1, 0, 0, 0, 1, 0});
    w.json["accessors"][positions]["min"] = {0, 0, 0};
    w.json["accessors"][positions]["max"] = {1, 1, 0};
    const int node = w.mesh({{"POSITION", positions}});
    w.json["nodes"][node]["name"] = "hand";
    w.add("animations", {{"name", "wave"},
                         {"samplers",
                          {{{"input", w.accessor("SCALAR", std::vector<float>{0, 1})},
                            {"output", w.accessor("VEC3", std::vector<float>{0, 0, 0, 3, 0, 0})}}}},
                         {"channels", {{{"sampler", 0}, {"target", {{"node", node}, {"path", "translation"}}}}}}});
    w.json["scenes"] = {{{"nodes", {node}}}};
    w.json["scene"] = 0;
    const Bytes data = w.glb();
    std::ofstream(dir / "hand.glb", std::ios::binary)
        .write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));

    dir.write("project.json", R"({"version": 2, "dimension": "3d", "name": "Draw", "id": "draw",
        "start_scene": "scenes/one", "window": {"width": 160, "height": 90}, "graphics": {"quality": "low"},
        "input": {"actions": {"jump": ["key:space"]}, "axes": {"x": {"negative": ["key:a"], "positive": ["key:d"]}}}})");
    dir.write("assets.json", R"({"version": 1, "assets": [
        {"id": "scenes/one", "type": "scene", "path": "one.json"}, {"id": "scenes/two", "type": "scene", "path": "two.json"},
        {"id": "scripts/hero", "type": "script", "path": "hero.lua"},
        {"id": "prefabs/hand", "type": "prefab", "path": "hand.json"},
        {"id": "models/hand", "type": "model", "path": "hand.glb"},
        {"id": "materials/red", "type": "material", "path": "red.json"}]})");
    dir.write("red.json", R"({"version": 1, "base_color": [255, 0, 0, 255]})");
    dir.write("hand.json", R"({"version": 2, "name": "hand", "components": {"Transform": {},
        "MeshRenderer": {"model": "models/hand", "materials": ["materials/red"]}}})");
    const std::string entities = R"(
        {"name": "floor", "components": {"Transform": {"position": [0, -0.5, 0], "scale": [30, 1, 30]},
            "MeshRenderer": {"shape": "box"}, "Collider3D": {}}},
        {"name": "sun", "components": {"Transform": {"rotation": [-50, 30, 0]}, "DirectionalLight": {}}},
        {"name": "ball", "components": {"Transform": {"position": [1.2, 3, 0]}, "MeshRenderer": {"shape": "sphere"},
            "Collider3D": {"shape": "sphere", "restitution": 0.6}, "RigidBody3D": {}, "ParticleEmitter3D": {}}},
        {"name": "hero", "id": "hero", "components": {"Transform": {}, "CharacterController3D": {},
            "Script": {"script": "scripts/hero"}}},
        {"name": "camera", "parent": "hero", "components": {"Transform": {"position": [0, 2, 6]}, "Camera3D": {}}},
        {"name": "label", "components": {"Transform": {"position": [80, 20, 0]}, "Shape": {"size": [20, 4]}}}]})";
    for (const char* name : {"one.json", "two.json"})
        dir.write(name, R"({"version": 2, "dimension": "3d", "entities": [)" + entities);
    dir.write("hero.lua", R"(
        local Hero = {}
        function Hero:on_start() self.step = 0 end
        function Hero:on_update(dt)
            self.step = self.step + 1
            local dx = maze.input.mouse_motion()
            self.entity:turn(0, 1, 0, -dx * 0.2)
            local _, y = self.entity:velocity()
            if maze.input.pressed("jump") and self.entity:on_ground() then y = 5 end
            self.entity:set_velocity(maze.input.axis("x") * 3, y, 0)
            if self.step == 10 then self.hand = maze.spawn("prefabs/hand", { x = -1 }) end
            -- When is the model there? Drawing asks for it first; nothing else does before these lines.
            if self.hand and self.step > 10 and self.step < 60 then
                local x = self.hand:node_position("hand")
                print(self.step, "node", x, self.hand:animation_length("wave"), maze.scene.loading())
                if self.step == 14 then self.hand:add("Animator", { animation = "wave" }) end
            end
            local sx, sy = maze.camera.to_screen(1, 1, -2)
            print(self.step, sx, sy)
            if self.step == 70 and maze.scene.current() == "scenes/one" then maze.scene.load("scenes/two") end
        end
        function Hero:on_contact_begin(other, c) print("touch", other:name(), c.x, c.speed) end
        return Hero)");
}

}  // namespace

TEST_CASE("engine: a 3D game runs the same with less drawing, and without") {
    const TempDir dir;
    write_game(dir);
    const Json input =
        Json::parse(R"([{"frame": 5, "binding": "key:d", "value": 1}, {"frame": 40, "binding": "key:d", "value": 0},
        {"frame": 20, "binding": "mouse:motion_x", "value": 90}, {"frame": 45, "binding": "key:space", "value": 1},
        {"frame": 100, "binding": "key:d", "value": 1}, {"frame": 105, "binding": "mouse:motion_x", "value": -40}])");
    const ReplayStates drawn = replay_states(dir.path(), input, 150, 1);
    CHECK(drawn.script_errors == 0);
    const auto logged = [&](std::string_view text) {
        return std::any_of(drawn.log.begin(), drawn.log.end(),
                           [&](const std::string& line) { return line.find(text) != std::string::npos; });
    };
    CHECK(logged("11 node "));
    CHECK_FALSE(logged("11 node nil"));  // the drawing of the step before has loaded it
    CHECK(drawn.frames.back().find("scenes/two") != std::string::npos);
    check_same_states(drawn, replay_states(dir.path(), input, 150, 0));
    check_same_states(drawn, replay_states(dir.path(), input, 150, 4));
}

namespace {

// A person with every component of maze/animation3d/motion.hpp goes over a step, holds and looks
// at things.
void write_people(const TempDir& dir) {
    person::Writer w;
    const auto turned = [](const char* joint, Vec3 degrees) {
        person::Moment m = person::standing();
        m.turned[joint] = Quat::from_euler(degrees);
        return m;
    };
    w.animation("idle", 1, [](float) { return person::standing(); });
    w.animation("walk", 1, [](float t) { return person::walking(t, 1.0f, 1, 0); });
    w.animation("wave", 0.5f, [&](float t) { return turned("upperarm_r", {0, 0, 90 * t}); });
    w.animation("open", 0, [&](float) { return turned("jaw", {-15, 0, 0}); }, {"jaw"});
    const int positions = w.accessor("VEC3", std::vector<float>{-0.2f, 1, 0, 0.2f, 1, 0, 0, 1.5f, 0});
    w.json["accessors"][positions]["min"] = {-0.2f, 1, 0};
    w.json["accessors"][positions]["max"] = {0.2f, 1.5f, 0};
    w.json["scenes"] = {{{"nodes", {0, w.mesh({{"POSITION", positions}})}}}};
    w.json["scene"] = 0;
    const Bytes data = w.glb();
    std::ofstream(dir / "person.glb", std::ios::binary)
        .write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));

    dir.write("project.json", R"({"version": 2, "dimension": "3d", "name": "People", "id": "people",
        "start_scene": "scenes/one", "window": {"width": 160, "height": 90}, "graphics": {"quality": "low"},
        "input": {"actions": {}, "axes": {"x": {"negative": ["key:a"], "positive": ["key:d"]}}}})");
    dir.write("assets.json", R"({"version": 1, "assets": [
        {"id": "scenes/one", "type": "scene", "path": "one.json"},
        {"id": "scripts/walker", "type": "script", "path": "walker.lua"},
        {"id": "models/person", "type": "model", "path": "person.glb"}]})");
    dir.write("one.json", R"({"version": 2, "dimension": "3d", "entities": [
        {"components": {"Transform": {"position": [0, -0.5, 0], "scale": [30, 1, 30]}, "MeshRenderer": {"shape": "box"},
            "Collider3D": {}}},
        {"components": {"Transform": {"position": [0, 0.07, -2.5], "scale": [2, 0.14, 2]},
            "MeshRenderer": {"shape": "box"}, "Collider3D": {}}},
        {"components": {"DirectionalLight": {}}},
        {"components": {"Weather": {"wind_speed": 6}}},
        {"name": "thing", "components": {"Transform": {"position": [-0.4, 1.4, -4]}, "MeshRenderer": {"shape": "sphere"}}},
        {"components": {"Transform": {"position": [0, 1.5, 5]}, "Camera3D": {}}},
        {"name": "hero", "id": "hero", "components": {"Transform": {}, "CharacterController3D": {},
            "Script": {"script": "scripts/walker"}}},
        {"name": "body", "parent": "hero", "components": {"Transform": {}, "MeshRenderer": {"model": "models/person"},
            "Animator": {"inertial": true},
            "Locomotion": {"feet": ["foot_l", "foot_r"], "stances": [{"idle": "idle", "moves": [{"animation": "walk"}]}]},
            "AnimationLayers": {"layers": [{"name": "arm", "additive": true, "mask": [{"node": "upperarm_r"}]}]},
            "FootIK": {"feet": ["foot_l", "foot_r"], "toes": ["ball_l", "ball_r"]},
            "HandIK": {"hands": [{"hand": "hand_l"}]},
            "Aim": {"chain": [{"node": "spine_02", "share": 0.5}, {"node": "spine_03"}]},
            "LookAt": {"chain": [{"node": "neck", "share": 0.5}, {"node": "head"}], "eyes": ["eye_l", "eye_r"]},
            "Face": {"shapes": [{"name": "open", "animation": "open"}], "mouth": "open", "blink": "open"},
            "SpringBones": {"chains": [{"root": "scarf_1"}], "colliders": [{"node": "spine_03", "radius": 0.12}]}}}]})");
    dir.write("walker.lua", R"(
        local Walker = {}
        function Walker:on_start() self.step, self.body, self.places = 0, maze.find("body"), {} end
        function Walker:on_update(dt)
            self.step = self.step + 1
            local _, y = self.entity:velocity()
            self.entity:set_velocity(maze.input.axis("x") * 0.6, y, self.step < 150 and -1.0 or 0)
            if self.step == 20 then self.body:watch(maze.find("thing")) end
            if self.step == 40 then self.body:play_layer("arm", "wave", { loop = false }) end
            if self.step == 60 then self.body:hold("hand_l", { world = true, x = -0.3, y = 1.2, z = -2 }) end
            if self.step == 80 then self.body:aim(20, 10) end
            if self.step == 100 then self.body:let_go("hand_l") self.body:set_expression("open", 0.5) end
        end
        function Walker:on_late_update()
            if self.step % 3 ~= 0 then return end
            for _, node in ipairs { "foot_l", "ball_r", "pelvis", "hand_l", "hand_r", "eye_l", "scarf_4" } do
                local x, y, z = self.body:node_position(node)
                self.places[#self.places + 1] = x and string.format("%.7g %.7g %.7g", x, y, z) or "nothing"
            end
            -- Few and long lines: the log keeps a thousand.
            if self.step % 48 == 0 then
                print(self.step, table.concat(self.places, " "))
                self.places = {}
            end
        end
        return Walker)");
}

}  // namespace

TEST_CASE("engine: people move the same with less drawing, and without") {
    const TempDir dir;
    write_people(dir);
    const Json input = Json::parse(
        R"([{"frame": 70, "binding": "key:d", "value": 1}, {"frame": 120, "binding": "key:d", "value": 0}])");
    const ReplayStates drawn = replay_states(dir.path(), input, 200, 1);
    CHECK(drawn.script_errors == 0);
    CHECK(std::none_of(drawn.log.begin() + static_cast<std::ptrdiff_t>(drawn.log.size() / 2), drawn.log.end(),
                       [](const std::string& line) { return line.find("nothing") != std::string::npos; }));
    check_same_states(drawn, replay_states(dir.path(), input, 200, 0));
    check_same_states(drawn, replay_states(dir.path(), input, 200, 5));
}

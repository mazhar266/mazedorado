// The API in 3D scenes, with the real physics and animation.
#ifdef MAZE_ENABLE_3D
#include "world_3d.hpp"

#include <chrono>
#include <cmath>

#include <sol/sol.hpp>

#include "maze/core/log.hpp"
#include "maze/core/path.hpp"
#include "maze/platform/files.hpp"

using namespace maze;
using maze::test::World3;

namespace {

const char* const kFloor = R"({"name": "floor", "components": {"Transform": {"position": [0, -0.5, 0]},
    "Collider3D": {"size": [100, 1, 100], "layer": "ground"}}})";

std::string near(const std::string& code) { return std::string(maze::test::kNear) + code; }

// The code block of docs/lua-api.md that starts with this line.
std::string documented(const std::string& first_line) {
    const auto text = read_text((path_from_utf8(MAZE_TEST_DATA_DIR) / "../../../docs/lua-api.md").lexically_normal());
    REQUIRE(text.ok());
    const std::string start = "```lua\n" + first_line + "\n";
    const std::size_t begin = text.value().find(start);
    REQUIRE_MESSAGE(begin != std::string::npos, first_line);
    const std::size_t end = text.value().find("```", begin + start.size());
    return text.value().substr(begin + 7, end - begin - 7);
}

}  // namespace

TEST_CASE("3D: transform") {
    World3 w;
    w.lua(near(R"(
        local e = maze.create({ name = "e", components = { Transform = { position = { 1, 2, 3 }, rotation = { 10, 20, 30 } } } })
        local x, y, z = e:position(); near("position", x, y, z, 1, 2, 3)
        e:set_position(4, 5, 6); x, y, z = e:position(); near("set_position", x, y, z, 4, 5, 6)
        e:teleport(7, 8, 9); x, y, z = e:position(); near("teleport", x, y, z, 7, 8, 9)
        x, y, z = e:rotation(); near("rotation", x, y, z, 10, 20, 30)
        e:set_rotation(1, 2, 3); x, y, z = e:rotation(); near("set_rotation", x, y, z, 1, 2, 3)
        x, y, z = e:scale(); near("scale", x, y, z, 1, 1, 1)
        e:set_scale(2, 3, 4); x, y, z = e:scale(); near("set_scale", x, y, z, 2, 3, 4)

        -- A child of a parent that is turned to the left.
        e:set_position(10, 0, 0); e:set_rotation(0, 90, 0); e:set_scale(1, 1, 1)
        local c = maze.create({ parent = e, components = { Transform = { position = { 0, 0, -2 } } } })
        x, y, z = c:world_position(); near("world_position", x, y, z, 8, 0, 0)
        x, y, z = c:world_rotation(); near("world_rotation", x, y, z, 0, 90, 0)
        c:set_world_position(10, 1, -5); x, y, z = c:position(); near("set_world_position", x, y, z, 5, 1, 0)
        c:set_world_rotation(0, 0, 0); x, y, z = c:rotation(); near("set_world_rotation", x, y, z, 0, -90, 0)
        x, y, z = c:position(); near("the position stays", x, y, z, 5, 1, 0)
        e:set_scale(2, 2, 2); x, y, z = c:world_scale(); near("world_scale", x, y, z, 2, 2, 2)
        e:set_scale(1, 1, 1)

        x, y, z = e:forward(); near("forward", x, y, z, -1, 0, 0)
        x, y, z = e:right(); near("right", x, y, z, 0, 0, -1)
        x, y, z = e:up(); near("up", x, y, z, 0, 1, 0)
        x, y, z = e:to_world(0, 1, -3); near("to_world", x, y, z, 7, 1, 0)
        x, y, z = e:to_local(7, 1, 0); near("to_local", x, y, z, 0, 1, -3)

        c:set_parent(nil); x, y, z = c:position(); near("keeps its place", x, y, z, 10, 1, -5)
    )"));
    w.lua("maze.state.e = maze.find('e')");
    w.fails("maze.state.e:set_position(1, 2)", "entity:set_position: argument 3 (z) must be a number, got nothing");
    w.fails("maze.state.e:teleport(1, 2)", "entity:teleport: argument 3 (z)");
    w.fails("maze.state.e:set_rotation(90)", "entity:set_rotation: argument 2 (y)");
    w.fails("maze.state.e:set_scale(2)", "entity:set_scale: argument 2 (y)");
    w.fails("maze.state.e:set_world_position(1, 2)", "entity:set_world_position: argument 3 (z)");
    w.fails("maze.state.e:set_world_rotation(1, 2)", "entity:set_world_rotation: argument 3 (z)");
    w.fails("maze.state.e:to_world(1, 2)", "entity:to_world: argument 3 (z)");
    w.fails("maze.state.e:to_local(1, 2)", "entity:to_local: argument 3 (z)");
    w.fails("maze.create({ name = 'n' }):forward()", "entity:forward: entity \"n\" has no Transform");
    w.lua("maze.state.e:destroy()");
    for (const char* f : {"position", "set_position", "forward", "right", "up", "look_at", "face", "turn", "turn_local",
                          "to_world", "to_local"})
        w.fails(std::string("maze.state.e:") + f + "()", std::string("entity:") + f + ": the entity was destroyed");
}

TEST_CASE("3D: turning") {
    World3 w;
    w.lua(near(R"(
        local e = maze.create({ name = "e", components = { Transform = { position = { 0, 1, 0 } } } })
        local x, y, z
        assert(e:look_at(5, 1, 0) == 0)
        x, y, z = e:rotation(); near("look right", x, y, z, 0, -90, 0)
        e:look_at(0, 5, -4); x, y, z = e:rotation(); near("look up", x, y, z, 45, 0, 0)
        assert(e:look_at(0, 1, 0) == 0)   -- its own place: nothing changes
        x, y, z = e:rotation(); near("stays", x, y, z, 45, 0, 0)
        e:face(0, 0, 0); x, y, z = e:rotation(); near("no direction", x, y, z, 45, 0, 0)

        -- Step by step, on the shorter side, without tilting.
        e:set_rotation(0, 170, 0)
        local dx, _, dz = maze.math.forward(-160, 0)
        near("rest", e:face(dx, 0, dz, 10), 20)
        x, y, z = e:rotation(); near("10 degrees", x, math.abs(y), z, 0, 180, 0)
        near("rest", e:face(dx, 0, dz, 15), 5)
        near("rest", e:face(dx, 0, dz, 15), 0)
        x, y, z = e:rotation(); near("there", x, y, z, 0, -160, 0)
        near("no movement", e:look_at(0, 1, -5, 0), 160)

        e:set_rotation(0, 90, 0); e:turn(0, 5, 0, 30); x, y, z = e:rotation(); near("turn", x, y, z, 0, 120, 0)
        e:set_rotation(0, 90, 0); e:turn(1, 0, 0, 90)      -- the x axis of the world is its right or left
        x, y, z = e:forward(); near("turn about x", x, y, z, -1, 0, 0)
        e:set_rotation(0, 90, 0); e:turn_local(1, 0, 0, 90)
        x, y, z = e:forward(); near("turn_local about x", x, y, z, 0, 1, 0)

        -- Below a turned parent, places and directions are those of the world.
        local c = maze.create({ name = "c", parent = e, components = { Transform = { position = { 1, 2, 3 } } } })
        e:set_rotation(20, 30, 40)
        c:look_at(100, 0, 0)
        local px, py, pz = c:world_position()
        local fx, fy, fz = c:forward()
        x, y, z = maze.math.normalize(100 - px, -py, -pz); near("child looks", fx, fy, fz, x, y, z)
    )"));
    w.lua("maze.state.e = maze.find('e')");
    w.fails("maze.state.e:look_at(1, 2)", "entity:look_at: argument 3 (z)");
    w.fails("maze.state.e:look_at(1, 2, 3, -1)", "entity:look_at: max_degrees must not be negative");
    w.fails("maze.state.e:face(1, 2, 3, 'x')", "entity:face: argument 4 (max_degrees) must be a number");
    w.fails("maze.state.e:turn(0, 0, 0, 5)", "entity:turn: the axis x, y, z must not be 0, 0, 0");
    w.fails("maze.state.e:turn(0, 1, 0)", "entity:turn: argument 4 (degrees)");
    w.fails("maze.state.e:turn_local(0, 1)", "entity:turn_local: argument 3 (z)");
}

TEST_CASE("3D: spawn and create") {
    World3 w;
    w.prefab("prefabs/ball", R"({"version": 2, "name": "ball", "components": {"Transform": {"position": [0, 0, 9]},
        "RigidBody3D": {}, "Collider3D": {"shape": "sphere"}}, "children": [{"id": "lamp", "components": {"Transform":
        {"position": [0, 1, 0]}}}]})");
    w.prefab("prefabs/plain", R"({"version": 1, "components": {}})");
    w.lua(near(R"(
        local b = maze.spawn("prefabs/ball", { x = 1, y = 2, rotation_y = 90, velocity_x = 3, velocity_z = -4, id = "b" })
        local x, y, z = b:position(); near("position", x, y, z, 1, 2, 9)
        x, y, z = b:rotation(); near("rotation", x, y, z, 0, 90, 0)
        x, y, z = b:velocity(); near("velocity", x, y, z, 3, 0, -4)
        x, y, z = b:find("lamp"):world_position(); near("part", x, y, z, 1, 3, 9)
        local hat = maze.create({ parent = "b/lamp", components = { Transform = {} } })
        assert(hat:parent() == b:find("lamp"))
        local c = maze.spawn("prefabs/ball", { parent = b, x = 0, y = 0, z = -1 })   -- relative to the parent
        x, y, z = c:world_position(); near("child", x, y, z, 0, 2, 9)
    )"));
    w.fails("maze.spawn('prefabs/ball', { rotation = 90 })",
            "unknown key \"rotation\" in options, allowed are: x y z rotation_x");
    w.fails("maze.spawn('prefabs/plain', { velocity_y = 9 })", "has no RigidBody3D or CharacterController3D");
    w.fails("maze.create({}):add('Nothing')", "there is no component");
    w.scripts->clear_errors();
    w.lua("maze.create({ name = 'thing', components = { Transform = {} } }):add('RigidBody3D')");
    w.step3(2);
    CHECK_EQ(w.last_error(), "");

    // In a 2D scene of a 3D project.
    w.load(R"({"name": "flat", "components": {"Transform": {"position": [1, 2]}}})", "2d");
    w.fails("maze.find('flat'):add('RigidBody3D')",
            "entity:add: RigidBody3D is only for 3d scenes, and this scene is 2d");
    w.fails("maze.spawn('prefabs/ball')", "only for 3d scenes");
    w.lua("assert(select('#', maze.find('flat'):position()) == 2)");
    w.fails("maze.physics.set_gravity(0, -5, 0)", "no 3D scene is running");
    w.lua("assert(maze.math.length(2, 3, 6) == 7)");   // the project is 3D
}

TEST_CASE("3D: bodies") {
    World3 w;
    w.lua(near(R"(
        local box = maze.create({ name = "box", components = { Transform = {}, Collider3D = { density = 2 }, RigidBody3D = {} } })
        local x, y, z = box:velocity(); near("velocity", x, y, z, 0, 0, 0)
        box:set_velocity(1, 2, 3); x, y, z = box:velocity(); near("set_velocity", x, y, z, 1, 2, 3)
        box:set_angular_velocity(0, 90, 0); x, y, z = box:angular_velocity(); near("angular", x, y, z, 0, 90, 0)
        assert(box:mass() == 0)   -- before its first step
        maze.physics.set_gravity(0, 0, 0)
        maze.state.box = box
    )"));
    w.step3();
    w.lua(near(R"(
        local box = maze.state.box
        near("mass", box:mass(), 2)
        box:set_velocity(0, 0, 0); box:set_angular_velocity(0, 0, 0)
        box:apply_impulse(2, 4, 6); local x, y, z = box:velocity(); near("impulse", x, y, z, 1, 2, 3)
        box:set_velocity(0, 0, 0); box:apply_impulse(2, 0, 0, 0, 100, 0)
        x, y, z = box:angular_velocity(); assert(z < -1)      -- pushed at the top, it falls over
        box:set_velocity(0, 0, 0); box:set_angular_velocity(0, 0, 0)
        box:apply_force(120, 0, 0); box:apply_torque(0, 5, 0)
    )"));
    w.step3();
    w.lua(near(R"(
        local x, y, z = maze.state.box:velocity(); near("force", x, y, z, 1, 0, 0)
        x, y, z = maze.state.box:angular_velocity(); assert(y > 1)
        x, y, z = maze.physics.gravity(); near("gravity", x, y, z, 0, 0, 0)
    )"));
    for (const char* f : {"set_velocity", "apply_impulse", "apply_force", "apply_torque", "set_angular_velocity"})
        w.fails(std::string("maze.state.box:") + f + "(1, 2)", std::string("entity:") + f + ": argument 3 (z)");
    w.fails("maze.state.box:apply_impulse(1, 2, 3, 4)", "entity:apply_impulse: argument 5 (point_y)");
    w.fails("maze.state.box:on_ground()", "entity \"box\" has no CharacterController3D");
    w.lua("maze.state.plain = maze.create({ name = 'plain', components = { Transform = {} } })");
    for (const char* f : {"velocity", "set_velocity", "apply_impulse", "apply_force", "mass"})
        w.fails(std::string("maze.state.plain:") + f + "(1, 2, 3)",
                std::string("entity:") + f + ": entity \"plain\" has no RigidBody3D or CharacterController3D");
    for (const char* f : {"apply_torque", "angular_velocity", "set_angular_velocity"})
        w.fails(std::string("maze.state.plain:") + f + "(1, 2, 3)", "entity \"plain\" has no RigidBody3D");
    w.fails("maze.physics.set_gravity(1, 2)", "maze.physics.set_gravity: argument 3 (z)");
}

TEST_CASE("3D: a character") {
    World3 w({}, kFloor);
    w.actor("hero", R"(
        local T = {}
        function T:on_update()
            if self.entity:on_ground() and maze.state.jump then
                maze.state.jump = false
                self.entity:set_velocity(0, 5, 0)
                self.jumped = true
            else
                local _, y = self.entity:velocity()
                self.entity:set_velocity(2, y, 0)
            end
        end
        return T)");
    w.lua("maze.find('hero'):add('CharacterController3D')");
    w.step3(60);
    w.lua(near(R"(
        local e = maze.find("hero")
        local x, y, z = e:position()
        assert(e:on_ground() and x > 1.8 and x < 2.1 and math.abs(y) < 0.05, x .. " " .. y)
        maze.state.jump = true
    )"));
    w.step3(10);
    w.lua(R"(
        local e = maze.find("hero")
        local _, y = e:position()
        assert(not e:on_ground() and y > 0.4 and e:script().jumped)
    )");
    w.step3(120);
    w.lua("assert(maze.find('hero'):on_ground())");
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("3D: queries") {
    World3 w({}, std::string(kFloor) + R"(,
        {"name": "wall", "components": {"Transform": {"position": [0, 1, -5]}, "Collider3D": {"size": [4, 2, 1]}}},
        {"name": "zone", "components": {"Transform": {"position": [0, 1, -2]}, "Collider3D": {"sensor": true}}},
        {"name": "ball", "tags": ["far"], "components": {"Transform": {"position": [0, 1, -10]}, "Collider3D": {"shape": "sphere"}}})");
    w.step3();
    w.lua(near(R"(
        local p = maze.physics
        local wall, zone, ball, floor = maze.find("wall"), maze.find("zone"), maze.find("ball"), maze.find("floor")
        local h = p.raycast(0, 1, 0, 0, 1, -20)
        assert(h.entity == wall)
        near("hit", h.x, h.y, h.z, h.normal_x, h.normal_y, h.normal_z, h.distance, 0, 1, -4.5, 0, 0, 1, 4.5)
        assert(p.raycast(0, 1, 0, 0, 1, -20, { sensors = true }).entity == zone)
        assert(p.raycast(0, 1, 0, 0, 1, -20, { ignore = wall }).entity == ball)
        assert(p.raycast(0, 5, 0, 0, -5, 0, { layers = { "ground" } }).entity == floor)
        assert(p.raycast(0, 1, 0, 0, 1, -20, { layers = { "ground" } }) == nil)
        assert(p.raycast(0, 1, 0, 0, 1, 0) == nil and p.raycast(0, 1, 0, 0, 1, -1) == nil)
        h = p.sphere_cast(0, 1, 0, 0, 1, -20, 0.5)
        assert(h.entity == wall); near("sphere", h.distance, h.z, 4, -4.5)
        local list = p.overlap_box(0, 1, -5, 2, 0.5, 2)
        assert(#list == 1 and list[1] == wall)
        assert(#p.overlap_box(0, 1, -2, 1, 1, 1) == 0 and p.overlap_box(0, 1, -2, 1, 1, 1, { sensors = true })[1] == zone)
        assert(#p.overlap_box(3, 1, -5, 1, 1, 6) == 0 and #p.overlap_box(3, 1, -5, 1, 1, 6, { rotation_y = 90 }) == 1)
        list = p.overlap_sphere(0, 1, -10, 6)
        assert(#list == 3 and list[1] == floor and list[2] == wall and list[3] == ball)

        -- What is destroyed is not found, and what is behind it is.
        wall:destroy()
        assert(p.raycast(0, 1, 0, 0, 1, -20).entity == ball and p.sphere_cast(0, 1, 0, 0, 1, -20, 0.2).entity == ball)
        assert(#p.overlap_sphere(0, 1, -10, 6) == 2)
    )"));
    w.fails("maze.physics.raycast(0, 0, 100, 100)",
            "maze.physics.raycast: argument 5 (y2) must be a number, got nothing");
    w.fails("maze.physics.raycast(0, 0, 100, 100, {})",
            "maze.physics.raycast: argument 5 (y2) must be a number, got a table");
    w.fails("maze.physics.raycast(0, 0, 0, 1, 1, 1, { layer = 'x' })", "unknown key \"layer\" in filter");
    w.fails("maze.physics.sphere_cast(0, 0, 0, 1, 1, 1)", "maze.physics.sphere_cast: argument 7 (radius)");
    w.fails("maze.physics.sphere_cast(0, 0, 0, 1, 1, 1, 0)", "radius must be more than 0");
    w.fails("maze.physics.overlap_box(0, 0, 1, 1)", "maze.physics.overlap_box: argument 5 (height)");
    w.fails("maze.physics.overlap_box(0, 0, 0, 1, -1, 1)", "width, height and depth must not be negative");
    w.fails("maze.physics.overlap_sphere(0, 0, 0)", "maze.physics.overlap_sphere: argument 4 (radius)");
    w.fails("maze.physics.overlap_sphere(0, 0, 0, -1)", "radius must not be negative");
    w.fails("maze.physics.overlap_circle(0, 0, 1)",
            "maze.physics.overlap_circle: works only in 2D scenes, use maze.physics.overlap_sphere");
}

TEST_CASE("3D: queries inside on_destroy look behind the dying") {
    World3 w({}, R"(
        {"name": "wall", "components": {"Transform": {"position": [0, 1, -10]}, "Collider3D": {"size": [9, 2, 1]}}})");
    w.actor("a", R"(
        local T = {}
        function T:on_destroy()
            local p = maze.physics
            for _, filter in ipairs({ {}, { ignore = maze.find("wall") } }) do
                local ray, sphere = p.raycast(0, 1, 0, 0, 1, -20, filter), p.sphere_cast(0, 1, 0, 0, 1, -20, 0.3, filter)
                if filter.ignore then
                    assert(not ray and not sphere)
                else
                    assert(ray.entity:name() == "wall" and math.abs(ray.distance - 9.5) < 0.01)
                    assert(sphere.entity:name() == "wall" and math.abs(sphere.distance - 9.2) < 0.01)
                end
            end
            assert(#p.overlap_sphere(0, 1, -5, 1) == 0)
            maze.state.done = true
        end
        return T)");
    w.lua("local a = maze.find('a'); a:set_position(0, 1, -5); a:add('Collider3D')");
    w.step3();
    w.lua("assert(maze.physics.raycast(0, 1, 0, 0, 1, -20).entity:name() == 'a') maze.find('a'):destroy() "
          "assert(maze.state.done)");
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("3D: contacts") {
    World3 w({}, kFloor);
    const char* const script = R"(
        local T = {}
        function T:on_contact_begin(other, c)
            maze.state[self.entity:name()] = { other = other, contact = c }
            if maze.state.kill then self.entity:destroy() end
        end
        function T:on_contact_end(other, c) maze.state.ended = other:valid() and other:name() or "gone"; maze.state.last = c end
        return T)";
    const Entity ball = w.actor("ball", script);
    w.registry.get<Transform>(ball).position = {0, 0.6f, 0};
    w.lua("local b = maze.find('ball'); b:add('Collider3D', { shape = 'sphere' }); b:add('RigidBody3D', { velocity = { "
          "0, -3, 0 } })");
    w.lua("maze.find('floor'):add('Script', { script = 'scripts/ball' })");
    w.step3(5);
    w.lua(near(R"(
        local b, f = maze.state.ball, maze.state.floor
        assert(b.other:name() == "floor" and f.other:name() == "ball" and b.contact.sensor == false)
        local c = b.contact
        near("ball", c.x, c.z, c.normal_x, c.normal_y, c.normal_z, 0, 0, 0, 1, 0)
        assert(math.abs(c.y) < 0.1 and c.speed > 2 and c.speed < 4, c.speed)
        near("floor", f.contact.normal_y, -1)
        maze.find("ball"):set_velocity(0, 9, 0)
    )"));
    w.step3(10);
    w.lua("assert(maze.state.ended and maze.state.last.x == nil)");

    // A sensor, and both destroyed in the callback.
    w.lua(R"(
        maze.state.kill = true
        maze.state.ended = nil
        maze.physics.set_gravity(0, 0, 0)
        local ball = maze.find("ball")
        ball:set_velocity(0, 0, 0)
        local x, y, z = ball:position()
        maze.create({ name = "zone", components = { Transform = { position = { x, y, z } },
            Collider3D = { sensor = true }, Script = { script = "scripts/ball" } } })
    )");
    w.step3(2);
    w.lua(R"(
        assert(maze.find("ball") == nil or maze.find("zone") == nil)
        local seen = maze.state.zone or maze.state.ball
        assert(seen.contact.sensor == true and seen.contact.x == nil and seen.contact.speed == nil)
    )");
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("3D: a contact before on_start comes after it, none come in a pause, and errors stop only one script") {
    World3 w({}, R"({"name": "zone", "components": {"Transform": {}, "Collider3D": {"sensor": true}}})");
    w.actor("spawner", R"(
        local T = {}
        function T:on_update()
            if self.done then return end
            self.done = true
            maze.create({ name = "late", components = { Transform = {}, Collider3D = {}, Script = { script = "scripts/late" } } })
        end
        return T)");
    w.script("scripts/late", R"(
        local T = {}
        function T:on_start() maze.state.log = "start" end
        function T:on_contact_begin(other, c) maze.state.log = maze.state.log .. " begin " .. other:name(); error("broken") end
        function T:on_contact_end() maze.state.log = maze.state.log .. " end" end
        return T)");
    w.step3(1);
    w.lua("assert(maze.state.log == nil)");
    w.step3(1);
    w.lua("assert(maze.state.log == 'start begin zone', maze.state.log)");
    CHECK(w.last_error().find("scripts/late:4: broken") != std::string::npos);
    CHECK(w.error_count() == 1);
    w.lua("maze.scene.set_paused(true); maze.find('late'):set_position(50, 0, 0)");
    w.step3(3);
    w.lua("maze.scene.set_paused(false)");
    w.step3(2);
    w.lua("assert(maze.state.log == 'start begin zone')");   // it was stopped by its error
    CHECK(w.error_count() == 1);
}

TEST_CASE("3D: camera") {
    World3 w;
    w.lua("assert(maze.camera.to_screen(0, 0, -5) == nil and maze.camera.to_ray(1, 2) == nil)");   // no camera
    Pose eye;
    eye.position = {0, 1, 5};
    w.state.view_3d = View3D::perspective(eye, 60, 0.1f, {640, 360});
    w.lua(near(R"(
        local x, y = maze.camera.to_screen(0, 1, 0); near("centre", x, y, 320, 180)
        x, y = maze.camera.to_screen(1, 2, 0); assert(x > 320 and y < 180)
        assert(maze.camera.to_screen(0, 1, 9) == nil)   -- behind the camera
        local ox, oy, oz, dx, dy, dz = maze.camera.to_ray(x, y)
        local t = -oz / dz
        near("ray", ox + dx * t, oy + dy * t, 1, 2)
        near("length", maze.math.length(dx, dy, dz), 1)
        local w, h = maze.camera.screen_size(); assert(w == 640 and h == 360)
    )"));
    w.fails("maze.camera.to_screen(1, 2)", "maze.camera.to_screen: argument 3 (z)");
    w.fails("maze.camera.to_ray(1)", "maze.camera.to_ray: argument 2 (y)");
    w.fails("maze.camera.to_world(1, 2)", "maze.camera.to_world: works only in 2D scenes, use maze.camera.to_ray");
    w.fails("maze.camera.bounds()", "maze.camera.bounds: works only in 2D scenes");
}

TEST_CASE("3D: vectors with two or three numbers") {
    World3 w;
    w.lua(near(R"(
        local m = maze.math
        assert(m.length(3, 4) == 5 and m.length(2, 3, 6) == 7)
        assert(m.distance(0, 0, 3, 4) == 5 and m.distance(1, 1, 1, 3, 4, 7) == 7)
        local x, y, z = m.normalize(0, 0, -9); near("normalize", x, y, z, 0, 0, -1)
        x, y, z = m.normalize(0, 0, 0); assert(x == 0 and y == 0 and z == 0)
        assert(select("#", m.normalize(3, 4)) == 2)
    )"));
    w.fails("maze.math.distance(1, 2, 3, 4, 5)", "maze.math.distance: argument 6 (z2)");
    w.fails("maze.math.length(1, 2, 'x')", "maze.math.length: argument 3 (z)");
}

TEST_CASE("3D: sounds with a place") {
    World3 w;
    std::string wav(
        "RIFF\x2c\x04\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\x40\x1f\0\0\x80\x3e\0\0\x02\0\x10\0data\x08\x04\0\0", 44);
    wav.resize(44 + 1032, '\0');
    w.asset("sounds/s", "sound", "s.wav", wav);
    w.audio->set_listener(AudioListener{});
    w.lua(R"(
        local v = maze.audio.play("sounds/s", { x = 3, y = 0, z = 0, min_distance = 2, max_distance = 30, loop = true })
        assert(maze.audio.playing(v))
        maze.audio.set_position(v, 0, 0, -5)
        maze.audio.play("sounds/s", { loop = true })
        maze.state.v = v
    )");
    w.fails("maze.audio.play('sounds/s', { x = 1, y = 2 })", "options.x, y and z belong together");
    w.fails("maze.audio.play('sounds/s', { min_distance = 1 })",
            "options.min_distance and max_distance need x, y and z");
    w.fails("maze.audio.play('sounds/s', { x = 1, y = 2, z = 3, min_distance = 0 })",
            "min_distance must be more than 0");
    w.fails("maze.audio.play('sounds/s', { x = 1, y = 2, z = 3, min_distance = 9, max_distance = 5 })",
            "max_distance must not be less than min_distance");
    w.fails("maze.audio.set_position(maze.state.v, 1, 2)", "maze.audio.set_position: argument 4 (z)");
    w.fails("maze.audio.set_position('x', 1, 2, 3)", "a voice from maze.audio.play");
    w.load("", "2d");
    w.fails("maze.audio.play('sounds/s', { x = 1 })", "unknown key \"x\" in options");
}

TEST_CASE("3D: animation") {
    World3 w;
    w.add_model();
    w.actor("hero", R"(
        local T = {}
        function T:on_animation_event(name, animation) self.log = (self.log or "") .. name .. ":" .. animation .. " " end
        function T:on_animation_end(animation) self.log = (self.log or "") .. "end:" .. animation .. " " end
        return T)");
    w.lua(near(R"(
        local e = maze.find("hero")
        maze.state.e = e
        e:add("Model", { model = "models/body" })
        e:add("Animator", { overlay_node = "chest" })
        assert(e:animation_length("walk") == 1 and e:animation_length("nothing") == nil)
        e:play("walk", { fade = 0 })
        assert(e:get("Animator", "animation") == "walk" and e:get("Animator", "loop") == true)
    )"));
    w.step3(31);
    w.lua(near(R"(
        local e = maze.state.e
        assert(e:script().log == "step:walk ", e:script().log)
        local x, y, z = e:node_position("arm"); near("half way", x, y, z, 0.5, 1, 0)
        e:set_position(10, 0, 0)
        assert(e:node_position("arm") > 10 and e:node_position("nothing") == nil)
        x, y, z = e:node_rotation("arm"); near("rotation", x, y, z, 0, 0, 0)
        e:play("walk")                                        -- goes on
    )"));
    w.step3(1);
    CHECK(w.registry.get<Animator>(find_by_name(w.registry, "hero")).time > 0.5f);
    w.lua("maze.state.e:play('walk', { restart = true })");
    w.step3(2);
    CHECK(w.registry.get<Animator>(find_by_name(w.registry, "hero")).time < 0.1f);
    w.lua("maze.state.e:play('walk', true)");   // the form of 2D
    w.step3(1);
    CHECK(w.registry.get<Animator>(find_by_name(w.registry, "hero")).time < 0.03f);

    // One that ends, and starts again when it is played again.
    w.lua("maze.state.e:script().log = '' maze.state.e:play('jump', { loop = false, speed = 2, fade = 0 })");
    w.step3(40);
    w.lua(R"(
        local e = maze.state.e
        assert(e:script().log == "end:jump ", e:script().log)
        e:play("jump", { loop = false })
    )");
    w.step3(35);
    w.lua(R"(
        local e = maze.state.e
        assert(e:script().log == "end:jump end:jump ", e:script().log)
        e:script().log = ""
        e:play("idle", { blend_with = { "walk", "run" } })    -- what is left out is back to its default
        assert(e:get("Animator", "loop") == true and e:get("Animator", "speed") == 1)
        e:set_blend(1.5)
        assert(e:get("Animator", "blend") == 1.5 and #e:get("Animator", "blend_with") == 2)
        e:play_overlay("wave", { fade = 0 })
        assert(e:get("Animator", "overlay") == "wave" and e:get("Animator", "overlay_node") == "chest")
    )");
    w.step3(40);
    w.lua(R"(
        local e = maze.state.e
        assert(e:script().log:find("end:wave", 1, true), e:script().log)
        e:play_overlay("wave", { node = "arm", loop = true, speed = 0.5 })
        assert(e:get("Animator", "overlay_node") == "arm")
        e:stop_overlay()
        assert(e:get("Animator", "overlay") == "")
    )");
    w.step3(1);
    CHECK_EQ(w.last_error(), "");

    w.fails("maze.state.e:play('fly')",
            "entity:play: the model of entity \"hero\" has no animation \"fly\", it has: idle walk");
    w.fails("maze.state.e:play()", "entity:play: argument 1 (animation)");
    w.fails("maze.state.e:play('walk', { speed = -1 })", "options.speed must not be negative");
    w.fails("maze.state.e:play('walk', { blend = 1 })", "unknown key \"blend\" in options");
    w.fails("maze.state.e:play('walk', { blend_with = { 'fly' } })", "has no animation \"fly\"");
    w.fails("maze.state.e:play_overlay('fly')", "has no animation \"fly\"");
    w.fails("maze.state.e:play_overlay('wave', { fade = -1 })", "options.fade must not be negative");
    w.fails("maze.state.e:set_blend(-1)", "entity:set_blend: blend must not be negative");
    w.fails("maze.state.e:node_position()", "entity:node_position: argument 1 (node)");
    w.fails("maze.state.e:node_rotation(1)", "entity:node_rotation: argument 1 (node)");
    w.fails("maze.state.e:animation_length()", "entity:animation_length: argument 1 (animation)");
    w.lua("maze.state.plain = maze.create({ name = 'plain', components = { Transform = {} } })");
    w.fails("maze.state.plain:play('walk')", "entity \"plain\" has no Animator or SpriteAnimation");
    for (const char* f : {"play_overlay('x')", "stop_overlay()", "set_blend(1)"})
        w.fails(std::string("maze.state.plain:") + f, "entity \"plain\" has no Animator");
    w.lua("assert(maze.state.plain:node_position('arm') == nil and maze.state.plain:animation_length('walk') == nil)");
}

TEST_CASE("3D: attach and detach") {
    World3 w;
    w.add_model();
    w.lua(R"(
        local hero = maze.create({ name = "hero", components = { Transform = { position = { 5, 0, 0 } },
            Model = { model = "models/body" }, Animator = { animation = "walk" } } })
        local sword = maze.create({ name = "sword", components = { Transform = { scale = { 2, 2, 2 } } } })
        sword:attach(hero, "arm", { y = 0.5 })
        assert(sword:parent() == hero)
        maze.state.hero, maze.state.sword = hero, sword
    )");
    w.step3(20);
    w.lua(near(R"(
        local x, y, z = maze.state.sword:world_position()
        local ax, ay, az = maze.state.hero:node_position("arm")
        near("in the hand", x, y, z, ax, ay + 0.5, az)
        assert(x > 5.2 and maze.state.sword:scale() == 2)
        maze.state.sword:detach()
        assert(maze.state.sword:parent() == nil and not maze.state.sword:has("NodeAttachment"))
        local nx, ny, nz = maze.state.sword:position(); near("stays", x, y, z, nx, ny, nz)
        maze.state.sword:detach()   -- nothing to do
        maze.state.x = nx
    )"));
    w.step3(5);
    w.lua("assert(maze.state.sword:position() == maze.state.x)");
    w.fails("maze.state.sword:attach()", "entity:attach: argument 1 (parent)");
    w.fails("maze.state.sword:attach(maze.state.hero)", "entity:attach: argument 2 (node)");
    w.fails("maze.state.sword:attach(maze.state.sword, 'arm')", "entity:attach: ");
    w.fails("maze.state.sword:attach(maze.state.hero, 'arm', { scale = 1 })", "unknown key \"scale\" in options");
    CHECK_EQ(w.last_error().find("near"), std::string::npos);
}

TEST_CASE("3D: reload and scene change") {
    World3 w({}, kFloor);
    w.actor("a", "local T = {} function T:on_update() maze.state.v = 1 self.entity:turn(0, 1, 0, 1) end return T");
    w.step3(3);
    w.write("scripts/a.lua", "local T = {} function T:on_update() maze.state.v = select(2, self.entity:rotation()) end "
                             "function T:on_reload() maze.state.reloaded = true end return T");
    REQUIRE(w.scripts->reload(AssetId("scripts/a")).ok());
    w.step3(1);
    w.lua("assert(maze.state.reloaded and math.abs(maze.state.v - 3) < 0.001)");
    w.lua("maze.state.old = maze.find('a'); maze.timer.after(0, function() maze.state.late = true end)");
    w.load("");
    w.lua("assert(not maze.state.old:valid() and maze.find('a') == nil)");
    w.step3(2);
    w.lua("assert(not maze.state.late)");
    w.fails("maze.state.old:forward()", "the entity was destroyed");
    CHECK_EQ(w.last_error().find("panic"), std::string::npos);
}

// The scripts from the documentation, unchanged.
TEST_CASE("3D: the third person example of the documentation") {
    World3 w({}, std::string(kFloor) + R"(,
        {"name": "wall", "components": {"Transform": {"position": [0, 1, 2.5]}, "Collider3D": {"size": [6, 4, 0.2]}}})");
    w.add_model();
    const std::string hero = documented("-- scripts/hero.lua"), camera = documented("-- scripts/camera.lua");
    const auto lines = [](const std::string& s) { return std::count(s.begin(), s.end(), '\n'); };
    CHECK(lines(hero) + lines(camera) <= 75);
    w.script("scripts/hero", hero);
    w.script("scripts/camera", camera);
    REQUIRE(w.input
                .set_map(InputMap::from_json(Json::parse(R"({"actions": {"jump": ["key:space"], "look": ["mouse:left"],
        "menu": ["key:escape"]}, "axes": {"move_x": {"negative": ["key:a"], "positive": ["key:d"]},
        "move_z": {"negative": ["key:w"], "positive": ["key:s"]}}})"))
                             .value())
                .ok());
    w.lua(R"(
        maze.create({ name = "hero", components = { Transform = {}, CharacterController3D = {},
                      Script = { script = "scripts/hero" } } })
        maze.create({ name = "body", parent = maze.find("hero"), components = { Transform = {},
                      Model = { model = "models/body" }, Animator = {} } })
        maze.create({ name = "camera", components = { Transform = {}, Script = { script = "scripts/camera" } } })
    )");
    w.step3(30);
    CHECK_EQ(w.last_error(), "");
    CHECK(w.input.mouse_captured());
    // The wall behind the hero brings the camera closer.
    w.lua(near(R"(
        local _, _, z = maze.find("camera"):position()
        assert(z > 1.5 and z < 2.4, z)
        maze.state.z = select(3, maze.find("hero"):position())
    )"));
    // Forward, away from the camera.
    REQUIRE(w.input.simulate("key:w", 1).ok());
    w.step3(60);
    w.lua(R"(
        local x, y, z = maze.find("hero"):position()
        assert(z < -3 and math.abs(x) < 0.01, x .. " " .. z)
        assert(maze.find("body"):get("Animator", "blend") > 0.9)
    )");
    // The camera turns left by 90 degrees, so forward is now -x, and the body turns there.
    REQUIRE(w.input.simulate("mouse:motion_x", -600).ok());
    w.step3(90);
    w.lua(R"(
        local x, y, z = maze.find("hero"):position()
        assert(x < -4, x)
        local fx, fy, fz = maze.find("body"):forward()
        assert(fx < -0.99, fx)
        local cx, cy, cz = maze.find("camera"):position()
        assert(cx > x + 3, cx)
    )");
    REQUIRE(w.input.simulate("key:w", 0).ok());
    REQUIRE(w.input.simulate("key:space", 1).ok());
    w.step3(10);
    w.lua(R"(
        assert(select(2, maze.find("hero"):position()) > 0.3)
        assert(maze.find("body"):get("Animator", "animation") == "jump")
    )");
    REQUIRE(w.input.simulate("key:space", 0).ok());
    w.step3(90);
    w.lua(R"(
        assert(maze.find("hero"):on_ground())
        assert(maze.find("body"):get("Animator", "animation") == "idle" and maze.find("body"):get("Animator", "blend") < 0.01)
    )");
    REQUIRE(w.input.simulate("key:escape", 1).ok());
    w.step3(1);
    CHECK_FALSE(w.input.mouse_captured());
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("3D: components of 2D are refused") {
    World3 w;
    w.lua("maze.create({ name = 'e', components = { Transform = {} } })");
    for (const std::string name : {"RigidBody", "Collider", "Camera", "Tilemap"}) {
        w.fails("maze.create({ components = { " + name + " = {} } })",
                name + " is only for 2d scenes, and this scene is 3d");
        w.fails("maze.find('e'):add('" + name + "')", name + " is only for 2d scenes, and this scene is 3d");
    }
    w.load("", "2d");
    w.lua("maze.create({ components = { Transform = {}, RigidBody = {}, Collider = {}, Camera = {}, Tilemap = {} } })");
}

TEST_CASE("3D: maze.graphics") {
    World3 w;
    w.lua(R"(
        local g = maze.graphics
        assert(g.get().quality == "high" and g.get().shadow_distance == 60)
        g.set({ quality = "low", max_lights = 2.0 * 64, bloom = 0.25 })
        local s = g.get()
        assert(s.quality == "low" and s.shadow_distance == 60 and math.type(s.max_lights) == "integer" and s.bloom == 0.25)
        assert(maze.save.write("options", s))
    )");
    CHECK(w.graphics == Json::parse(R"({"quality": "low", "max_lights": 128, "bloom": 0.25, "shadow_distance": 60})"));
    const Json before = w.graphics;
    w.fails("maze.graphics.set({ quality = 'medium', glow = 1 })", "maze.graphics.set: glow: unknown key");
    w.fails("maze.graphics.set()", "maze.graphics.set: argument 1 (settings) must be a table, got nothing");
    w.fails("maze.graphics.set({ 'low' })", "maze.graphics.set: settings must have names as keys");
    CHECK(w.graphics == before);
    w.lua("maze.graphics.reset() assert(maze.graphics.get().quality == 'high')");
    CHECK(w.graphics == Json{{"shadow_distance", 60}});
    w.lua("maze.graphics.set({}) maze.graphics.set(maze.save.read('options'))");
    CHECK(w.graphics == before);
}

TEST_CASE("3D: maze.water") {
    World3 w;
    w.lua(R"(
        assert(maze.water.height(4, 100, 0) == 2)
        assert(maze.water.height(11, 0, 0) == nil and maze.water.at(11, 0, 0) == nil)
        local p = maze.water.at(6, 0, 1)
        assert(p.height == 3 and math.abs(p.normal_x + 0.6) < 1e-6 and math.abs(p.normal_y - 0.8) < 1e-6)
        assert(p.normal_z == 0 and p.flow_x == 0 and p.flow_z == 2)
    )");
    w.fails("maze.water.height(1, 2)", "maze.water.height: argument 3 (z) must be a number, got nothing");
}

TEST_CASE("3D: the options menu of the documentation") {
    World3 w;
    w.script("scripts/startup", documented("-- scripts/startup.lua"));
    w.script("scripts/options", documented("-- scripts/options.lua"));
    REQUIRE(w.input
                .set_map(InputMap::from_json(Json::parse(R"({"actions": {"menu": ["key:escape"],
        "next": ["key:q"]}})"))
                             .value())
                .ok());
    REQUIRE(w.scripts->run_startup(AssetId("scripts/startup")).ok());   // nothing was saved yet
    w.lua(
        R"(maze.create({ name = "options", components = { Transform = {}, Text = {}, Script = { script = "scripts/options" } } }))");
    w.step3(2);
    w.lua("assert(maze.find('options'):get('Text', 'visible') == false)");
    const auto press = [&](const char* key) {
        REQUIRE(w.input.simulate(key, 1).ok());
        w.step3();
        REQUIRE(w.input.simulate(key, 0).ok());
        w.step3();
    };
    press("key:q");
    CHECK_FALSE(w.graphics.contains("quality"));   // the menu is closed
    press("key:escape");
    CHECK(w.state.paused);
    w.lua("assert(maze.find('options'):get('Text', 'text'):find('high', 1, true))");
    press("key:q");
    CHECK(w.graphics["quality"] == "low");
    w.lua("assert(maze.find('options'):get('Text', 'text'):find('low', 1, true))");
    press("key:escape");
    CHECK_FALSE(w.state.paused);
    CHECK_EQ(w.last_error(), "");

    // The next start of the game.
    w.graphics = {{"shadow_distance", 60}};
    REQUIRE(w.scripts->run_startup(AssetId("scripts/startup")).ok());
    CHECK(w.graphics["quality"] == "low");
    // A file from another version does not stop the game.
    w.lua("maze.save.write('options', { graphics = { glow = 1 } })");
    REQUIRE(w.scripts->run_startup(AssetId("scripts/startup")).ok());
}

TEST_CASE("3D: many scripted entities, without growing memory") {
    World3 w({}, kFloor);
    w.script("scripts/mover", R"(
        local T = { properties = { speed = 1 } }
        function T:on_start() self.x, self.y, self.z = self.entity:position() self.time = 0 end
        function T:on_update(dt)
            self.time = self.time + dt
            local x, z = maze.math.ground_move(math.sin(self.time), 1, self.time * 90)
            self.entity:set_position(self.x + x, self.y, self.z + z)
            self.entity:face(x, 0, z, 360 * dt)
            local fx, fy, fz = self.entity:forward()
            self.near = maze.math.distance(fx, fy, fz, 0, 0, 0) < 2
        end
        return T)");
    w.lua(R"(
        for i = 0, 999 do
            maze.create({ components = { Transform = { position = { i % 32 * 2, 5, i // 32 * 2 } },
                                         Script = { script = "scripts/mover" } } })
        end)");
    w.step3(60);
    const auto memory = [&] {
        lua_State* L = w.scripts->state();
        lua_gc(L, LUA_GCCOLLECT);
        lua_gc(L, LUA_GCCOLLECT);
        return lua_gc(L, LUA_GCCOUNT) * 1024 + lua_gc(L, LUA_GCCOUNTB);
    };
    const int before = memory();
    const auto start = std::chrono::steady_clock::now();
    w.step3(600);
    const double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 600.0;
    MESSAGE("1000 scripted entities: " << ms << " ms per step");
    CHECK(ms < 1000.0);   // only a guard; the number above is the measurement
    CHECK(memory() - before < 4096);

    // Families that come and go, with queries and contacts.
    w.script("scripts/spawner", R"(
        local T = {}
        function T:on_update()
            if self.old then self.old:destroy() end
            self.old = maze.create({ components = { Transform = { position = { 0, 2, 0 } }, RigidBody3D = {},
                                                    Collider3D = {}, Script = { script = "scripts/mover" } } })
            local c = maze.create({ parent = self.old, components = { Transform = {}, Script = { script = "scripts/mover" } } })
            c:set_parent(nil); c:set_parent(self.old)
            maze.physics.raycast(0, 9, 0, 0, -9, 0)
            maze.physics.overlap_sphere(0, 0, 0, 5)
        end
        return T)");
    w.lua("for _, e in ipairs(maze.find_all('x')) do e:destroy() end maze.create({ components = { Script = { script = "
          "'scripts/spawner' } } })");
    w.step3(100);
    const std::size_t entities = w.registry.size();
    const int middle = memory();
    w.step3(500);
    CHECK(w.registry.size() == entities);
    CHECK(memory() - middle < 16384);
    CHECK_EQ(w.last_error(), "");
}
#endif

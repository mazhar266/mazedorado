// Parents and children in scripts, in a 2D scene. The same in 3D is in test_3d.cpp.
#include "world.hpp"

#include "maze/ecs/hierarchy.hpp"

using namespace maze;
using maze::test::World;

namespace {

const char* const kRobot = R"({"version": 2, "name": "robot", "components": {"Transform": {}, "RigidBody": {}},
    "children": [
        {"id": "arm", "name": "left arm", "tags": ["limb"], "components": {"Transform": {"position": [10, 0]},
            "Script": {"script": "scripts/part"}}},
        {"id": "hand", "parent": "arm", "components": {"Transform": {"position": [5, 0]}}},
        {"id": "gun", "parent": "hand", "prefab": "prefabs/gun"}]})";
const char* const kGun = R"({"version": 2, "components": {"Transform": {}},
    "children": [{"id": "barrel", "components": {"Transform": {"position": [3, 0]}}}]})";

// Notes the order of on_destroy in maze.state.log.
const char* const kLogger = R"(
    local T = {}
    function T:on_destroy()
        maze.state.log = (maze.state.log or "") .. self.entity:name() .. " "
        if self.on_end then self:on_end() end
    end
    return T)";

}  // namespace

TEST_CASE("parent, set_parent, children and find") {
    World w;
    w.lua(R"(
        local function place(x) return { Transform = { position = { x, 0 } } } end
        local a = maze.create({ name = "a", components = place(100) })
        local b = maze.create({ name = "b", components = place(130) })
        local c = maze.create({ name = "c", components = place(150) })
        assert(a:parent() == nil and #a:children() == 0 and a:find("b") == nil)
        b:set_parent(a)      -- stays where it is
        assert(b:parent() == a and b:position() == 30 and b:world_position() == 130)
        c:set_parent(b, false)   -- keeps its numbers
        assert(c:position() == 150 and c:world_position() == 280)
        assert(#a:children() == 1 and a:children()[1] == b)
        assert(a:find("b") == b and a:find("c") == c and a:find("a") == nil and b:find("a") == nil)
        a:set_position(0, 7)
        local x, y = c:world_position()
        assert(x == 180 and y == 7)
        c:set_world_position(10, 20)
        x, y = c:world_position()
        assert(x == 10 and y == 20)
        a:set_rotation(90)
        assert(math.abs(c:world_rotation() - 90) < 0.001 and c:rotation() == 0)
        c:set_world_rotation(45)
        assert(math.abs(c:world_rotation() - 45) < 0.001 and math.abs(c:rotation() + 45) < 0.001)
        a:set_scale(2, 3)
        x, y = b:world_scale()
        assert(x == 2 and y == 3)
        a:set_scale(1, 1)
        x, y = b:world_position()
        b:set_parent(nil)
        local x2, y2 = b:position()
        assert(b:parent() == nil and math.abs(x - x2) < 0.001 and math.abs(y - y2) < 0.001)
        b:set_parent(nil)
        maze.state.a, maze.state.b, maze.state.c = a, b, c
    )");
    w.fails("maze.state.b:set_parent(maze.state.c)", "entity:set_parent: ");   // a circle
    w.fails("maze.state.b:set_parent(maze.state.b)", "entity:set_parent: ");
    w.fails("maze.state.b:set_parent()",
            "entity:set_parent: argument 1 (parent) must be an entity or nil, got nothing");
    w.fails("maze.state.b:set_parent('a')", "argument 1 (parent) must be an entity, got a string");
    w.fails("maze.state.b:set_parent(maze.state.a, 1)", "argument 2 (keep_world) must be true or false");
    w.fails("maze.state.b:find()", "entity:find: argument 1 (name) must be a string");
    w.fails("maze.state.a:set_world_position(1)", "entity:set_world_position: argument 2 (y)");
    w.fails("maze.state.a:set_world_rotation('x')", "entity:set_world_rotation: argument 1 (degrees)");
    w.fails("maze.create({ name = 'x' }):world_position()", "entity \"x\" has no Transform");
    w.lua("maze.state.c:destroy()");
    w.fails("maze.state.a:set_parent(maze.state.c)", "argument parent is an entity that was destroyed");
    for (const char* f : {"parent", "set_parent", "children", "find", "world_position", "set_world_position",
                          "world_rotation", "set_world_rotation", "world_scale"})
        w.fails(std::string("maze.state.c:") + f + "()", std::string("entity:") + f + ": the entity was destroyed");
}

TEST_CASE("functions that are only for 3D scenes say so") {
    World w;
    w.lua("maze.state.e = maze.create({ components = { Transform = {}, RigidBody = {} } })");
    for (const char* f : {"forward",
                          "right",
                          "up",
                          "look_at",
                          "face",
                          "turn",
                          "turn_local",
                          "to_world",
                          "to_local",
                          "apply_torque",
                          "angular_velocity",
                          "set_angular_velocity",
                          "on_ground",
                          "play_overlay",
                          "stop_overlay",
                          "set_blend",
                          "animation_length",
                          "node_position",
                          "node_rotation",
                          "attach",
                          "detach"})
        w.fails(std::string("maze.state.e:") + f + "(1, 2, 3, 4)",
                std::string("entity:") + f + ": works only in 3D scenes");
    for (const char* f : {"physics.sphere_cast", "physics.overlap_sphere", "camera.to_ray", "audio.set_position"})
        w.fails(std::string("maze.") + f + "(1, 2, 3, 4)", std::string("maze.") + f + ": works only in 3D scenes");
}

TEST_CASE("maze.graphics in a 2D project") {
    World w;
    for (const char* f : {"get()", "set({ quality = 'low' })", "reset()"})
        w.fails(std::string("maze.graphics.") + f, "works only in 3D projects, and project.json does not say");
}

TEST_CASE("version 2 functions ignore further numbers in 2D, as before") {
    World w;
    w.lua(R"(
        local e = maze.create({ components = { Transform = { position = { 1, 2, 5 } }, RigidBody = {} } })
        e:set_position(3, 4, 99)
        local x, y, z = e:position()
        assert(x == 3 and y == 4 and z == nil and e:get("Transform", "position")[3] == 5)
        e:teleport(5, 6, 99); e:set_scale(2, 3, 99); e:set_rotation(30, 99, 99); e:set_velocity(1, 2, 99)
        assert(e:get("Transform", "position")[3] == 5 and e:get("Transform", "scale")[3] == 1)
        assert(select("#", e:rotation()) == 1 and e:rotation() == 30 and select("#", e:velocity()) == 2)
        assert(maze.math.length(3, 4, 99) == 5 and select("#", maze.math.normalize(3, 4, 99)) == 2)
        assert(maze.math.distance(0, 0, 3, 4, 99, 99) == 5)
        maze.physics.set_gravity(1, 2, 3)
    )");
    w.fails("maze.create({ components = { Transform = {} } }):set_position(1)", "argument 2 (y)");
    w.prefab("prefabs/p", R"({"version": 1, "components": {"Transform": {}}})");
    w.fails("maze.spawn('prefabs/p', { z = 1 })", "unknown key \"z\" in options");
    w.fails("maze.spawn('prefabs/p', { rotation_x = 1 })", "unknown key \"rotation_x\" in options");
}

TEST_CASE("id, parent and overrides of maze.create and maze.spawn") {
    World w;
    w.script("scripts/part", "return { properties = { power = 1 } }");
    w.prefab("prefabs/robot", kRobot);
    w.prefab("prefabs/gun", kGun);
    w.lua(R"(
        local base = maze.create({ name = "base", id = "base", components = { Transform = { position = { 1000, 0 } } } })
        local r = maze.spawn("prefabs/robot", { x = 100, velocity_x = 3, parent = base, id = "r1", overrides = {
            arm = { name = "claw", tags = { "metal" }, components = { Transform = { position = { 20, 0 } },
                    Script = { properties = { power = 7 } } } },
            ["gun/barrel"] = false } })
        assert(r:parent() == base and r:world_position() == 1100 and r:velocity() == 3)
        local arm = r:find("arm")                     -- by its name in the prefab
        assert(arm and arm == r:find("claw") and arm:has_tag("metal") and not arm:has_tag("limb"))
        assert(arm:script().properties.power == 7)
        assert(r:find("hand"):world_position() == 1125 and r:find("gun") and not r:find("gun/barrel"))
        assert(arm:find("hand") == r:find("hand"))

        -- Parents by ID, as in a scene file.
        local hat = maze.create({ name = "hat", parent = "r1/arm", components = { Transform = {} } })
        assert(hat:parent() == arm)
        local second = maze.spawn("prefabs/robot", { parent = "base" })
        assert(second:parent() == base and second:find("gun/barrel"))
        assert(second:find("gun"):find("barrel") == second:find("gun/barrel"))
        assert(#base:children() == 2)

        assert(base:find("arm") == nil and base:find("left arm") == second:find("arm"))   -- parts of r and second, not of base
        assert(second:find("arm"):find("gun/barrel") == second:find("gun/barrel"))

        -- maze.create with a prefab.
        local third = maze.create({ prefab = "prefabs/robot", parent = second, overrides = { gun = false } })
        assert(third:parent() == second and third:find("hand") and not third:find("gun"))
        maze.state.base, maze.state.robot = base, r
    )");
    const std::size_t count = w.registry.size();
    w.fails("maze.create({ id = 'r1' })", "definition.id: \"r1\" is used by entity \"robot\"");
    w.fails("maze.create({ id = 'a b' })", "id: expected a name with the characters");
    w.fails("maze.create({ id = 5 })", "definition.id must be a string, got a number");
    w.fails("maze.create({ parent = 'nobody' })", "no entity has the id \"nobody\"");
    w.fails("maze.create({ parent = {} })", "definition.parent must be an entity, got a table");
    w.fails("maze.create({ overrides = { a = false } })", "overrides");   // without a prefab
    w.fails("maze.spawn('prefabs/robot', { overrides = { leg = {} } })", "leg");
    w.fails("maze.spawn('prefabs/robot', { overrides = { arm = 5 } })",
            "options.overrides[\"arm\"] must be a table, or false to leave the part out");
    w.fails("maze.spawn('prefabs/robot', { overrides = { arm = { x = 5 } } })",
            "unknown key \"x\" in options.overrides[\"arm\"]");
    w.fails("maze.spawn('prefabs/robot', { overrides = { arm = { components = { Transform = { size = 1 } } } } })",
            "size");
    w.fails("maze.spawn('prefabs/robot', { overrides = { 1 } })",
            "options.overrides must have the paths of parts as keys");
    w.fails("maze.spawn('prefabs/robot', { overrides = 1 })", "options.overrides must be a table");
    w.lua("maze.state.robot:destroy()");
    w.fails("maze.create({ parent = maze.state.robot })", "definition.parent is an entity that was destroyed");
    w.fails("maze.create({ parent = 'r1' })", "no entity has the id");
    w.registry.flush_destroyed();
    CHECK(w.registry.size() < count);
    w.lua("maze.create({ id = 'r1' })");   // free again
}

TEST_CASE("parts of a new prefab have their script instance at once") {
    World w;
    w.script("scripts/part", R"(
        local T = {}
        function T:on_start() maze.state.started = self.entity:parent():name() end
        function T:hello() return "hello from " .. self.entity:name() end
        return T)");
    w.prefab("prefabs/gun", kGun);
    w.prefab("prefabs/robot", kRobot);
    w.actor("a", R"(
        local T = {}
        function T:on_start()
            local r = maze.spawn("prefabs/robot")
            maze.state.answer = r:find("arm"):call("hello")
        end
        return T)");
    w.step(1);
    w.lua("assert(maze.state.answer == 'hello from left arm' and maze.state.started == nil)");
    w.step(1);
    w.lua("assert(maze.state.started == 'robot')");
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("destroy runs on_destroy for everything below, parents first") {
    World w;
    w.script("scripts/log", kLogger);
    w.lua(R"(
        function maze.state.make(name, parent)
            return maze.create({ name = name, parent = parent, components = { Transform = {},
                                                                             Script = { script = "scripts/log" } } })
        end)");
    SUBCASE("order, once each, and all are gone") {
        w.lua(R"(
            local make = maze.state.make
            local a = make("a"); local b = make("b", a); local c = make("c", b); local d = make("d", a)
            local other = make("other")
            b:script().on_end = function(self)
                -- everything still works, and what is ending is not found
                assert(self.entity:parent():name() == "a" and maze.find("a") == nil and maze.find("b") == nil)
                assert(maze.find("c") == c and #self.entity:children() == 1)
                self.entity:parent():destroy(); self.entity:destroy()
                c:destroy()   -- at once, and not again later
            end
            maze.timer.after(0, function() maze.state.late = true end, c)
            maze.events.on("ping", function() maze.state.late = true end, d)
            a:destroy()
            assert(maze.state.log == "a b c d ", maze.state.log)
            assert(not a:valid() and not b:valid() and not c:valid() and not d:valid() and other:valid())
            maze.events.emit("ping")
        )");
        w.step(1);
        w.lua("assert(not maze.state.late and maze.find('other'))");
        CHECK(w.registry.size() == 1);
    }
    SUBCASE("a parent can give a child away") {
        w.lua(R"(
            local make = maze.state.make
            local knight = make("knight"); local sword = make("sword", knight); local gem = make("gem", sword)
            knight:script().on_end = function(self) sword:set_parent(nil) end
            knight:destroy()
            assert(maze.state.log == "knight " and sword:valid() and gem:valid() and maze.find("sword") == sword)
        )");
        w.step(1);
        CHECK(w.registry.size() == 2);
    }
    SUBCASE("a child that comes during on_destroy") {
        w.lua(R"(
            local make = maze.state.make
            local a = make("a"); local b = make("b", a)
            b:script().on_end = function() make("late", a) end
            a:destroy()
            assert(maze.state.log == "a b late ", maze.state.log)
        )");
        w.step(1);
        CHECK(w.registry.size() == 0);
    }
    SUBCASE("an error in one does not stop the others") {
        w.lua(R"(
            local make = maze.state.make
            local a = make("a"); local b = make("b", a); local c = make("c", a)
            b:script().on_end = function() error("broken") end
            a:destroy()
            assert(maze.state.log == "a b c " and not c:valid())
        )");
        CHECK(w.last_error().find("broken") != std::string::npos);
        w.step(1);
        CHECK(w.registry.size() == 0);
    }
    SUBCASE("an endless family ends") {
        World limited(ScriptConfig{0.1});
        limited.script("scripts/log", R"(
            local T = {}
            function T:on_destroy()
                maze.create({ parent = self.entity, components = { Script = { script = "scripts/log" } } })
            end
            return T)");
        limited.fails("maze.create({ components = { Script = { script = 'scripts/log' } } }):destroy()",
                      "ran for more than 0.1 seconds");
        limited.step(1);
        CHECK(limited.registry.size() == 0);
    }
}

TEST_CASE("destroying a very large family") {
    World w(ScriptConfig{60.0});  // sanitizers are slow
    w.script("scripts/log", "return { on_destroy = function() maze.state.n = (maze.state.n or 0) + 1 end }");
    w.lua(R"(
        local top = maze.create({ components = { Script = { script = "scripts/log" } } })
        local last = top
        for i = 1, 3000 do
            last = maze.create({ parent = last, components = { Script = { script = "scripts/log" } } })
        end
        for i = 1, 3000 do maze.create({ parent = top, components = { Script = { script = "scripts/log" } } }) end
        top:destroy()
        assert(maze.state.n == 6001)
    )");
    w.step(1);
    CHECK(w.registry.size() == 0);
}

TEST_CASE("the mouse in scripts") {
    World w;
    w.lua("local x, y = maze.input.mouse_motion(); assert(x == 0 and y == 0 and maze.input.mouse_captured() == false)");
    REQUIRE(w.input.simulate("mouse:motion_x", 12).ok());
    REQUIRE(w.input.simulate("mouse:motion_y", -3).ok());
    w.input.begin_step();
    w.lua(R"(
        local x, y = maze.input.mouse_motion(); assert(x == 12 and y == -3)
        maze.input.capture_mouse(true); assert(maze.input.mouse_captured())
        maze.input.capture_mouse(false); assert(not maze.input.mouse_captured())
        maze.input.capture_mouse(true)
    )");
    CHECK(w.input.mouse_captured());
    w.input.clear();
    w.lua("assert(not maze.input.mouse_captured())");
    w.fails("maze.input.capture_mouse()", "maze.input.capture_mouse: argument 1 (captured) must be true or false");
}

TEST_CASE("maze.math for 3D") {
    World w;
    w.lua(R"(
        local m = maze.math
        local function near(...)
            local v = { ... }
            local n = #v // 2
            assert(#v % 2 == 0 and n > 0)
            for i = 1, n do assert(math.abs(v[i] - v[i + n]) < 1e-4, table.concat(v, " ")) end
        end
        local function all(f, ...) return f(...) end
        assert(m.approach(1, 5, 2) == 3 and m.approach(5, 1, 2) == 3 and m.approach(1, 2, 5) == 2 and m.approach(2, 2, 0) == 2)
        assert(m.approach_angle(170, -170, 5) == 175 and m.approach_angle(-170, 170, 5) == -175)
        assert(m.approach_angle(10, 12, 5) == 12 and m.approach_angle(359, 1, 5) == 1)
        assert(m.lerp_angle(350, 10, 0.5) == 360 and m.lerp_angle(0, 90, 0.5) == 45)
        assert(m.damp(0, 10, 5, 0) == 0 and m.damp(3, 3, 5, 1) == 3)
        near(m.damp(m.damp(0, 10, 4, 0.1), 10, 4, 0.1), m.damp(0, 10, 4, 0.2))   -- the same at any step length
        assert(m.dot(1, 2, 3, 4, 5, 6) == 32)
        local x, y, z = m.cross(1, 0, 0, 0, 1, 0); near(x, y, z, 0, 0, 1)
        -- roll about z, then pitch about x, then yaw about y
        x, y, z = m.rotate(0, 0, -1, 0, 90, 0); near(x, y, z, -1, 0, 0)
        x, y, z = m.rotate(0, 0, -1, 90, 0, 0); near(x, y, z, 0, 1, 0)
        x, y, z = m.rotate(1, 0, 0, 0, 0, 90); near(x, y, z, 0, 1, 0)
        x, y, z = m.rotate(1, 0, 0, 90, 90, 90); near(x, y, z, 1, 0, 0)
        x, y, z = m.combine_rotations(0, 30, 0, 0, 40, 0); near(x, y, z, 0, 70, 0)
        x, y, z = m.combine_rotations(0, 90, 0, 45, 0, 0); near(x, y, z, 45, 90, 0)
        x, y, z = m.slerp(0, 0, 0, 0, 90, 0, 0.5); near(x, y, z, 0, 45, 0)
        x, y, z = m.slerp(0, 170, 0, 0, -170, 0, 0.5); near(math.abs(y), 180)
        x, y, z = m.look_rotation(-1, 0, 0); near(x, y, z, 0, 90, 0)
        x, y, z = m.look_rotation(0, 1, -1); near(x, y, z, 45, 0, 0)
        x, y, z = m.look_rotation(0, 0, 0); assert(x == 0 and y == 0 and z == 0)
        x, y, z = m.axis_rotation(0, 2, 0, 30); near(x, y, z, 0, 30, 0)
        for yaw = -170, 170, 20 do
            for pitch = -80, 80, 20 do
                local fx, fy, fz = m.forward(yaw, pitch)
                local a, b = m.yaw_pitch(fx * 3, fy * 3, fz * 3); near(a, b, yaw, pitch)
                local rx, ry, rz = m.rotate(0, 0, -1, pitch, yaw, 0); near(fx, fy, fz, rx, ry, rz)
                local ox, oy, oz = m.orbit(1, 2, 3, yaw, pitch, 4)
                near(ox + fx * 4, oy + fy * 4, oz + fz * 4, 1, 2, 3)
                local gx, gz = m.ground_move(0, 1, yaw)
                local flat = math.cos(math.rad(pitch)); near(gx * flat, gz * flat, fx, fz)
            end
        end
        local yaw, pitch = m.yaw_pitch(0, 0, 0); assert(yaw == 0 and pitch == 0)
        yaw, pitch = m.yaw_pitch(0, 2, 0); assert(yaw == 0 and pitch == 90)
        x, z = m.ground_move(1, 0, 0); near(x, z, 1, 0)
        x, z = m.ground_move(1, 0, 90); near(x, z, 0, -1)
        x, z = m.ground_move(1, 1, 33); near(x * x + z * z, 1)
        x, z = m.ground_move(0.5, 0, 0); near(x, z, 0.5, 0)
    )");
    w.fails("maze.math.approach(1, 2, -1)", "maze.math.approach: step must not be negative");
    w.fails("maze.math.approach(1, 2)", "maze.math.approach: argument 3 (step)");
    w.fails("maze.math.approach_angle(1 / 0, 2, 1)",
            "maze.math.approach_angle: argument value must be a finite number");
    w.fails("maze.math.lerp_angle(1, 2)", "maze.math.lerp_angle: argument 3 (t)");
    w.fails("maze.math.damp(1, 2, -1, 1)", "maze.math.damp: rate must not be negative");
    w.fails("maze.math.damp(1, 2, 3)", "maze.math.damp: argument 4 (dt)");
    w.fails("maze.math.dot(1, 2, 3, 4, 5)", "maze.math.dot: argument 6 (z2)");
    w.fails("maze.math.cross(1, 2, 3, 4, 5, {})", "maze.math.cross: argument 6 (z2) must be a number, got a table");
    w.fails("maze.math.rotate(1, 2, 3, 4)", "maze.math.rotate: argument 5 (ry)");
    w.fails("maze.math.combine_rotations(1, 2, 3, 4)", "maze.math.combine_rotations: argument 5 (by)");
    w.fails("maze.math.slerp(1, 2, 3, 4, 5, 6)", "maze.math.slerp: argument 7 (t)");
    w.fails("maze.math.look_rotation(1, 2)", "maze.math.look_rotation: argument 3 (z)");
    w.fails("maze.math.axis_rotation(0, 0, 0, 5)", "the axis x, y, z must not be 0, 0, 0");
    w.fails("maze.math.yaw_pitch(1, 2)", "maze.math.yaw_pitch: argument 3 (z)");
    w.fails("maze.math.forward(1)", "maze.math.forward: argument 2 (pitch)");
    w.fails("maze.math.orbit(1, 2, 3, 4, 5)", "maze.math.orbit: argument 6 (distance)");
    w.fails("maze.math.ground_move(1, 2)", "maze.math.ground_move: argument 3 (yaw)");
}

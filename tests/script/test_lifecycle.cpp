// Script instances: callbacks, their order, destruction and spawning.
#include "world.hpp"

using namespace maze;
using maze::test::World;

namespace {

constexpr const char* kLogger = R"(
    local T = { properties = { a = 1, list = {1, 2} } }
    local function note(what) table.insert(maze.state, what) end
    maze.state = maze.state or {}
    function T:on_start() note("start") end
    function T:on_update(dt) note("update"); assert(dt == maze.time.step()) end
    function T:on_late_update(dt) note("late"); assert(dt == maze.time.step()) end
    function T:on_destroy() note("destroy") end
    return T
)";

}  // namespace

TEST_CASE("callbacks run in the documented order") {
    World w;
    w.actor("a", kLogger);
    w.step(2);
    w.lua(R"(assert(table.concat(maze.state, " ") == "start update late update late"))");
    w.lua(R"(maze.find("a"):destroy(); assert(maze.state[#maze.state] == "destroy"))");
    w.step(2);
    w.lua(R"(assert(#maze.state == 6))");
    CHECK_EQ(w.error_count(), 0);
}

TEST_CASE("each instance has its own data and properties") {
    World w;
    w.actor("a", R"(
        local T = { properties = { speed = 5, list = {1, 2}, deep = { x = 1 } } }
        function T:on_start() self.count = 0 end
        function T:bump(n) self.count = self.count + n; self.properties.deep.x = n; return self.count, self end
        return T)");
    const Entity b = w.registry.create();
    w.registry.add<Name>(b, {"b"});
    w.registry.add<Script>(b, {AssetId("scripts/a"), Json{{"speed", 9}, {"extra", "x"}}});
    w.step();
    w.lua(R"(
        local a, b = maze.find("a"), maze.find("b")
        assert(a:call("bump", 3) == 3 and a:call("bump", 3) == 6 and b:call("bump", 1) == 1)
        assert(select(2, a:call("bump", 0)) == a:script())
        a:call("bump", 7)
        assert(a:script().properties.deep.x == 7 and b:script().properties.deep.x == 1)
        assert(a:script().properties.speed == 5 and b:script().properties.speed == 9)
        assert(b:script().properties.extra == "x" and a:script().properties.extra == nil)
        assert(a:script().entity == a)
        assert(a:call("no_such_function") == nil)
        assert(getmetatable(a:script()) == false)
    )");
}

TEST_CASE("a script instance exists at once, on_start follows in the next step") {
    World w;
    w.script("scripts/child", R"(
        local T = {}
        function T:on_start() self.started_at = maze.time.now(); assert(self.owner == maze.find("parent")) end
        function T:on_update() self.updates = (self.updates or 0) + 1 end
        return T)");
    w.prefab("prefabs/child",
             R"({"version": 1, "components": {"Transform": {}, "Script": {"script": "scripts/child"}}})");
    w.actor("parent", R"(
        local T = {}
        function T:on_update()
            if self.child then return end
            self.child = maze.spawn("prefabs/child")
            self.child:script().owner = self.entity
            assert(self.child:script().started_at == nil)
        end
        return T)");
    w.step();
    w.lua(R"(local c = maze.find("parent"):script().child:script(); assert(c.started_at == nil and c.updates == nil))");
    w.step();
    w.lua(R"(local c = maze.find("parent"):script().child:script(); assert(c.started_at and c.updates == 1))");
    CHECK_EQ(w.error_count(), 0);
}

TEST_CASE("scripts of a scene see each other before their on_start") {
    World w;
    w.actor("first", R"(
        local T = {}
        function T:on_start() maze.find("second"):script().greeting = "hello" end
        return T)");
    w.actor("second", R"(
        local T = {}
        function T:on_start() assert(self.greeting == "hello") end
        return T)");
    w.step();
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("destroy during on_update") {
    World w;
    // The first one destroys the second, which must not be updated any more in this step.
    w.actor("a", R"(
        local T = {}
        function T:on_update()
            local b = maze.find("b")
            if not b then return end
            b:destroy()
            assert(not b:valid() and maze.find("b") == nil)
            assert(not pcall(b.name, b))
            self.entity:destroy()
            assert(not self.entity:valid())
        end
        function T:on_late_update() error("must not run") end
        return T)");
    w.actor("b", R"(
        local T = {}
        function T:on_update() error("must not run") end
        function T:on_destroy() maze.state.name = self.entity:name(); maze.state.destroyed = true end
        return T)");
    w.step();
    CHECK_EQ(w.last_error(), "");
    CHECK_EQ(w.registry.size(), 0);
    w.lua(R"(assert(maze.state.destroyed and maze.state.name == "b"))");
}

TEST_CASE("destroy and spawn inside on_destroy") {
    World w;
    w.prefab("prefabs/boom", R"({"version": 1, "name": "boom", "tags": ["effect"], "components": {"Transform": {}}})");
    w.actor("a", R"(
        local T = {}
        function T:on_destroy()
            self.runs = (self.runs or 0) + 1
            assert(self.runs == 1)
            assert(self.entity:valid() and maze.find("a") == nil and #maze.find_all("t") == 0)
            self.entity:destroy()
            local x, y = self.entity:position()
            maze.spawn("prefabs/boom", { x = x, y = y })
            local b = maze.find("b")
            if b then b:destroy() end
        end
        return T)");
    w.actor("b", R"(
        local T = {}
        function T:on_destroy() maze.state.b = true end
        return T)");
    w.step();
    w.lua(R"(
        local a = maze.find("a")
        a:add_tag("t")
        a:set_position(7, 8)
        a:destroy()
        assert(not a:valid() and maze.state.b)
        local x, y = maze.find("boom"):position()
        assert(x == 7 and y == 8)
    )");
    CHECK_EQ(w.last_error(), "");
    w.step();
    CHECK_EQ(w.registry.size(), 1);
}

TEST_CASE("spawning many entities while others are updated") {
    World w;
    w.script("scripts/spawner", R"(
        local T = {}
        function T:on_update()
            maze.state.updates = (maze.state.updates or 0) + 1
            if #maze.find_all("s") < 200 then
                for i = 1, 3 do maze.spawn("prefabs/s", { x = i }) end
            end
        end
        return T)");
    w.prefab(
        "prefabs/s",
        R"({"version": 1, "tags": ["s"], "components": {"Transform": {}, "Script": {"script": "scripts/spawner"}}})");
    w.lua(R"(maze.spawn("prefabs/s"))");
    w.step();
    w.lua(R"(assert(maze.state.updates == 1 and #maze.find_all("s") == 4))");
    w.step();
    w.lua(R"(assert(maze.state.updates == 5 and #maze.find_all("s") == 16))");
    w.step(4);
    w.lua(R"(for _, e in ipairs(maze.find_all("s")) do e:destroy() end)");
    w.step();
    CHECK_EQ(w.registry.size(), 0);
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("stale handles") {
    World w;
    w.actor("a", "return {}");
    w.step();
    w.lua(R"(maze.state.old = maze.find("a"); maze.state.old:destroy())");
    w.step();
    const Entity again = w.registry.create();
    CHECK_EQ(again.index, 0);
    w.registry.add<Name>(again, {"new"});
    w.lua(R"(
        local old, new = maze.state.old, maze.find("new")
        assert(old ~= new and not old:valid() and new:valid())
        assert(tostring(old) == "destroyed entity" and tostring(new) == 'entity "new"')
        for _, f in ipairs({ "destroy", "name", "position", "rotation", "scale", "velocity", "mass", "script" }) do
            local ok, message = pcall(old[f], old)
            assert(not ok and message:find("entity:" .. f .. ": the entity was destroyed", 1, true), message)
        end
        local t = { [new] = "found" }
        collectgarbage = nil
        for i = 1, 1000 do local garbage = {} end
        assert(t[maze.find("new")] == "found")
    )");
    w.fails(R"(maze.state.old:set_position(1, 2))", "entity:set_position: the entity was destroyed");
    w.fails(R"(maze.timer.after(1, print, maze.state.old))", "argument owner is an entity that was destroyed");
}

TEST_CASE("contacts reach both scripts") {
    World w;
    constexpr const char* kScript = R"(
        local T = {}
        function T:on_start() self.log = {} end
        function T:on_contact_begin(other, c) table.insert(self.log, { "begin", other, c }) end
        function T:on_contact_end(other, c) table.insert(self.log, { "end", other, c, other:valid() }) end
        return T)";
    const Entity floor = w.actor("floor", kScript);
    const Entity ball = w.actor("ball", kScript);
    const Entity zone = w.actor("zone", kScript);
    w.add<Collider>(floor, [&](auto& c) { c.size = {200.0f, 20.0f}; });
    w.registry.get<Transform>(floor).position = {0.0f, 100.0f, 0.0f};
    w.add<Collider>(ball, [&](auto& c) { c.size = {20.0f, 20.0f}; });
    w.add<RigidBody>(ball, [&](auto& c) {
        c.velocity = {0.0f, 300.0f};
        c.fixed_rotation = true;
    });
    w.add<Collider>(zone, [&](auto& c) {
        c.size = {50.0f, 10.0f};
        c.sensor = true;
    });
    w.registry.get<Transform>(zone).position = {0.0f, 50.0f, 0.0f};
    w.step(40);
    w.lua(R"(
        local ball, floor, zone = maze.find("ball"), maze.find("floor"), maze.find("zone")
        local z = zone:script().log
        assert(#z == 2 and z[1][1] == "begin" and z[1][2] == ball and z[2][1] == "end" and z[2][4])
        assert(z[1][3].sensor == true and z[1][3].x == nil and z[1][3].normal_x == nil)
        local b
        for _, entry in ipairs(ball:script().log) do if entry[2] == floor then b = entry end end
        assert(b[1] == "begin" and b[3].sensor == false)
        assert(math.abs(b[3].normal_y + 1) < 0.01 and math.abs(b[3].normal_x) < 0.01, b[3].normal_y)
        assert(math.abs(b[3].y - 90) < 5)
        assert(math.abs(floor:script().log[1][3].normal_y - 1) < 0.01)
        ball:destroy()
    )");
    w.step(2);
    w.lua(R"(
        local log = maze.find("floor"):script().log
        assert(#log == 2 and log[2][1] == "end" and log[2][4] == false)
    )");
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("destroy during on_contact_begin") {
    World w;
    constexpr const char* kScript = R"(
        local T = {}
        function T:on_contact_begin(other)
            maze.state.begins = (maze.state.begins or 0) + 1
            other:has_tag("x")
            self.entity:destroy()
        end
        function T:on_contact_end(other) error("no begin, no end") end
        return T)";
    for (const char* name : {"a", "b"}) {
        const Entity e = w.actor(name, kScript);
        w.registry.add<Collider>(e);
        w.registry.add<RigidBody>(e);
    }
    w.step(3);
    CHECK_EQ(w.last_error(), "");
    CHECK_EQ(w.registry.size(), 1);   // the second script is not told about an entity that is gone
    w.lua("assert(maze.state.begins == 1)");
}

TEST_CASE("a contact before on_start is delivered after it") {
    World w;
    w.script("scripts/bullet", R"(
        local T = {}
        function T:on_start() self.ready = true end
        function T:on_contact_begin(other) assert(self.ready); maze.state.hit = other:name() end
        return T)");
    w.prefab("prefabs/bullet", R"({"version": 1, "components": {"Transform": {}, "RigidBody": {},
        "Collider": {"size": [4, 4], "sensor": true}, "Script": {"script": "scripts/bullet"}}})");
    const Entity wall = w.actor("wall", R"(
        local T = {}
        function T:on_update() if not self.done then self.done = true; maze.spawn("prefabs/bullet") end end
        return T)");
    w.registry.add<Collider>(wall);
    w.step(3);
    CHECK_EQ(w.last_error(), "");
    w.lua(R"(assert(maze.state.hit == "wall"))");
}

TEST_CASE("pause") {
    World w;
    constexpr const char* kCounter = R"(
        local T = { runs_when_paused = %s }
        function T:on_start() self.n = 0; self.late = 0 end
        function T:on_update() self.n = self.n + 1 end
        function T:on_late_update() self.late = self.late + 1 end
        return T)";
    std::string game = kCounter, menu = kCounter;
    game.replace(game.find("%s"), 2, "false");
    menu.replace(menu.find("%s"), 2, "true");
    w.actor("game", game);
    w.actor("menu", menu);
    w.step();
    w.lua(
        R"(maze.scene.set_paused(true); assert(maze.scene.paused()); maze.timer.after(0, function() maze.state.fired = true end))");
    w.actor("late_game", game);
    w.actor("late_menu", menu);
    w.step(3);
    w.lua(R"(
        assert(maze.find("game"):script().n == 1 and maze.find("game"):script().late == 1)
        assert(maze.find("menu"):script().n == 4 and maze.find("menu"):script().late == 4)
        assert(maze.find("late_game"):script().n == nil and maze.find("late_menu"):script().n == 3)
        assert(not maze.state.fired)
        maze.scene.set_paused(false)
    )");
    w.step();
    w.lua(
        R"(assert(maze.find("game"):script().n == 2 and maze.find("late_game"):script().n == 1 and maze.state.fired))");
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("a scene change ends instances, timers and handlers, but not maze.state") {
    World w;
    w.script("scripts/s", R"(
        local T = {}
        function T:on_start()
            maze.timer.every(0, function() maze.state.ticks = (maze.state.ticks or 0) + 1 end)
            maze.events.on("ping", function() maze.state.pings = (maze.state.pings or 0) + 1 end)
        end
        function T:on_destroy() maze.state.destroyed = true end
        return T)");
    w.asset("scenes/one", "scene", "one.json", R"({"version": 1, "entities": [
        {"name": "x", "components": {"Script": {"script": "scripts/s"}}}]})");
    w.asset("scenes/two", "scene", "two.json", R"({"version": 1, "entities": [{"name": "y"}]})");
    REQUIRE(w.scenes->load_now(AssetId("scenes/one")).ok());
    w.step(2);
    w.lua(R"(maze.events.emit("ping"); assert(maze.scene.current() == "scenes/one" and not maze.scene.loading())
             maze.scene.load("scenes/two"); assert(maze.scene.loading()))");
    for (int i = 0; i < 500 && w.scenes->loading(); ++i) {
        w.assets.wait_all();
        w.step();
    }
    w.lua(R"(assert(maze.scene.current() == "scenes/two" and maze.find("y") and not maze.find("x"))
             maze.state.ticks = 0; maze.state.pings = 0; maze.events.emit("ping"))");
    w.step(3);
    w.lua("assert(maze.state.ticks == 0 and maze.state.pings == 0 and not maze.state.destroyed)");
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("changing the Script component") {
    World w;
    w.actor("a", "return { properties = { v = 1 }, kind = 'a' }");
    w.script("scripts/other", "return { properties = { v = 2 }, kind = 'other' }");
    w.registry.create();
    w.step();
    w.lua(R"(
        local e = maze.find("a")
        e:set("Script", { properties = { v = 5 } })
        assert(e:script().properties.v == 5)
        e:set("Script", { script = "scripts/other" })
        assert(e:script().kind == "other" and e:script().properties.v == 5)
        e:remove("Script")
        assert(e:script() == nil and e:call("x") == nil)
        e:add("Script", { script = "scripts/a", properties = {} })
        assert(e:script().kind == "a" and e:script().properties.v == 1)
    )");
    w.step();
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("reset forgets everything") {
    World w;
    w.actor("a", kLogger);
    w.step();
    w.lua("maze.state.x = 1; global = 2");
    w.scripts->reset();
    w.lua("assert(maze.state.x == nil and global == nil)");
    w.step();
    w.lua(R"(assert(table.concat(maze.state, " ") == "start update late"))");
}

TEST_CASE("on_animation_end") {
    World w;
    w.asset("animations/a", "animation", "a.json",
            R"({"version": 1, "frame_size": [8, 8], "columns": 2, "clips": {
                "die": {"frames": [0, 1], "fps": 30, "loop": false}, "walk": {"frames": [0, 1], "fps": 30}}})");
    const Entity e = w.actor("a", R"(
        local T = {}
        function T:on_start() self.ends = {}; self.entity:play("die") end
        function T:on_animation_end(clip) table.insert(self.ends, clip) end
        return T)");
    w.assets.load_now<AnimationSet>(AssetId("animations/a"));
    w.registry.add<Sprite>(e);
    w.add<SpriteAnimation>(e, [&](auto& c) {
        c.animation = AssetId("animations/a");
        c.clip = "walk";
    });
    w.step(10);
    w.lua(R"(local s = maze.find("a"):script(); assert(#s.ends == 1 and s.ends[1] == "die"))");
    // A clip that ended starts again; one that plays does not.
    w.lua(R"(maze.find("a"):play("die"))");
    w.step(2);
    w.lua(R"(maze.find("a"):play("die"))");
    w.step(3);
    w.lua(R"(assert(#maze.find("a"):script().ends == 2); maze.find("a"):play("walk"))");
    w.step(2);
    const float time = w.registry.get<SpriteAnimation>(e).time;
    w.lua(R"(maze.find("a"):play("walk"))");
    CHECK_EQ(w.registry.get<SpriteAnimation>(e).time, time);
    w.lua(R"(maze.find("a"):play("walk", true))");
    CHECK_EQ(w.registry.get<SpriteAnimation>(e).time, 0.0f);
    w.fails(R"(maze.find("a"):play("fly"))", "has no clip \"fly\"");
    w.fails(R"(maze.find("a"):play("walk", 1))",
            "entity:play: argument 2 (restart) must be true or false, got a number");
}

TEST_CASE("an entity destroyed before its on_start") {
    World w;
    w.script("scripts/s", R"(
        local T = {}
        function T:on_start() error("must not run") end
        function T:on_destroy() maze.state.destroyed = self.entity:name() end
        return T)");
    w.prefab("prefabs/s", R"({"version": 1, "name": "s", "components": {"Script": {"script": "scripts/s"}}})");
    w.lua(R"(maze.spawn("prefabs/s"):destroy(); assert(maze.state.destroyed == "s" and maze.find("s") == nil))");
    w.step(2);
    CHECK_EQ(w.last_error(), "");
    CHECK_EQ(w.registry.size(), 0);
}

TEST_CASE("the startup script fills maze.state before the first scene") {
    World w;
    w.lua(R"(
        maze.state.score = 3
        maze.timer.after(0, function() maze.state.score = 0 end)
        maze.events.on("e", function() maze.state.score = 0 end)
    )");
    REQUIRE(w.scenes->load_document(Json{{"version", 1}, {"entities", Json::array()}}).ok());
    w.step(2);
    w.lua(R"(maze.events.emit("e"); assert(maze.state.score == 3))");
}

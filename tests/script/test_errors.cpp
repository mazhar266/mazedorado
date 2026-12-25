// Error reports, the time limit and the sandbox.
#include "world.hpp"

#include "maze/core/log.hpp"

using namespace maze;
using maze::test::World;

namespace {

ScriptConfig fast() { return {.max_callback_seconds = 0.05}; }

bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

}  // namespace

TEST_CASE("an error report has script, line, entity, callback and call stack") {
    World w;
    w.actor("player", R"(local T = {}
local function aim(target)
    return target.x
end
function T:on_update()
    local x = aim(nil)
    return x
end
return T)");
    const std::uint64_t before = log::recent().empty() ? 0 : log::recent().back().sequence;
    w.step(3);
    REQUIRE_EQ(w.scripts->errors().size(), 1);   // it stops after the first error
    const ScriptError& error = w.scripts->errors()[0];
    CHECK_EQ(error.script, AssetId("scripts/player"));
    CHECK_EQ(error.entity, "player");
    CHECK_MESSAGE(error.message.starts_with("scripts/player:3: attempt to index a nil value (local 'target')"),
                  error.message);
    CHECK_MESSAGE(contains(error.message, "stack traceback:"), error.message);
    CHECK_MESSAGE(contains(error.message, "scripts/player:6:"), error.message);
    std::string text;
    for (const auto& m : log::recent(before)) {
        if (m.level == log::Level::Error) text += m.text;
    }
    CHECK_MESSAGE(contains(text, "(local 'target')\n  entity \"player\", on_update\n"), text);
    w.scripts->clear_errors();
    CHECK(w.scripts->errors().empty());
    CHECK_EQ(w.error_count(), 1);
}

TEST_CASE("an error in each callback stops only that script") {
    for (const std::string name : {"on_start", "on_update", "on_late_update", "on_contact_begin", "on_contact_end",
                                   "on_animation_end", "on_destroy"}) {
        CAPTURE(name);
        World w;
        const Entity bad = w.actor("bad", "local T = {}\nfunction T:" + name + "() error('oops') end\n" +
                                              "function T:after() maze.state.called = true; return 1 end\nreturn T");
        w.actor("good", R"(
            local T = {}
            function T:on_start() self.n = 0 end
            function T:on_update() self.n = self.n + 1 end
            return T)");
        w.registry.add<Collider>(bad);
        w.registry.add<Sprite>(bad);
        const Entity other = w.registry.create();
        w.registry.add<Transform>(other);
        w.registry.add<Collider>(other);
        w.registry.add<RigidBody>(other);
        w.asset("animations/a", "animation", "a.json", R"({"version": 1, "frame_size": [8, 8], "columns": 1,
            "clips": {"c": {"frames": [0], "fps": 60, "loop": false}}})");
        w.assets.load_now<AnimationSet>(AssetId("animations/a"));
        w.add<SpriteAnimation>(bad, [&](auto& c) {
            c.animation = AssetId("animations/a");
            c.clip = "c";
        });
        w.step(4);
        w.registry.get<Transform>(other).position.x = 1000.0f;
        w.step(4);
        if (name == "on_destroy") {
            CHECK_EQ(w.error_count(), 0);
            w.lua(R"(maze.find("bad"):destroy())");
            w.step();
            CHECK_FALSE(w.registry.valid(bad));
        } else {
            w.lua(R"(assert(maze.find("bad"):call("after") == nil and not maze.state.called))");
        }
        w.lua(R"(assert(maze.find("good"):script().n >= 8))");
        CHECK_EQ(w.error_count(), 1);
        CHECK_MESSAGE(contains(w.last_error(), "scripts/bad:2: oops"), w.last_error());
    }
}

TEST_CASE("errors in timers and event handlers end only those") {
    World w;
    w.lua(R"(
        maze.timer.every(0, function() maze.state.t = (maze.state.t or 0) + 1; error("timer") end)
        maze.timer.after(0, function() error("once") end)
        maze.timer.every(0, function() maze.state.good = (maze.state.good or 0) + 1 end)
        maze.events.on("e", function() maze.state.e = (maze.state.e or 0) + 1; error("handler") end)
        maze.events.on("e", function() maze.state.f = (maze.state.f or 0) + 1 end)
    )");
    w.step(3);
    w.lua(R"(assert(maze.state.t == 1 and maze.state.good == 3)
             maze.events.emit("e"); maze.events.emit("e"); assert(maze.state.e == 1 and maze.state.f == 2))");
    CHECK_EQ(w.error_count(), 3);
    CHECK(contains(w.last_error(), "chunks/c1:5: handler"));
    CHECK_EQ(w.scripts->errors().back().script, AssetId("chunks/c1"));
}

TEST_CASE("scripts that cannot be loaded") {
    World w;
    w.actor("syntax", "local T = {\nreturn T");
    w.actor("number", "return 5");
    w.actor("nothing", "local x = 1");
    w.actor("props", "return { properties = 5 }");
    w.actor("runtime", "local x = nil + 1");
    const Entity missing = w.registry.create();
    w.registry.add<Script>(missing, {AssetId("scripts/none"), Json::object()});
    const Entity wrong = w.registry.create();
    w.asset("scenes/x", "scene", "x.json", R"({"version": 1, "entities": []})");
    w.registry.add<Script>(wrong, {AssetId("scenes/x"), Json::object()});
    w.step(3);
    REQUIRE_EQ(w.scripts->errors().size(), 7);   // once each
    const auto errors = w.scripts->errors();
    CHECK_MESSAGE(contains(errors[0].message, "scripts/syntax:2:"), errors[0].message);
    CHECK_MESSAGE(contains(errors[1].message, "must return a table, got a number"), errors[1].message);
    CHECK_MESSAGE(contains(errors[2].message, "must return a table, got nil"), errors[2].message);
    CHECK_MESSAGE(contains(errors[3].message, "properties must be a table"), errors[3].message);
    CHECK_MESSAGE(contains(errors[4].message, "scripts/runtime:1:"), errors[4].message);
    CHECK_MESSAGE(contains(errors[5].message, "there is no script \"scripts/none\""), errors[5].message);
    CHECK_MESSAGE(contains(errors[6].message, "has the type scene"), errors[6].message);
    CHECK_FALSE(w.scripts->run_startup(AssetId("scripts/none")).ok());
    CHECK_FALSE(w.scripts->run_startup(AssetId("scripts/syntax")).ok());
}

TEST_CASE("at most 100 errors are kept") {
    World w;
    for (int i = 0; i < 120; ++i)
        w.lua("maze.timer.after(0, function() error('n" + std::to_string(i) + "', 0) end)");
    w.step();
    CHECK_EQ(w.error_count(), 120);
    REQUIRE_EQ(w.scripts->errors().size(), 100);
    CHECK(w.scripts->errors()[0].message.starts_with("n20"));
}

TEST_CASE("unusual error values") {
    World w;
    w.fails("error()", "error value is a nil");
    w.fails("error({})", "error value is a table");
    w.fails("error(setmetatable({}, { __tostring = function() return 'custom' end }))", "custom");
    w.fails("error(setmetatable({}, { __tostring = function() error('again') end }))", "again");
    w.fails("local function f() return f() + 1 end f()", "stack overflow");
    w.fails("local function f() maze.events.emit('x') end maze.events.on('x', f) f() error('end')", "end");
    CHECK(w.error_of("error(('x'):rep(100000))").size() >= 100000);
}

TEST_CASE("endless loops are stopped") {
    const char* loops[] = {
        "while true do end",
        "while true do pcall(function() while true do end end) end",
        "while true do pcall(error) end",
        "while true do xpcall(function() while true do end end, function() while true do end end) end",
        "xpcall(function() while true do end end, function() while true do end end)",
        "xpcall(error, function() while true do end end)",
        "pcall(pcall, pcall, function() while true do end end) while true do end",
        "while true do coroutine.resume(coroutine.create(function() while true do end end)) end",
        "coroutine.wrap(function() while true do end end)()",
        "while true do pcall(coroutine.wrap(function() while true do end end)) end",
        "coroutine.wrap(function() pcall(function() while true do end end) while true do end end)()",
        // A coroutine that was stopped must not run its __close functions without the limit.
        R"(coroutine.wrap(function()
               local x <close> = setmetatable({}, { __close = function() while true do end end })
               while true do end
           end)())",
        R"(local x <close> = setmetatable({}, { __close = function() while true do end end })
           while true do end)",
        "table.sort({3, 2, 1}, function(a, b) while true do end end)",
        "string.gsub('abc', '.', function() while true do end end)",
        "local t = setmetatable({}, { __index = function() while true do end end }) return t.x",
        "maze.log.info(setmetatable({}, { __tostring = function() while true do end end }))",
        "error(setmetatable({}, { __tostring = function() while true do end end }))",
        "maze.events.on('x', function() while true do end end) maze.events.emit('x') while true do end",
        "local t = {} for i = 1, 60 do t = {t, t} end maze.save.write('x', t)",
        "goto a ::a:: goto a",
    };
    for (const char* loop : loops) {
        CAPTURE(loop);
        World w(fast());
        const auto start = std::chrono::steady_clock::now();
        const std::string error = w.error_of(loop);
        const std::chrono::duration<double> time = std::chrono::steady_clock::now() - start;
        CHECK_MESSAGE(contains(error, "ran for more than 0.05 seconds"), error);
        CHECK_LT(time.count(), 2.0);
        w.lua("local n = 0 for i = 1, 10000 do n = n + i end");   // the next callback has its own time
    }
}

TEST_CASE("a stopped coroutine cannot be closed later") {
    World w(fast());
    w.error_of(R"(
        maze.state.co = coroutine.create(function()
            local x <close> = setmetatable({}, { __close = function() while true do end end })
            while true do end
        end)
        coroutine.resume(maze.state.co))");
    w.lua(R"(
        assert(coroutine.status(maze.state.co) == "dead")
        local ok, message = coroutine.close(maze.state.co)
        assert(ok == false and message == "the coroutine ran for too long")
        assert(not coroutine.resume(maze.state.co)))");
}

TEST_CASE("an endless loop in on_update stops that script") {
    World w(fast());
    w.actor("loop", "local T = {} function T:on_update() while true do end end return T");
    w.actor("good", "local T = { n = 0 } function T:on_update() self.n = self.n + 1 end return T");
    w.step(4);
    CHECK_EQ(w.error_count(), 1);
    w.lua(R"(assert(maze.find("good"):script().n == 4))");
}

TEST_CASE("an endless loop in on_destroy still destroys the entity") {
    World w(fast());
    const Entity e = w.actor("loop", "local T = {} function T:on_destroy() while true do end end return T");
    w.step();
    CHECK_NE(w.error_of(R"(maze.find("loop"):destroy())"), "");
    w.step();
    CHECK_FALSE(w.registry.valid(e));
}

TEST_CASE("pcall and coroutines work as usual") {
    World w;
    w.lua(R"(
        local ok, a, b = pcall(function(...) return ... end, 1, 2)
        assert(ok and a == 1 and b == 2)
        local ok, m = pcall(error, "x")
        assert(not ok and m == "x")
        assert(select("#", pcall(error)) == 2)
        local ok, m = xpcall(function(a) error(a, 0) end, function(m) return m .. "!" end, "y")
        assert(not ok and m == "y!")
        assert(select(2, xpcall(function(...) return select("#", ...) end, print, 1, nil, nil)) == 3)
        assert(not pcall(xpcall, print))

        local co = coroutine.create(function(a)
            local b = coroutine.yield(a + 1)
            local ok, c = pcall(function() return coroutine.yield(b + 1) end)
            assert(ok)
            error("end " .. c, 0)
        end)
        assert(select(2, coroutine.resume(co, 1)) == 2)
        assert(select(2, coroutine.resume(co, 5)) == 6)
        local ok, m = coroutine.resume(co, 9)
        assert(not ok and m == "end 9" and coroutine.status(co) == "dead")
        assert(select(2, coroutine.resume(co)) == "cannot resume dead coroutine")

        local list = {}
        for i in coroutine.wrap(function() for i = 1, 3 do coroutine.yield(i) end end) do list[#list + 1] = i end
        assert(#list == 3)
        local closed
        local f = coroutine.wrap(function()
            local x <close> = setmetatable({}, { __close = function() closed = true end })
            error("in wrap")
        end)
        local ok, m = pcall(f)
        assert(not ok and m:find("in wrap") and closed)
        local co2 = coroutine.create(function()
            local x <close> = setmetatable({}, { __close = function() closed = 2 end })
            coroutine.yield()
        end)
        coroutine.resume(co2)
        assert(coroutine.close(co2) == true and closed == 2)
        -- Engine functions and callbacks from inside a coroutine.
        local e = maze.create({ name = "c" })
        maze.events.on("co", function(x) maze.state.co = x end)
        coroutine.wrap(function() maze.events.emit("co", 4); e:set_name("d"); e:destroy() end)()
        assert(maze.state.co == 4)
        assert(not pcall(setmetatable, 1, {}) and not pcall(setmetatable, {}, 1))
        local t = setmetatable({}, { __metatable = "locked" })
        assert(getmetatable(t) == "locked" and not pcall(setmetatable, t, {}))
        assert(getmetatable(setmetatable({}, nil)) == nil)
    )");
}

TEST_CASE("only the documented functions exist") {
    World w;
    w.lua(R"(
        for _, name in ipairs({ "io", "debug", "package", "load", "loadfile", "dofile", "loadstring", "collectgarbage" }) do
            assert(_G[name] == nil, name)
        end
        local known = {}
        for name in ([[_G _VERSION assert error getmetatable ipairs math maze next os pairs pcall print rawequal
                rawget rawlen rawset require select setmetatable string table coroutine tonumber tostring type utf8
                warn xpcall]]):gmatch("%S+") do known[name] = true end
        for name in pairs(_G) do assert(known[name], "unexpected global " .. tostring(name)) end
        local names = {}
        for name in pairs(os) do names[#names + 1] = name end
        table.sort(names)
        assert(table.concat(names, " ") == "clock date difftime time")
        assert(type(os.time()) == "number" and type(os.date()) == "string" and os.clock() >= 0)
        assert(string.dump == nil and utf8.char(228) == "ä" and math.floor(2.5) == 2)
    )");
}

TEST_CASE("ways out of the sandbox") {
    World w;
    // Bytecode is refused, also as a script file.
    w.script("scripts/binary", std::string("\x1bLua\x54\x00\x19\x93", 8));
    w.fails(R"(require("scripts/binary"))", "attempt to load a binary chunk");
    w.fails(R"(setmetatable({}, { __gc = function() end }))", "'__gc' is not available");
    // The types of the engine cannot be reached or changed.
    w.lua(R"(
        local e = maze.create({ name = "e" })
        assert(getmetatable(e) == false)
        assert(not pcall(setmetatable, e, {}))
        assert(not pcall(rawset, e, "x", 1) and not pcall(rawget, e, "x"))
        assert(not pcall(function() e.x = 1 end))
        assert(e.__gc == nil and e.__index == nil and e.__metatable == nil and e.__name == nil)
        for _, value in ipairs({ 1, "x", {}, print, true, coroutine.create(print), setmetatable({}, { __name = "Entity" }) }) do
            local ok, message = pcall(e.name, value)
            assert(not ok and message:find("must be called on an entity with a colon", 1, true), message)
        end
        assert(not pcall(e.name))
        assert(getmetatable("").__index == string)
        for _, api in pairs(maze) do assert(type(api) ~= "userdata" and getmetatable(api) == nil) end
        for _, id in ipairs({ "../../etc/passwd", "/etc/passwd", "scripts/../x", "", "a\0b", "C:\\x" }) do
            assert(not pcall(require, id))
        end
    )");
    // Scripts that damage the shared tables do not harm the engine.
    w.actor("a", "local T = {} function T:on_update() self.n = 1 end return T");
    w.scripts->clear_errors();
    w.lua("for k in pairs(maze) do if k ~= 'state' then maze[k] = nil end end local g = _G for k in next, g do g[k] = "
          "nil end");
    w.step(2);
    CHECK_EQ(w.last_error(), "");
    w.scripts->reset();
    w.lua("assert(maze.spawn)");
}

TEST_CASE("strange script instances do not harm the engine") {
    World w;
    w.actor("a", R"(
        local T = {}
        function T:on_start() self.entity = nil; self.properties = 5; self.on_update = 7 end
        return T)");
    w.actor("b", "return setmetatable({}, { __index = function(t, k) error('index ' .. k) end })");
    w.step(2);
    CHECK_EQ(w.error_count(), 2);
    CHECK_MESSAGE(contains(w.scripts->errors()[0].message, "index on_start"), w.scripts->errors()[0].message);
    CHECK_MESSAGE(contains(w.scripts->errors()[1].message, "attempt to call a number value"),
                  w.scripts->errors()[1].message);
    CHECK(w.scripts->reload(AssetId("scripts/a")).ok());
}

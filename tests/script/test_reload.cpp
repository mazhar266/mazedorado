// Hot reload and require.
#include "world.hpp"

using namespace maze;
using maze::test::World;

TEST_CASE("reload replaces functions and keeps data") {
    World w;
    w.actor("a", R"(
        local T = { properties = { speed = 1, gone = 1 } }
        function T:on_start() self.n = 10 end
        function T:value() return "old" end
        return T)");
    w.step();
    w.lua(R"(local s = maze.find("a"):script(); s.properties.speed = 7; s.properties.gone = nil)");
    w.write("scripts/a.lua", R"(
        local T = { properties = { speed = 2, gone = 1, added = { 1, 2 } } }
        function T:on_start() error("not again") end
        function T:on_reload() self.reloaded = (self.reloaded or 0) + 1 end
        function T:value() return "new" .. self.n end
        return T)");
    CHECK(w.scripts->reload(AssetId("scripts/a")).ok());
    w.step();
    w.lua(R"(
        local a = maze.find("a")
        local s = a:script()
        assert(a:call("value") == "new10" and s.reloaded == 1)
        assert(s.properties.speed == 7 and s.properties.gone == nil and s.properties.added[2] == 2)
    )");
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("a file with an error changes nothing") {
    World w;
    w.actor("a", "local T = {} function T:value() return 'old' end return T");
    w.step();
    for (const char* bad : {"local T = {", "error('at load')", "return 5", "return { properties = 1 }"}) {
        CAPTURE(bad);
        w.write("scripts/a.lua", bad);
        CHECK_FALSE(w.scripts->reload(AssetId("scripts/a")).ok());
        w.step();
        w.lua(R"(assert(maze.find("a"):call("value") == "old"))");
    }
    CHECK_EQ(w.error_count(), 4);
    CHECK_FALSE(w.scripts->reload(AssetId("scripts/none")).ok());
}

TEST_CASE("a script that stopped runs again after its file changed") {
    World w;
    w.actor("update",
            "local T = {} function T:on_start() self.n = 5 end function T:on_update() error('x') end return T");
    w.actor("start", "local T = {} function T:on_start() self.a = 1; error('x') end return T");
    w.actor("syntax", "return {");
    w.step(2);
    CHECK_EQ(w.error_count(), 3);
    w.write("scripts/update.lua", "local T = {} function T:on_update() self.n = self.n + 1 end return T");
    w.write("scripts/start.lua", "local T = {} function T:on_start() self.b = 2 end return T");
    w.write("scripts/syntax.lua", "local T = {} function T:on_start() self.c = 3 end return T");
    for (const char* id : {"scripts/update", "scripts/start", "scripts/syntax"})
        CHECK(w.scripts->reload(AssetId(id)).ok());
    w.step(2);
    w.lua(R"(assert(maze.find("update"):script().n == 7 and maze.find("start"):script().b == 2)
             assert(maze.find("syntax"):script().c == 3))");
    CHECK_EQ(w.error_count(), 3);
}

TEST_CASE("an error in on_reload stops the script") {
    World w;
    w.actor("a", "local T = {} function T:on_reload() error('in reload') end return T");
    w.step();
    CHECK(w.scripts->reload(AssetId("scripts/a")).ok());
    CHECK(w.last_error().find("in reload") != std::string::npos);
    w.lua(R"(assert(maze.find("a"):call("on_reload") == nil))");
}

TEST_CASE("the asset manager reloads changed scripts") {
    World w;
    w.actor("a", "local T = {} function T:value() return 1 end return T");
    w.step();
    w.write("scripts/a.lua", "local T = {} function T:value() return 2 end return T");
    w.assets.reload(AssetId("scripts/a"));
    w.assets.wait_all();
    w.step(2);
    w.lua(R"(assert(maze.find("a"):call("value") == 2))");
    w.write("scripts/a.lua", "local T = {");
    w.assets.reload(AssetId("scripts/a"));
    w.assets.wait_all();
    w.step(2);
    w.lua(R"(assert(maze.find("a"):call("value") == 2))");
    CHECK_EQ(w.error_count(), 1);
}

TEST_CASE("require") {
    World w;
    w.script("lib/items", R"(
        maze.state.runs = (maze.state.runs or 0) + 1
        local M = { count = 0 }
        function M.add() M.count = M.count + 1; return M.count end
        return M)");
    w.script("lib/none", "maze.state.none = true");
    w.script("lib/loop", "return require('lib/loop2')");
    w.script("lib/loop2", "return require('lib/loop')");
    w.script("lib/bad", "local a = 1\nerror('bad module')");
    w.lua(R"(
        local items = require("lib/items")
        assert(items == require("lib/items") and maze.state.runs == 1)
        items.add()
        assert(require("lib/none") == true and maze.state.none)
    )");
    w.fails("require('lib/loop')", "requires itself");
    w.fails("require('lib/loop')", "requires itself");
    w.fails("require('lib/bad')", "lib/bad:2: bad module");
    w.fails("require('lib/missing')", "require: there is no asset \"lib/missing\"");
    w.fails("require()", "require: argument 1 (id) must be a string, got nil");
    w.fails("require('Not Valid')", "is not a valid asset ID");
    w.asset("scenes/x", "scene", "x.json", R"({"version": 1, "entities": []})");
    w.fails("require('scenes/x')", "has the type scene");
}

TEST_CASE("reloading a module keeps the table that others hold") {
    World w;
    w.script("lib/m", R"(
        local M = { count = 0, name = "old", gone = true }
        function M.add() M.count = M.count + 1 end
        return M)");
    w.lua(R"(M = require("lib/m"); M.add(); assert(M.count == 1))");
    w.write("lib/m.lua", R"(
        local M = { count = 100, name = "new" }
        M.__index = M
        local function bump(n) M.count = M.count + n end
        function M.add() bump(10) end
        function M.new() return setmetatable({}, M) end
        function M:hello() return "hello" end
        return M)");
    CHECK(w.scripts->reload(AssetId("lib/m")).ok());
    w.lua(R"(
        assert(M == require("lib/m") and M.count == 100 and M.name == "new" and M.gone == nil)
        M.add()
        assert(M.count == 110)   -- the new functions change the table that everyone has
        assert(M.__index == M and M.new():hello() == "hello" and getmetatable(M.new()) == M)
    )");
    w.write("lib/m.lua", "return {");
    CHECK_FALSE(w.scripts->reload(AssetId("lib/m")).ok());
    w.lua("M.add() assert(M.count == 120)");
}

TEST_CASE("a script waits for a broken module") {
    World w;
    w.script("lib/m", "return {");
    w.actor("a", "local M = require('lib/m') local T = {} function T:on_start() self.v = M.v end return T");
    w.step(2);
    CHECK_GE(w.error_count(), 1);
    w.write("lib/m.lua", "return { v = 3 }");
    CHECK(w.scripts->reload(AssetId("lib/m")).ok());
    w.assets.reload(AssetId("lib/m"));
    w.assets.wait_all();
    w.step(2);
    w.lua(R"(assert(maze.find("a"):script().v == 3))");
}

TEST_CASE("script_properties") {
    World w;
    w.script("scripts/p", "return { properties = { a = 1, b = 'x', c = { 1, 2 }, d = { e = true }, f = 1.5 } }");
    w.script("scripts/n", "return {}");
    w.script("scripts/f", "return { properties = { f = print } }");
    w.script("scripts/s", "return {");
    const auto p = w.scripts->script_properties(AssetId("scripts/p"));
    REQUIRE(p.ok());
    CHECK_EQ(p.value(), Json::parse(R"({"a": 1, "b": "x", "c": [1, 2], "d": {"e": true}, "f": 1.5})"));
    CHECK_EQ(w.scripts->script_properties(AssetId("scripts/n")).value(), Json::object());
    CHECK_FALSE(w.scripts->script_properties(AssetId("scripts/f")).ok());
    CHECK_FALSE(w.scripts->script_properties(AssetId("scripts/s")).ok());
    CHECK_FALSE(w.scripts->script_properties(AssetId("scripts/none")).ok());
}

TEST_CASE("a reloaded file requires many new modules") {
    World w;
    constexpr int kCount = 500;
    std::string requires_all = "local sum = 0\n";
    for (int i = 0; i < kCount; ++i) {
        const std::string id = "many/m" + std::to_string(i);
        w.script(id, "return { value = 1 }");
        requires_all += "sum = sum + require('" + id + "').value\n";
    }
    w.script("lib/m", "return { sum = 0 }");
    w.script("lib/value", "return 0");
    w.actor("a", "return { sum = 0 }");
    w.step();
    w.lua("M = require('lib/m') assert(M.sum == 0 and require('lib/value') == 0)");

    SUBCASE("a module that returns a table") {
        w.write("lib/m.lua", requires_all + "return { sum = sum }");
        CHECK(w.scripts->reload(AssetId("lib/m")).ok());
        w.lua("assert(M.sum == 500 and require('lib/m') == M)");
    }
    SUBCASE("a module that returns a number") {
        w.write("lib/value.lua", requires_all + "return sum");
        CHECK(w.scripts->reload(AssetId("lib/value")).ok());
        w.lua("assert(require('lib/value') == 500)");
    }
    SUBCASE("the script of an entity") {
        w.write("scripts/a.lua", requires_all + "return { sum = sum }");
        CHECK(w.scripts->reload(AssetId("scripts/a")).ok());
        w.lua("assert(maze.find('a'):script().sum == 500)");
    }
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("a script is used for the first time while its file is loaded again") {
    World w;
    w.script("scripts/a", "return { properties = { v = 1 } }");
    const auto keep = w.assets.load_now<ScriptSource>(AssetId("scripts/a"));
    w.write("scripts/a.lua", "return { properties = { v = 2 } }");
    w.assets.reload(AssetId("scripts/a"));
    const auto properties = w.scripts->script_properties(AssetId("scripts/a"));
    CHECK(properties.ok());
    w.assets.wait_all();
    w.step(2);
    CHECK_EQ(w.scripts->script_properties(AssetId("scripts/a")).value(), Json{{"v", 2}});
}

TEST_CASE("a script file with a name outside ASCII") {
    World w;
    w.asset("scripts/a", "script", "skripte/\xc3\xa4\xe6\x97\xa5.lua", "return { v = 1 }");
    const Entity e = w.registry.create();
    w.registry.add<Name>(e, {"a"});
    w.registry.add<Script>(e, {AssetId("scripts/a"), Json::object()});
    w.step();
    w.write("skripte/\xc3\xa4\xe6\x97\xa5.lua", "return { v = 2 }");
    CHECK(w.scripts->reload(AssetId("scripts/a")).ok());
    w.lua("assert(maze.find('a'):script().v == 2)");
}

// Text in any language goes through scripts unchanged; invalid text gives errors, never a crash.
#include "world.hpp"

#include "maze/core/log.hpp"
#include "maze/platform/files.hpp"

using namespace maze;
using maze::test::World;

namespace {

// Bengali with conjuncts, Arabic with marks, Hebrew, Hindi, Chinese, Greek, Cyrillic, joined emoji and a flag.
constexpr const char* kTexts[] = {
    "আমি বাংলায় গান গাই, ক্ষমা",
    "السَّلامُ عليكم",
    "שָׁלוֹם",
    "नमस्ते क्षत्रिय",
    "你好，世界",
    "Ελληνικά и Русский",
    "👩‍👩‍👧‍👦 👍🏽 🇧🇩",
    "Zoë e\u0301",
};

bool valid_utf8(const std::string& text) {
    try {
        (void)Json(text).dump();   // throws for invalid text
        return true;
    } catch (const Json::exception&) { return false; }
}

std::string logged_since(std::uint64_t sequence) {
    std::string text;
    for (const auto& m : log::recent(sequence))
        text += m.text + "\n";
    return text;
}

std::uint64_t last_sequence() { return log::recent().empty() ? 0 : log::recent().back().sequence; }

}  // namespace

TEST_CASE("text in any language goes through every function unchanged") {
    for (const std::string text : kTexts) {
        CAPTURE(text);
        World w;
        w.prefab("prefabs/p", R"({"version": 1, "components": {"Text": {}}})");
        const std::uint64_t before = last_sequence();
        w.lua("T = '" + text + "'");
        w.lua(R"(
            local e = maze.create({ name = T, tags = { T }, components = { Text = { text = T } } })
            assert(e:name() == T and e:has_tag(T) and maze.find(T) == e and maze.find_all(T)[1] == e)
            assert(e:get("Text", "text") == T and e:get("Text").text == T)
            e:set("Text", { text = T .. T }); assert(e:get("Text", "text") == T .. T)
            e:remove_tag(T); assert(not e:has_tag(T)); e:add_tag(T); assert(e:has_tag(T))
            e:destroy()
            local s = maze.spawn("prefabs/p", { name = T, tags = { T }, components = { Text = { text = T } } })
            assert(maze.find(T) == s and s:has_tag(T) and s:get("Text", "text") == T)
            s:set_name("x"); s:set_name(T); assert(tostring(s) == 'entity "' .. T .. '"')
            local got; maze.events.on(T, function(v) got = v end); maze.events.emit(T, T); assert(got == T)
            assert(maze.save.write("s", { [T] = T, list = { T } }))
            local data = maze.save.read("s"); assert(data[T] == T and data.list[1] == T)
            assert(maze.text.sub(T, 1) == T and maze.text.sub(T, 1, maze.text.length(T)) == T)
            maze.log.info(T, T)
        )");
        CHECK(logged_since(before).find(text + " " + text + "\n") != std::string::npos);
        const std::string error = w.error_of("error(T, 0)");
        CHECK(error.starts_with(text + "\n"));
        w.fails("local t = { [T] = function() error('in ' .. T) end } t[T]()", "in " + text);
        w.fails("maze.create({ name = T }):velocity()", "entity \"" + text + "\" has no RigidBody");
        w.fails("maze.create({ name = T, [T] = 1 })", "unknown key \"" + text + "\"");
        CHECK(valid_utf8(w.last_error()));
    }
}

TEST_CASE("an error of an entity with a Bengali name") {
    World w;
    const Entity e = w.actor("a", "local T = {} function T:on_update() error('ভুল') end return T");
    w.registry.get<Name>(e).value = "শত্রু";
    const std::uint64_t before = last_sequence();
    w.step();
    REQUIRE_EQ(w.scripts->errors().size(), 1);
    CHECK_EQ(w.scripts->errors()[0].entity, "শত্রু");
    CHECK(logged_since(before).find("scripts/a:1: ভুল\n  entity \"শত্রু\", on_update") != std::string::npos);
}

TEST_CASE("long messages are not cut inside a character") {
    World w;
    for (int shift = 0; shift < 4; ++shift) {
        const std::string pad(static_cast<std::size_t>(shift), 'a');
        const std::uint64_t before = last_sequence();
        const std::string error = w.error_of("error('" + pad + "' .. ('ক্ষ👍'):rep(5000), 0)");
        CHECK_GE(error.size(), 5000 * 13);
        CHECK(valid_utf8(error));
        // Lua puts the text near a syntax error into its message.
        CHECK(valid_utf8(w.error_of("local x = '" + pad + "বাংলা")));
        CHECK(valid_utf8(w.error_of("local x = '" + pad + "\\ব'")));
        CHECK(valid_utf8(w.error_of("local " + pad + "ব = 1")));
        CHECK(valid_utf8(w.error_of("local t = {} t['" + pad + "' .. ('ব'):rep(100)].x = 1")));
        for (const auto& m : log::recent(before))
            CHECK(valid_utf8(m.text));
    }
}

TEST_CASE("invalid UTF-8 from scripts") {
    World w;
    w.prefab("prefabs/p", R"({"version": 1, "components": {"Text": {}}})");
    for (const std::string bad :
         {"\\xff", "\\xe0\\xa6", "a\\x80b", "\\xed\\xa0\\x80", "\\xc0\\xaf", "\\xf5\\x80\\x80\\x80"}) {
        CAPTURE(bad);
        w.lua("B = '" + bad + "'");
        for (const char* code : {
                 "maze.create({ name = B })",
                 "maze.create({ tags = { B } })",
                 "maze.create({ components = { Text = { text = B } } })",
                 "maze.create({ components = { Script = { properties = { a = B } } } })",
                 "maze.create({}):set_name(B)",
                 "maze.create({}):add_tag(B)",
                 "maze.create({}):add('Text', { text = B })",
                 "maze.spawn('prefabs/p', { name = B })",
                 "maze.spawn('prefabs/p', { tags = { B } })",
                 "maze.find(B)",
                 "maze.events.emit(B)",
                 "maze.save.write('x', { B })",
                 "maze.save.write('x', { [B] = 1 })",
                 "maze.save.write(B, {})",
                 "maze.text.length(B)",
                 "maze.text.sub(B, 1)",
             }) {
            w.fails(code, "not valid UTF-8");
            CHECK(valid_utf8(w.last_error()));
        }
        CHECK(valid_utf8(w.error_of("error(B)")));
        CHECK(valid_utf8(w.error_of("maze.create({ [B] = 1 })")));
        CHECK(valid_utf8(w.error_of("maze.create({ components = { [B] = {} } })")));
        CHECK(valid_utf8(w.error_of("require(B)")));
        const std::uint64_t before = last_sequence();
        w.lua("print('<' .. B .. '>')");
        CHECK(logged_since(before).find("\xEF\xBF\xBD") != std::string::npos);
        CHECK(valid_utf8(logged_since(before)));
    }
    CHECK_NOTHROW((void)w.scenes->save_document().dump());
    // A save file that something else damaged.
    w.write("saves/bad.json", "{\"a\": \"\xff\"}");
    w.lua("local data, message = maze.save.read('bad') assert(data == nil and type(message) == 'string')");
}

TEST_CASE("files with a byte order mark") {
    World w;
    const std::string bom = "\xEF\xBB\xBF";
    w.script("lib/m", bom + "return { name = 'মডিউল' }");
    w.actor("a", bom + "local T = { properties = { v = 1 } } T.name = require('lib/m').name return T");
    w.step();
    w.lua("assert(maze.find('a'):script().name == 'মডিউল')");
    w.write("scripts/a.lua", bom + "return { name = 'new' }");
    CHECK(w.scripts->reload(AssetId("scripts/a")).ok());
    w.lua(bom + "assert(maze.find('a'):script().name == 'new')");
    CHECK_EQ(w.last_error(), "");
}

TEST_CASE("maze.text") {
    World w;
    w.lua(R"(
        local length, sub = maze.text.length, maze.text.sub
        assert(length("") == 0 and length("abc") == 3 and sub("", 1) == "")
        -- One visible character each: conjunct, conjunct of three, vowel sign, ya-phala, marks, emoji, flag, line break.
        for _, c in ipairs({ "ক্ষ", "ন্ত্র", "কি", "র‍্যা", "শ্রী", "ত্রি", "क्षि", "سَّ", "שָׁ", "e\u{301}", "👩‍👩‍👧‍👦", "👍🏽", "🇧🇩", "\r\n", "ä" }) do
            assert(length(c) == 1, c)
            assert(length("x" .. c .. "y") == 3 and sub("x" .. c .. "y", 2, 2) == c, c)
        end
        assert(length("বাংলা") == 2 and sub("বাংলা", 1, 1) == "বাং" and sub("বাংলা", 2) == "লা")
        assert(length("ক্ষমা") == 2 and sub("ক্ষমা", 1, 1) == "ক্ষ")
        assert(length("🇧🇩🇮🇳") == 2 and length("你好") == 2)
        -- The same rules as string.sub.
        for first = -7, 7 do
            for last = -7, 7 do assert(sub("abcde", first, last) == ("abcde"):sub(first, last), first .. " " .. last) end
            assert(sub("abcde", first) == ("abcde"):sub(first))
        end
        assert(sub("abc", math.mininteger, math.maxinteger) == "abc" and sub("abc", math.maxinteger) == "")
        assert(sub("abc", 1, math.mininteger) == "" and sub("abc", 1.0, 2.0) == "ab")
        assert(sub("a\0b", 2, 2) == "\0")
        -- Pieces put together again give the text.
        local text = "আমি বাংলায় গান গাই 👍🏽"
        local all = ""
        for i = 1, length(text) do all = all .. sub(text, i, i) end
        assert(all == text)
    )");
    w.fails("maze.text.length()", "maze.text.length: argument 1 (text) must be a string, got nothing");
    w.fails("maze.text.length(5)", "maze.text.length: argument 1 (text) must be a string, got a number");
    w.fails("maze.text.sub('a')", "maze.text.sub: argument 2 (first) must be a whole number, got nothing");
    w.fails("maze.text.sub('a', 1.5)", "maze.text.sub: argument 2 (first) must be a whole number");
    w.fails("maze.text.sub('a', 1, 'x')", "maze.text.sub: argument 3 (last) must be a whole number, got a string");
}

TEST_CASE("the typewriter example of the documentation") {
    World w;
    w.actor("d", R"(
        local Dialogue = { properties = { text = "আমি বাংলায় গান গাই", per_second = 20 } }
        function Dialogue:on_start()
            self.length = maze.text.length(self.properties.text)
            self.time = 0
        end
        function Dialogue:on_update(dt)
            self.time = self.time + dt
            local shown = math.min(math.floor(self.time * self.properties.per_second), self.length)
            if shown ~= self.shown then
                self.shown = shown
                self.entity:set("Text", { text = maze.text.sub(self.properties.text, 1, shown) })
            end
        end
        return Dialogue)");
    const Entity e = find_by_name(w.registry, "d");
    w.registry.add<Text>(e);
    std::vector<std::string> seen;
    for (int i = 0; i < 90; ++i) {
        w.step();
        const std::string& text = w.registry.get<Text>(e).text;
        CHECK(valid_utf8(text));
        if (seen.empty() || seen.back() != text) seen.push_back(text);
    }
    CHECK_EQ(w.last_error(), "");
    CHECK_EQ(seen.back(), "আমি বাংলায় গান গাই");
    REQUIRE_GE(seen.size(), 3);
    CHECK_EQ(seen[1], "আ");
    CHECK_EQ(seen[2], "আমি");   // the vowel sign comes with its letter
}

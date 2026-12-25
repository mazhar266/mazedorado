// Asset IDs, JSON and math.
#include <doctest/doctest.h>

#include <thread>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/json.hpp"
#include "maze/core/path.hpp"

using namespace maze;

TEST_CASE("asset IDs are interned") {
    const AssetId a("textures/tank"), b(std::string("textures/") + "tank"), c("textures/tree");
    CHECK(a == b);
    CHECK(a != c);
    CHECK(a.str() == "textures/tank");
    CHECK(std::hash<AssetId>{}(a) == std::hash<AssetId>{}(b));
    CHECK(AssetId().empty());
    CHECK(AssetId("").empty());
    CHECK(AssetId().str().empty());
}

TEST_CASE("asset ID characters") {
    CHECK(AssetId::is_valid_text("a-z_0.9/x"));
    for (const char* bad : {"", "Tank", "a b", "a\\b", "a:b", "\xC3\xA4"})
        CHECK_FALSE(AssetId::is_valid_text(bad));
}

TEST_CASE("asset IDs can be made on many threads") {
    std::vector<std::thread> threads;
    std::vector<std::vector<AssetId>> ids(4);
    for (std::size_t t = 0; t < ids.size(); ++t) {
        threads.emplace_back([&ids, t] {
            for (int i = 0; i < 2000; ++i) {
                ids[t].emplace_back("thread/" + std::to_string(i));
                if (ids[t].back().str() != "thread/" + std::to_string(i)) ids[t].clear();
            }
        });
    }
    for (std::thread& t : threads)
        t.join();
    REQUIRE(ids[0].size() == 2000);
    for (const auto& list : ids)
        CHECK(list == ids[0]);
}

TEST_CASE("asset ID as JSON") {
    CHECK(Json(AssetId("a/b")) == "a/b");
    CHECK(Json(AssetId()) == "");
    CHECK(Json("a/b").get<AssetId>() == AssetId("a/b"));
    CHECK(Json("").get<AssetId>().empty());
    CHECK_THROWS(Json("Not Valid").get<AssetId>());
    CHECK_THROWS(Json(3).get<AssetId>());
}

TEST_CASE("a JSON error names the file, line and column") {
    const Result<Json> r = parse_json("{\n  \"a\": 1,\n  oops\n}", "scenes/x.json");
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().starts_with("scenes/x.json:3:3: "));
    CHECK(r.error().find("json.exception") == std::string::npos);
    CHECK_FALSE(parse_json("", "empty.json").ok());
    CHECK(parse_json("[1]", "x").value() == Json::array({1}));
}

TEST_CASE("JSON may not be nested too deeply") {
    const auto nested = [](int depth, const char* open, const char* close) {
        std::string text;
        for (int i = 0; i < depth; ++i)
            text += open;
        text += "1";
        for (int i = 0; i < depth; ++i)
            text += close;
        return text;
    };
    CHECK(parse_json(nested(kMaxJsonDepth, "[", "]"), "x").ok());
    CHECK(parse_json(nested(kMaxJsonDepth, "{\"a\":", "}"), "x").ok());
    CHECK(parse_json(nested(kMaxJsonDepth + 1, "[", "]"), "x.json").error() ==
          "x.json:1:201: lists and objects are nested more than 200 levels deep");
    CHECK_FALSE(parse_json(nested(100000, "[", "]"), "x").ok());
    CHECK_FALSE(parse_json(nested(100000, "{\"a\":", "}"), "x").ok());
    CHECK_FALSE(parse_json(std::string(100000, '['), "x").ok());

    // Only the depth counts, not the number of lists, and brackets in strings do not.
    std::string flat = "[[]";
    for (int i = 0; i < 1000; ++i)
        flat += ",[]";
    CHECK(parse_json(flat + "]", "x").ok());
    CHECK(parse_json("[\"" + std::string(1000, '[') + "\", \"\\\"" + std::string(1000, '{') + "\"]", "x").ok());
}

TEST_CASE("paths and UTF-8") {
    const std::string text =
        "\xE0\xA6\x96\xE0\xA7\x87\xE0\xA6\xB2\xE0\xA6\xBE/\xC3\xA9t\xC3\xA9";  // Bengali and accents
    const std::filesystem::path path = path_from_utf8(text);
    CHECK(path == std::filesystem::path(u8"\u0996\u09C7\u09B2\u09BE/\u00E9t\u00E9"));
    CHECK(path_to_utf8(path_from_utf8("a/b")) == "a/b");
    CHECK(path_to_utf8(path.filename()) == "\xC3\xA9t\xC3\xA9");
}

TEST_CASE("math types as JSON") {
    CHECK(Json(Vec2{1.5f, -2}) == Json::parse("[1.5, -2]"));
    CHECK(Json::parse("[1, 2]").get<Vec2>() == Vec2{1, 2});
    CHECK(Json(Vec3{1, 2, 3}) == Json::parse("[1, 2, 3]"));
    CHECK(Json::parse("[1, 2, 3, 4]").get<Rect>() == Rect{1, 2, 3, 4});
    CHECK(Json(Color{1, 2, 3, 4}) == Json::parse("[1, 2, 3, 4]"));
    CHECK(Json::parse("[1, 2, 3]").get<Color>() == Color{1, 2, 3, 255});

    Vec3 v{7, 8, 9};
    from_json(Json::parse("[1, 2]"), v);
    CHECK(v == Vec3{1, 2, 9});
    from_json(Json(90), v);
    CHECK(v == Vec3{1, 2, 90});

    for (const char* bad : {"[1]", "[1, 2, 3]", "\"x\"", "[1, \"2\"]", "{}"})
        CHECK_THROWS(Json::parse(bad).get<Vec2>());
    for (const char* bad : {"[1, 2]", "[1, 2, 256]", "[1, 2, -1]", "[1, 2, 0.5]", "[1, 2, 3, 4, 5]"})
        CHECK_THROWS(Json::parse(bad).get<Color>());
}

TEST_CASE("floats are written with the fewest digits and read back exactly") {
    CHECK(Json(shortest_double(0.1f)).dump() == "0.1");
    CHECK(Json(Vec2{0.3f, 1e-7f}).dump() == "[0.3,1e-07]");
    for (float f : {0.1f, 1.0f / 3.0f, 123456.789f, -7.25e-20f, 3.4e38f, 16777216.0f, 0.0f})
        CHECK(static_cast<float>(shortest_double(f)) == f);
}

TEST_CASE("format_json is readable and keeps the content") {
    const Json j =
        Json::parse(R"({"b": [1, 2, 3], "a": {"x": {"y": 1}, "z": []}, "list": [{"n": 1}, {"n": 2}], "s": "\"q\""})");
    const std::string text = format_json(j);
    CHECK(Json::parse(text) == j);
    CHECK(text.find("\"b\": [1, 2, 3]") != std::string::npos);
    CHECK(text.find("    { \"n\": 1 },\n") != std::string::npos);
    CHECK(text.ends_with("}\n"));
    CHECK_NOTHROW(format_json(Json("\xFF")));
}

TEST_CASE("angles are mixed along the short way") {
    CHECK(lerp_angle(350, 10, 0.5f) == doctest::Approx(360));
    CHECK(lerp_angle(10, 350, 0.5f) == doctest::Approx(0));
    CHECK(rotate({1, 0}, 90).y == doctest::Approx(1));
}

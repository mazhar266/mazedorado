#include <doctest/doctest.h>

#include "../support/temp_dir.hpp"
#include "maze/runtime/project.hpp"

using namespace maze;

namespace {
std::string load_error(const TempDir& dir, const Json& j) {
    dir.write("project.json", j.dump());
    const Result<Project> r = Project::load(dir.path());
    return r ? std::string() : r.error();
}
const Json kMinimal = {{"version", 1}, {"name", "Game"}, {"id", "game"}, {"start_scene", "scenes/a"}};
Json with(const char* key, Json value) {
    Json j = kMinimal;
    j[key] = std::move(value);
    return j;
}
}  // namespace

TEST_CASE("defaults of project.json") {
    TempDir dir;
    dir.write("project.json", kMinimal.dump());
    const Result<Project> r = Project::load(dir.path());
    REQUIRE(r.ok());
    const Project& p = r.value();
    CHECK(p.name == "Game");
    CHECK(p.organization == "mazedorado");
    CHECK(p.window.width == 1280);
    CHECK(p.window.height == 720);
    CHECK(p.window.scale == 1.0f);
    CHECK(p.clear_color == Color{0, 0, 0, 255});
    CHECK(p.step_hz == 60.0);
    CHECK(p.asset_manifest == "assets.json");
    CHECK(p.startup_script.empty());
    CHECK(p.audio.master_volume == 1.0f);
}

TEST_CASE("the project file survives a round trip") {
    TempDir dir;
    dir.write("project.json", R"({
        "version": 1, "name": "Tank Game", "id": "tank-game", "organization": "me",
        "window": {"width": 640, "height": 360, "scale": 2, "resizable": false, "fullscreen": true, "vsync": false},
        "clear_color": [21, 22, 23], "steps_per_second": 50, "assets": "data/assets.json",
        "start_scene": "scenes/level1", "startup_script": "scripts/startup",
        "physics": {"gravity": [0, 900], "units_per_meter": 16, "substeps": 2},
        "audio": {"master_volume": 0.5, "sfx_volume": 0.1, "music_volume": 0.6, "max_voices": 8},
        "input": {"dead_zone": 0.3, "actions": {"fire": ["key:space"]}, "axes": {"x": {"negative": ["key:a"], "analog": ["pad:left_x"]}}}})");
    const Result<Project> first = Project::load(dir.path());
    REQUIRE_MESSAGE(first.ok(), (first.ok() ? "" : first.error()));
    CHECK(first.value().physics.gravity == Vec2{0, 900});
    CHECK(first.value().input.actions.size() == 1);
    REQUIRE(first.value().save().ok());
    const Result<Project> second = Project::load(dir.path());
    REQUIRE(second.ok());
    CHECK(second.value().to_json() == first.value().to_json());
    CHECK(second.value().to_json()["audio"]["sfx_volume"].dump() == "0.1");
}

TEST_CASE("errors name the key") {
    TempDir dir;
    CHECK_FALSE(Project::load(dir.path()).ok());
    CHECK(load_error(dir, kMinimal).empty());
    CHECK(load_error(dir, with("windw", 1)) == "project.json: windw: unknown key");
    CHECK(load_error(dir, with("window", {{"width", 0}}))
              .starts_with("project.json: window.width: expected an integer from 1"));
    CHECK(load_error(dir, with("window", {{"depth", 1}})) == "project.json: window.depth: unknown key");
    CHECK(load_error(dir, with("clear_color", {1, 2})).starts_with("project.json: clear_color: "));
    CHECK(load_error(dir, with("input", {{"actions", {{"a", {"key:nope"}}}}})).find("input.actions.a") !=
          std::string::npos);
    for (const char* key : {"version", "name", "id", "start_scene"}) {
        Json j = kMinimal;
        j.erase(key);
        CHECK(load_error(dir, j).starts_with(std::string("project.json: ") + key));
    }
    for (const Json& bad :
         {with("version", 2), with("id", "../x"), with("id", "My Game"), with("organization", "../.."),
          with("organization", ""), with("start_scene", ""), with("start_scene", "Bad ID"), with("steps_per_second", 0),
          with("physics", {{"gravity", 5}}), with("audio", {{"sfx_volume", 2}}), with("startup_script", 5),
          with("name", 5), Json::array()}) {
        CAPTURE(bad.dump());
        CHECK_FALSE(load_error(dir, bad).empty());
    }
    dir.write("project.json", "{ \"version\": 1,\n oops");
    CHECK(Project::load(dir.path()).error().starts_with("project.json:2:2:"));
}

// Drives the real user interface with simulated mouse and keyboard, through the --script option.
#include "model/project_files.hpp"
#include "test_support.hpp"
#include "ui/app.hpp"

using namespace maze;
using namespace maze::editor;

namespace {

int run_steps(const TempDir& dir, const char* steps) {
    const std::filesystem::path game = dir.path() / "game";
    if (!is_project(game)) REQUIRE_OK(create_project({game, "UI Test", 320, 180}));
    AppOptions options;
    options.project = game;
    options.script = dir.write("steps.json", steps);
    options.hidden = true;
    options.width = 960;
    options.height = 640;
    return App(options).run();
}

}  // namespace

TEST_CASE("options") {
    Result<AppOptions> options = parse_options({"game", "--frames", "10", "--size", "800x600", "--scene", "scenes/a"});
    REQUIRE_OK(options);
    CHECK(options.value().project == "game");
    CHECK(options.value().frames == 10u);
    CHECK(options.value().height == 600);
    CHECK(options.value().scene == AssetId("scenes/a"));
    CHECK_FALSE(parse_options({"--frames"}).ok());
    CHECK_FALSE(parse_options({"--frames", "0"}).ok());
    CHECK_FALSE(parse_options({"--size", "800"}).ok());
    CHECK_FALSE(parse_options({"--wrong", "1"}).ok());
    CHECK_FALSE(parse_options({"a", "b"}).ok());
    CHECK_FALSE(parse_options({"--screenshot", "a.png"}).ok());
}

TEST_CASE("selecting, dragging and undo with mouse and keyboard") {
    TempDir dir("ui-mouse");
    CHECK(run_steps(dir, R"([
        {"wait": 10},
        {"command": "create", "entity": "Shape", "position": [96, 96]},
        {"command": "create", "entity": "Solid block", "position": [240, 48]},
        {"mouse_world": [200, 140]}, {"click": "left"}, {"wait": 2},
        {"expect": {"selection": [], "entities": 3}},
        {"mouse_world": [98, 98]}, {"click": "left"}, {"wait": 2},
        {"expect": {"selection": ["shape"], "positions": {"shape": [96, 96]}}},

        {"down": "left"}, {"mouse_world": [120, 110]}, {"mouse_world": [135, 121]}, {"up": "left"}, {"wait": 2},
        {"expect": {"positions": {"shape": [128, 112], "block": [240, 48]}, "dirty": true}},
        {"key": "ctrl+z"}, {"wait": 2},
        {"expect": {"positions": {"shape": [96, 96]}}},
        {"key": "ctrl+y"}, {"wait": 2},
        {"expect": {"positions": {"shape": [128, 112]}}},
        {"key": "rightarrow"}, {"wait": 2},
        {"expect": {"positions": {"shape": [144, 112]}}},

        {"mouse_world": [60, 10]}, {"down": "left"}, {"mouse_world": [200, 100]}, {"mouse_world": [300, 170]},
        {"up": "left"}, {"wait": 2},
        {"expect": {"selection": ["camera", "shape", "block"]}},
        {"key": "ctrl+d"}, {"wait": 2},
        {"expect": {"entities": 6, "selection": ["camera 2", "shape 2", "block 2"]}},
        {"key": "delete"}, {"wait": 2},
        {"expect": {"entities": 3}}
    ])") == 0);
}

TEST_CASE("saving, play mode and the warning about unsaved changes") {
    TempDir dir("ui-play");
    CHECK(run_steps(dir, R"([
        {"wait": 10},
        {"command": "create", "entity": "Physics body", "position": [96, 96]},
        {"key": "ctrl+s"}, {"wait": 3},
        {"expect": {"dirty": false, "scene": "scenes/main"}},
        {"key": "f5"}, {"wait": 5},
        {"expect": {"playing": true, "paused": false}},
        {"key": "f6"}, {"wait": 2}, {"expect": {"paused": true}},
        {"key": "delete"}, {"key": "ctrl+z"}, {"wait": 2},
        {"expect": {"entities": 2}},
        {"key": "f5"}, {"wait": 3},
        {"expect": {"playing": false, "entities": 2, "dirty": false, "positions": {"body": [96, 96]}}},

        {"command": "select", "name": "body"}, {"key": "delete"}, {"wait": 2},
        {"expect": {"entities": 1, "dirty": true}},
        {"close_window": true}, {"wait": 4}, {"key": "escape"}, {"wait": 3},
        {"key": "f5"}, {"wait": 5}, {"expect": {"playing": true}}, {"key": "f5"}, {"wait": 3},
        {"key": "ctrl+n"}, {"wait": 4},
        {"expect": {"scene": "scenes/main"}},
        {"key": "escape"}, {"wait": 2},
        {"expect": {"scene": "scenes/main", "dirty": true}},
        {"key": "ctrl+n"}, {"wait": 4}, {"key": "enter"}, {"wait": 4},
        {"expect": {"scene": "untitled", "dirty": false}}
    ])") == 0);
    const Json saved = Json::parse(read_text(dir.path() / "game/scenes/main.json").value());
    CHECK(saved["entities"].size() == 1);
}

TEST_CASE("the running game gets the keyboard only while the scene view is active") {
    TempDir dir("ui-game");
    const std::filesystem::path game = dir.path() / "game";
    REQUIRE_OK(create_project({game, "Input", 320, 180}));
    dir.write("walker.lua", R"(
        local Walker = { properties = { speed = 60 } }
        function Walker:on_update(dt)
            local x, y = self.entity:position()
            self.entity:set_position(x + maze.input.axis("move_x") * self.properties.speed * dt, y)
        end
        return Walker)");
    const std::string import =
        "[{\"command\": \"import\", \"file\": " + Json(path_to_utf8(dir.path() / "walker.lua")).dump() + "},";
    CHECK(run_steps(dir, (import + R"(
        {"command": "place", "asset": "scripts/walker", "position": [100, 100]}, {"wait": 10},
        {"command": "play"}, {"wait": 5},
        {"command": "show", "panel": "Log"}, {"wait": 3},
        {"game_key": "Right"}, {"wait": 20}, {"game_key": "Right", "pressed": false}, {"wait": 2},
        {"expect": {"positions": {"walker": [100, 100]}}},
        {"mouse_world": [160, 90]}, {"click": "left"}, {"wait": 3},
        {"game_key": "Right"}, {"wait": 59}, {"game_key": "Right", "pressed": false}, {"wait": 3},
        {"expect": {"positions": {"walker": [160, 100]}}},
        {"command": "stop"}, {"wait": 2},
        {"expect": {"positions": {"walker": [100, 100]}}}
    ])")
                             .c_str()) == 0);
}

TEST_CASE("typing names, tags and text in many scripts") {
    TempDir dir("ui-unicode");
    // Input methods send whole words as one event.
    CHECK(run_steps(dir, R"([
        {"wait": 10},
        {"command": "create", "entity": "Text", "position": [96, 96]}, {"wait": 5},
        {"key": "f2"}, {"wait": 4}, {"key": "ctrl+a"}, {"ime_text": "খেলোয়াড়"}, {"wait": 2},
        {"ime_text": " Ωмир"}, {"wait": 2}, {"key": "enter"}, {"wait": 3},
        {"expect": {"selection": ["খেলোয়াড় Ωмир"]}},
        {"command": "set", "component": "Text", "field": "text", "value": "বাংলা العربية 汉字 かな 한글 Ελληνικά Кириллица"},
        {"wait": 3}, {"key": "ctrl+z"}, {"wait": 2}, {"key": "ctrl+y"}, {"wait": 2},
        {"command": "duplicate"}, {"wait": 2},
        {"expect": {"selection": ["খেলোয়াড় Ωмир 2"]}},
        {"key": "ctrl+s"}, {"wait": 3}, {"expect": {"dirty": false}},
        {"command": "open_scene", "scene": "scenes/main"}, {"wait": 5},
        {"expect": {"dirty": false, "fields": {"খেলোয়াড় Ωмир 2":
            {"Text": {"text": "বাংলা العربية 汉字 かな 한글 Ελληνικά Кириллица"}}}}}
    ])") == 0);
}

TEST_CASE("a failed step gives an exit code") {
    TempDir dir("ui-fail");
    CHECK(run_steps(dir, R"([{"expect": {"entities": 77}}])") == 3);
    CHECK(run_steps(dir, R"([{"key": "nokey"}])") == 3);
    CHECK(run_steps(dir, R"([{"command": "delete"}])") == 3);
    CHECK(run_steps(dir, R"({"key": "a"})") == 2);
}

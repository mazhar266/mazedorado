// Follows "Make a small level" in docs/editor.md with the mouse and the keyboard, from the start screen to the saved
// scene. The numbers are places in the window: if the layout changes, take new ones from screenshots.
#include "maze/render2d/renderer.hpp"
#include "test_support.hpp"
#include "ui/app.hpp"

using namespace maze;
using namespace maze::editor;

TEST_CASE("the small level of the user guide") {
    TempDir dir("guide");
    std::filesystem::create_directories(dir.path() / "projects");
    std::filesystem::create_directories(dir.path() / "pictures");
    const Image picture{22, 126, std::vector<std::uint8_t>(22 * 126 * 4, 200)};
    REQUIRE_OK(write_png(picture, path_to_utf8(dir.path() / "pictures" / "boat.png")));
    std::string steps = R"([
        {"wait": 10}, {"mouse": [209, 73]}, {"wait": 1}, {"click": "left"}, {"wait": 4}, {"mouse": [200, 105]},
        {"wait": 1}, {"click": "left"}, {"wait": 2}, {"text": "Small Level"}, {"wait": 2},
        {"mouse": [500, 181]}, {"wait": 1}, {"click": "left"}, {"wait": 2}, {"key": "ctrl+a"},
        {"text": "PROJECTS"}, {"key": "enter"}, {"wait": 4}, {"mouse": [95, 575]}, {"wait": 3},
        {"click": "left"}, {"wait": 12}, {"mouse": [25, 12]}, {"wait": 1}, {"click": "left"}, {"wait": 4},
        {"mouse": [60, 164]}, {"wait": 2}, {"click": "left"}, {"wait": 6}, {"wait": 2}, {"mouse": [693, 524]},
        {"wait": 2}, {"click": "left"}, {"click": "left"}, {"wait": 3}, {"key": "ctrl+a"}, {"text": "900"},
        {"key": "enter"}, {"wait": 3}, {"mouse": [572, 638]}, {"wait": 2}, {"click": "left"}, {"wait": 12},
        {"mouse": [47, 65]}, {"wait": 2}, {"click": "left"}, {"wait": 5}, {"wait": 2}, {"mouse": [100, 160]},
        {"wait": 2}, {"click": "left"}, {"wait": 5}, {"wait": 2}, {"mouse": [1293, 571]}, {"wait": 2},
        {"click": "left"}, {"click": "left"}, {"wait": 3}, {"key": "ctrl+a"}, {"text": "320"},
        {"key": "enter"}, {"wait": 3}, {"mouse": [1293, 295]}, {"wait": 2}, {"click": "left"},
        {"click": "left"}, {"wait": 3}, {"key": "ctrl+a"}, {"text": "320"}, {"key": "enter"}, {"wait": 3},
        {"mouse": [1386, 295]}, {"wait": 2}, {"click": "left"}, {"click": "left"}, {"wait": 3},
        {"key": "ctrl+a"}, {"text": "32"}, {"key": "enter"}, {"wait": 3}, {"mouse": [661, 341]}, {"wait": 2},
        {"down": "left"}, {"wait": 2}, {"mouse": [669, 349]}, {"wait": 2}, {"mouse": [661.0, 434.0]},
        {"wait": 2}, {"mouse": [661, 527]}, {"wait": 3}, {"up": "left"}, {"wait": 4}, {"wait": 2},
        {"expect": {"selection": ["block"], "positions": {"camera": [320, 180]}}}, {"mouse": [50, 653]},
        {"wait": 2}, {"click": "left"}, {"wait": 6}, {"mouse": [700, 303]}, {"wait": 2}, {"click": "left"},
        {"wait": 2}, {"key": "ctrl+a"}, {"text": "PICTURES"}, {"key": "enter"}, {"wait": 4},
        {"mouse": [550, 335]}, {"wait": 2}, {"click": "left"}, {"wait": 4}, {"wait": 2}, {"mouse": [512, 607]},
        {"wait": 2}, {"click": "left"}, {"wait": 5}, {"wait": 2}, {"mouse": [100, 729]}, {"wait": 2},
        {"down": "left"}, {"wait": 2}, {"mouse": [108, 737]}, {"wait": 2}, {"mouse": [380.5, 489.5]},
        {"wait": 2}, {"mouse": [661, 250]}, {"wait": 3}, {"up": "left"}, {"wait": 4}, {"wait": 2},
        {"mouse": [1266, 546]}, {"wait": 2}, {"click": "left"}, {"wait": 5}, {"wait": 2},
        {"mouse": [1220, 629]}, {"wait": 2}, {"click": "left"}, {"wait": 5}, {"wait": 2},
        {"mouse": [1266, 822]}, {"wait": 2}, {"click": "left"}, {"wait": 5}, {"text": "Rigid"}, {"wait": 4},
        {"wait": 2}, {"mouse": [1224, 666]}, {"wait": 2}, {"click": "left"}, {"wait": 5},
        {"mouse": [1293, 295]}, {"wait": 2}, {"click": "left"}, {"click": "left"}, {"wait": 3},
        {"key": "ctrl+a"}, {"text": "22"}, {"key": "enter"}, {"wait": 3}, {"mouse": [1386, 295]}, {"wait": 2},
        {"click": "left"}, {"click": "left"}, {"wait": 3}, {"key": "ctrl+a"}, {"text": "126"},
        {"key": "enter"}, {"wait": 3}, {"mouse": [661, 220]}, {"wait": 2}, {"click": "right"}, {"wait": 5},
        {"wait": 2}, {"mouse": [737, 321]}, {"wait": 2}, {"click": "left"}, {"wait": 5}, {"wait": 2},
        {"key": "enter"}, {"wait": 6}, {"mouse": [100, 702]}, {"wait": 2}, {"down": "left"}, {"wait": 2},
        {"mouse": [108, 710]}, {"wait": 2}, {"mouse": [330.0, 476.0]}, {"wait": 2}, {"mouse": [560, 250]},
        {"wait": 3}, {"up": "left"}, {"wait": 4}, {"mouse": [100, 702]}, {"wait": 2}, {"down": "left"},
        {"wait": 2}, {"mouse": [108, 710]}, {"wait": 2}, {"mouse": [440.0, 476.0]}, {"wait": 2},
        {"mouse": [780, 250]}, {"wait": 3}, {"up": "left"}, {"wait": 4}, {"wait": 2}, {"mouse": [259, 63]},
        {"wait": 2}, {"click": "left"}, {"wait": 5}, {"wait": 15}, {"wait": 2}, {"expect": {"playing": true}},
        {"mouse": [259, 63]}, {"wait": 2}, {"click": "left"}, {"wait": 5},
        {"expect": {"playing": false, "dirty": true, "entities": 5}}, {"key": "ctrl+s"}, {"wait": 5},
        {"expect": {"dirty": false}}, {"wait": 2}
    ])";
    for (const auto& [word, folder] : {std::pair{"PROJECTS", "projects"}, std::pair{"PICTURES", "pictures"}}) {
        std::string path = Json(path_to_utf8(dir.path() / folder)).dump();
        steps.replace(steps.find(word), 8, path.substr(1, path.size() - 2));
    }
    AppOptions options;
    options.script = dir.write("steps.json", steps);
    options.hidden = true;
    REQUIRE(options.width == 1440);
    CHECK(App(options).run() == 0);

    const std::filesystem::path game = dir.path() / "projects" / "small-level";
    const Json project = Json::parse(read_text(game / "project.json").value());
    CHECK(project["physics"]["gravity"] == Json{0, 900});
    const Json scene = Json::parse(read_text(game / "scenes/main.json").value());
    REQUIRE(scene["entities"].size() == 5);
    CHECK(scene["entities"][1]["components"]["Collider"]["size"] == Json{320, 32});
    CHECK(scene["entities"][4]["prefab"] == "prefabs/boat");
}

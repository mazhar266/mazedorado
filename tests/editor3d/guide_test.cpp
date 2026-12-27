// Follows "Make a small 3D level" in docs/editor.md with the mouse and the keyboard, from the start screen to the saved
// scene, as tests/editor/test_guide.cpp does for 2D. Numbers after "mouse" are places in the window: if the layout
// changes, take new ones from screenshots.
#include "support.hpp"

using namespace maze;
using namespace maze::editor;

TEST_CASE("the small 3D level of the user guide") {
    if (!has_card()) return;
    TempDir dir("guide3d");
    std::filesystem::create_directories(dir.path() / "projects");
    std::filesystem::create_directories(dir.path() / "pictures");
    write_robot(dir.path() / "pictures" / "robot.glb");
    std::string steps = R"([
        {"wait": 10}, {"mouse": [209, 73]}, {"wait": 2}, {"click": "left"}, {"wait": 5}, {"mouse": [200, 105]},
        {"wait": 2}, {"click": "left"}, {"wait": 5}, {"text": "Small 3D Level"}, {"wait": 2}, {"mouse": [448, 105]},
        {"wait": 2}, {"click": "left"}, {"wait": 5}, {"mouse": [500, 181]}, {"wait": 2}, {"click": "left"},
        {"wait": 5}, {"key": "ctrl+a"}, {"wait": 3}, {"text": "PROJECTS"}, {"wait": 2}, {"key": "enter"},
        {"wait": 3}, {"mouse": [95, 575]}, {"wait": 2}, {"click": "left"}, {"wait": 25},
        {"expect": {"entities": 29, "dirty": false}},
        {"mouse": [259, 63]}, {"wait": 2}, {"click": "left"}, {"wait": 10}, {"expect": {"mouse_captured": true}},
        {"game_key": "W"}, {"wait": 60}, {"game_key": "W", "pressed": false}, {"key": "escape"}, {"wait": 5},
        {"mouse": [259, 63]}, {"wait": 2}, {"click": "left"}, {"wait": 9},
        {"expect": {"playing": false, "dirty": false}},
        {"mouse": [25, 12]}, {"wait": 2}, {"click": "left"}, {"wait": 5}, {"mouse": [70, 33]}, {"wait": 2},
        {"click": "left"}, {"wait": 12}, {"expect": {"entities": 4, "scene": "untitled"}},
        {"mouse": [47, 65]}, {"wait": 2}, {"click": "left"},
        {"wait": 5}, {"mouse": [100, 140]}, {"wait": 2}, {"click": "left"}, {"wait": 11}, {"mouse": [250, 140]},
        {"wait": 2}, {"click": "left"}, {"wait": 9},
        {"expect": {"selection": ["block"], "positions": {"block": [-1, 0.5, -1.5]}}}, {"key": "r"}, {"wait": 3},
        {"mouse_handle": "x"}, {"wait": 2}, {"down": "left"}, {"wait": 2}, {"mouse_world": [1.5, 0.5, -1.5]},
        {"wait": 3}, {"mouse_world": [2.6, 0.5, -1.5]}, {"wait": 3}, {"up": "left"}, {"wait": 5},
        {"mouse": [47, 65]}, {"wait": 2}, {"click": "left"}, {"wait": 5}, {"mouse": [100, 140]}, {"wait": 2},
        {"click": "left"}, {"wait": 11}, {"mouse": [250, 160]}, {"wait": 2}, {"click": "left"}, {"wait": 9},
        {"expect": {"selection": ["body"]}}, {"key": "w"}, {"wait": 3}, {"mouse_handle": "y"}, {"wait": 2},
        {"down": "left"}, {"wait": 2}, {"mouse_world": [-0.5, 3, -1]}, {"wait": 3},
        {"mouse_world": [-0.5, 4.5, -1]}, {"wait": 3}, {"up": "left"}, {"wait": 5}, {"mouse": [292, 653]},
        {"wait": 2}, {"click": "left"}, {"wait": 9}, {"text": "Wood"}, {"wait": 2}, {"key": "enter"}, {"wait": 9},
        {"mouse": [897, 683]}, {"wait": 2}, {"click": "left"}, {"click": "left"}, {"wait": 3}, {"key": "ctrl+a"},
        {"wait": 3}, {"text": "150"}, {"wait": 2}, {"key": "enter"}, {"wait": 3}, {"mouse": [938, 683]},
        {"wait": 2}, {"click": "left"}, {"click": "left"}, {"wait": 3}, {"key": "ctrl+a"}, {"wait": 3},
        {"text": "95"}, {"wait": 2}, {"key": "enter"}, {"wait": 3}, {"mouse": [979, 683]}, {"wait": 2},
        {"click": "left"}, {"click": "left"}, {"wait": 3}, {"key": "ctrl+a"}, {"wait": 3}, {"text": "50"},
        {"wait": 2}, {"key": "enter"}, {"wait": 11}, {"mouse_asset": "materials/wood"}, {"wait": 2},
        {"down": "left"}, {"wait": 2}, {"mouse_world": [1, 1, 1]}, {"wait": 3}, {"mouse_world": [-1.3, 0.9, -1]},
        {"wait": 3}, {"up": "left"}, {"wait": 10}, {"mouse": [50, 653]}, {"wait": 2}, {"click": "left"},
        {"wait": 5}, {"mouse": [700, 303]}, {"wait": 2}, {"click": "left"}, {"wait": 5}, {"key": "ctrl+a"},
        {"wait": 3}, {"text": "PICTURES"}, {"wait": 2}, {"key": "enter"}, {"wait": 7}, {"mouse": [550, 335]},
        {"wait": 2}, {"click": "left"}, {"wait": 5}, {"mouse": [512, 607]}, {"wait": 2}, {"click": "left"},
        {"wait": 11}, {"mouse_asset": "models/robot"}, {"wait": 2}, {"down": "left"}, {"wait": 2},
        {"mouse_world": [1, 1, 1]}, {"wait": 3}, {"mouse_world": [2, 0, 1]}, {"wait": 3}, {"up": "left"},
        {"wait": 9}, {"mouse": [47, 65]}, {"wait": 2}, {"click": "left"}, {"wait": 5}, {"mouse": [107, 160]},
        {"wait": 2}, {"click": "left"}, {"wait": 11}, {"mouse": [290, 180]}, {"wait": 2}, {"click": "left"},
        {"wait": 9}, {"expect": {"selection": ["light"]}}, {"mouse_row": "light"}, {"wait": 2}, {"down": "left"},
        {"wait": 2}, {"mouse_row": "body"}, {"wait": 3}, {"mouse_row": "robot"}, {"wait": 3}, {"up": "left"},
        {"wait": 5}, {"expect": {"parents": {"light": "robot"}}}, {"mouse_row": "robot"}, {"wait": 2},
        {"click": "right"}, {"wait": 5}, {"mouse": [119, 310]}, {"wait": 2}, {"click": "left"}, {"wait": 9},
        {"key": "enter"}, {"wait": 9}, {"expect": {"entities": 8, "parents": {"light": "robot"}}},
        {"mouse_asset": "prefabs/robot"}, {"wait": 2}, {"down": "left"}, {"wait": 2}, {"mouse_world": [1, 1, 1]},
        {"wait": 3}, {"mouse_world": [-3, 0, 2]}, {"wait": 3}, {"up": "left"}, {"wait": 9},
        {"expect": {"entities": 10}}, {"mouse": [259, 63]}, {"wait": 2}, {"click": "left"}, {"wait": 65},
        {"expect": {"playing": true}}, {"mouse": [259, 63]}, {"wait": 2}, {"click": "left"}, {"wait": 9},
        {"expect": {"playing": false, "dirty": true, "entities": 10}}, {"key": "ctrl+s"}, {"wait": 9},
        {"key": "ctrl+a"}, {"wait": 2}, {"text": "First Level"}, {"wait": 2}, {"key": "enter"}, {"wait": 7},
        {"expect": {"dirty": false}}, {"wait": 2}
    ])";
    for (const auto& [word, folder] : {std::pair{"PROJECTS", "projects"}, std::pair{"PICTURES", "pictures"}}) {
        const std::string path = Json(path_to_utf8(dir.path() / folder)).dump();
        steps.replace(steps.find(word), 8, path.substr(1, path.size() - 2));
    }
    CHECK(run_app({}, dir, steps) == 0);

    const std::filesystem::path game = dir.path() / "projects" / "small-3d-level";
    CHECK(read_json(game / "project.json")["dimension"] == "3d");
    const Json wood = read_json(game / "materials/wood.json");
    CHECK(wood["base_color"] == Json{150, 95, 50, 255});
    const Json prefab = read_json(game / "prefabs/robot.json");
    CHECK(prefab["children"].size() == 1);
    CHECK(prefab["children"][0]["components"].contains("PointLight"));
    const Json scene = read_json(game / "scenes/first-level.json");
    CHECK(scene["version"] == 2);
    REQUIRE(scene["entities"].size() == 8);
    const Json& block = scene["entities"][4]["components"];
    CHECK(block["Transform"]["scale"][0].get<float>() > 1.0f);
    CHECK(block["MeshRenderer"]["materials"] == Json{"materials/wood"});
    CHECK(scene["entities"][5]["components"]["Transform"]["position"][1].get<float>() > 1.5f);
    CHECK(scene["entities"][7]["components"]["Transform"]["position"] == Json{-3, 0, 2});

    // The player runs what the editor saved.
    CHECK(run_player({path_to_utf8(game), "--scene", "scenes/first-level", "--frames", "5", "--fixed", "--hidden",
                      "--strict"}) == 0);
}

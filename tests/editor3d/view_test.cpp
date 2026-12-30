// The 3D scene view with simulated mouse and keyboard, and its pictures.
#include <SDL3/SDL_stdinc.h>

#include <cstring>
#include <fstream>
#include <span>

#include "support.hpp"

using namespace maze;
using namespace maze::editor;

namespace {

Image picture(const std::filesystem::path& file) {
    const Result<Bytes> data = read_bytes(file);
    REQUIRE_OK(data);
    Result<Image> image = decode_image(data.value().data(), data.value().size());
    REQUIRE_OK(image);
    return std::move(image).value();
}

// How many pixels in the rectangle the function accepts.
template <class F> int count(const Image& image, int x0, int y0, int x1, int y1, F&& wanted) {
    int found = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const std::uint8_t* p = image.rgba.data() + (y * image.width + x) * 4;
            if (wanted(int{p[0]}, int{p[1]}, int{p[2]})) ++found;
        }
    return found;
}

std::string import_step(const std::filesystem::path& file) {
    return "{\"command\": \"import\", \"file\": " + Json(path_to_utf8(file)).dump() + "},";
}

}  // namespace

TEST_CASE("everything in the Create menu of 3D scenes can be made") {
    if (!has_card()) return;
    TempDir dir("templates3d");
    auto session = open_session(new_game(dir));
    const Errors errors;
    const std::size_t before = session->document().size();
    for (const EntityTemplate& entity : entity_templates(Dimension::Three))
        REQUIRE_OK(session->create_from_template(entity, {1, 2, 3}));
    CHECK(session->document().size() == before + entity_templates(Dimension::Three).size() + 1);  // a body
    session->engine().frame();
    REQUIRE_OK(session->save());
    REQUIRE_OK(session->play());
    session->engine().frame();
    REQUIRE_OK(session->stop());
    CHECK(errors.text() == "");

    // A 2D scene in the same project, and back.
    REQUIRE_OK(session->new_scene(Dimension::Two));
    CHECK_FALSE(session->is_3d());
    CHECK_FALSE(session->place_asset(AssetId("scenes/main"), {}).ok());
    REQUIRE_OK(session->create_from_template(entity_templates().front(), {5, 6}));
    REQUIRE_OK(session->save_as("Menu"));
    CHECK(read_json(dir.path() / "game/scenes/menu.json")["version"] == 1);
    session->engine().frame();
    REQUIRE_OK(session->open_scene(AssetId("scenes/main")));
    CHECK(session->is_3d());
}

TEST_CASE("handles, clicks and rectangles") {
    if (!has_card()) return;
    TempDir dir("view3d");
    CHECK(run_app(new_game(dir), dir, R"([
        {"wait": 12},
        {"command": "view", "position": [4, 6, 9], "target": [0, 0.5, 0]},
        {"command": "create", "entity": "Box", "position": [-2, 0.5, 0]},
        {"command": "create", "entity": "Sphere", "position": [2, 0.5, 0]},
        {"command": "create", "entity": "Point light", "position": [0, 3, 0]},
        {"wait": 3}, {"mouse_world": [-2, 0.9, 0.4]}, {"wait": 2}, {"click": "left"}, {"wait": 3},
        {"expect": {"selection": ["box"]}},

        {"mouse_handle": "x"}, {"wait": 2}, {"down": "left"}, {"wait": 1}, {"mouse_world": [-0.5, 0.5, 0]}, {"wait": 2},
        {"mouse_world": [0.4, 0.5, 0]}, {"wait": 2}, {"up": "left"}, {"wait": 2},
        {"expect": {"selection": ["box"], "positions": {"box": [-1.5, 0.5, 0]}}},
        {"key": "ctrl+z"}, {"wait": 2}, {"expect": {"positions": {"box": [-2, 0.5, 0]}}},
        {"mouse_handle": "zx"}, {"wait": 2}, {"down": "left"}, {"wait": 1}, {"mouse_world": [-2, 0.5, 2]}, {"wait": 2},
        {"up": "left"}, {"wait": 2}, {"key": "ctrl+z"}, {"wait": 2}, {"key": "rightarrow"}, {"wait": 2},
        {"key": "pageup"}, {"wait": 2}, {"expect": {"positions": {"box": [-1.5, 1, 0]}}},
        {"key": "ctrl+z"}, {"key": "ctrl+z"}, {"wait": 2},

        {"key": "e"}, {"wait": 2}, {"mouse_handle": "y"}, {"wait": 2}, {"down": "left"}, {"wait": 1},
        {"mouse_world": [-1, 0.5, 0]}, {"wait": 2}, {"mouse_world": [-1.5, 0.5, 0]}, {"wait": 2}, {"up": "left"}, {"wait": 2},
        {"screenshot": "turned.png"}, {"wait": 2},
        {"key": "ctrl+z"}, {"wait": 2}, {"expect": {"fields": {"box": {"Transform": {"rotation": [0, 0, 0]}}}}},

        {"mouse_world": [0, 3, 0]}, {"wait": 2}, {"click": "left"}, {"wait": 3}, {"expect": {"selection": ["light"]}},
        {"key": "escape"}, {"wait": 2}, {"expect": {"selection": []}},
        {"mouse_world": [-4, 0, 4]}, {"wait": 2}, {"down": "left"}, {"wait": 2}, {"mouse_world": [0, 1, 1]}, {"wait": 2},
        {"mouse_world": [3.5, 1.5, -1.5]}, {"wait": 2}, {"up": "left"}, {"wait": 2},
        {"expect": {"selection": ["box", "sphere"]}},
        {"key": "ctrl+d"}, {"wait": 2}, {"expect": {"entities": 9, "selection": ["box 2", "sphere 2"],
                                                    "positions": {"box 2": [-1.5, 0.5, 0.5]}}},
        {"key": "ctrl+z"}, {"wait": 2},

        {"mouse_axis": "x"}, {"wait": 2}, {"click": "left"}, {"wait": 3}, {"command": "gizmo", "mode": "move"}, {"wait": 2},
        {"mouse_handle": "y"}, {"wait": 2}, {"down": "left"}, {"wait": 1}, {"mouse_world": [2, 2, 0]}, {"wait": 2},
        {"mouse_world": [2, 3.1, 0]}, {"wait": 2}, {"up": "left"}, {"wait": 2}, {"key": "ctrl+s"}, {"wait": 3},
        {"expect": {"dirty": false}}
    ])") == 0);
    // Both were moved, by the same steps, and only upwards.
    const Json scene = read_json(dir.path() / "game/scenes/main.json");
    const Json box = scene["entities"][4]["components"]["Transform"],
               ball = scene["entities"][5]["components"]["Transform"];
    CHECK(box["position"][1].get<float>() > 1.0f);
    CHECK(box["position"][1] == ball["position"][1]);
    CHECK(box["position"][0] == -2);
    CHECK(std::filesystem::exists("turned.png"));
}

TEST_CASE("a shape with an offset is picked and saved where it is drawn") {
    if (!has_card()) return;
    TempDir dir("offset3d");
    CHECK(run_app(new_game(dir), dir, R"([
        {"wait": 12},
        {"command": "view", "position": [0, 4, 9], "target": [0, 1, 0]},
        {"command": "create", "entity": "Box", "position": [0, 0, 0]}, {"wait": 2},
        {"command": "set", "component": "MeshRenderer", "field": "offset", "value": [0, 2, 0]}, {"wait": 2},
        {"key": "escape"}, {"wait": 2}, {"expect": {"selection": []}},
        {"mouse_world": [0, 2, 0.5]}, {"wait": 2}, {"click": "left"}, {"wait": 3}, {"expect": {"selection": ["box"]}},
        {"key": "ctrl+s"}, {"wait": 3}
    ])") == 0);
    const Json scene = read_json(dir.path() / "game/scenes/main.json");
    CHECK(scene["entities"][4]["components"]["MeshRenderer"]["offset"] == Json{0, 2, 0});
    CHECK_FALSE(scene["entities"][2]["components"]["MeshRenderer"].contains("offset"));  // the ground
}

TEST_CASE("lists of objects are shown, and stay as they are when the scene is saved") {
    if (!has_card()) return;
    TempDir dir("lists3d");
    const std::filesystem::path game = new_game(dir), file = game / "scenes/main.json";
    const Json parts = Json::parse(R"({
        "Locomotion": {"feet": ["foot_l", "foot_r"], "stances": [{"name": "stand", "idle": "idle",
            "moves": [{"animation": "walk"}, {"animation": "run", "speed": 3.5}]}]},
        "AnimationLayers": {"layers": [{"name": "arm", "mask": [{"node": "arm", "weight": 0.5}], "additive": true}]},
        "HandIK": {"hands": [{"hand": "arm", "position": [0.0, 1.0, 0.25]}]},
        "LookAt": {"chain": [{"node": "arm", "share": 0.5}, {"node": "body"}]},
        "Face": {"shapes": [{"name": "open", "nodes": [{"node": "arm", "rotation": [5.0, 0.0, 0.0]}]}]},
        "SpringBones": {"chains": [{"root": "arm", "stiffness": 0.25, "linked": true}],
                        "colliders": [{"node": "body", "radius": 0.125}]}})");
    Json scene = read_json(file);
    Json robot = {{"name", "robot"}, {"components", parts}};
    robot["components"]["Transform"] = Json::object();
    robot["components"]["MeshRenderer"] = {{"shape", "box"}};
    robot["components"]["Animator"] = Json::object();
    const std::size_t at = scene["entities"].size();
    scene["entities"].push_back(robot);
    std::ofstream(file) << scene.dump(2);

    CHECK(run_app(game, dir, R"([
        {"wait": 12}, {"command": "select", "name": "robot"}, {"wait": 6},
        {"command": "set", "component": "SpringBones", "field": "weight", "value": 0.5}, {"wait": 3},
        {"key": "ctrl+s"}, {"wait": 3}, {"expect": {"dirty": false}}
    ])") == 0);
    const Json saved = read_json(file)["entities"][at]["components"];
    for (const auto& [name, component] : parts.items())
        for (const auto& [field, value] : component.items()) {
            CAPTURE(name + "." + field);
            CHECK(saved[name][field] == value);
        }
    CHECK(saved["SpringBones"]["weight"] == 0.5);
}

TEST_CASE("the tree: another parent with the mouse, and parts of prefabs") {
    if (!has_card()) return;
    TempDir dir("tree3d");
    const std::filesystem::path game = new_game(dir);
    CHECK(run_app(game, dir, R"([
        {"wait": 12},
        {"command": "view", "position": [0, 4, 9], "target": [0, 0.5, 0]},
        {"command": "create", "entity": "Box", "position": [-2, 0.5, 0]},
        {"command": "create", "entity": "Sphere", "position": [0, 0.5, 0]}, {"wait": 3},
        {"mouse_row": "sphere"}, {"wait": 2}, {"down": "left"}, {"wait": 2}, {"mouse_row": "ground"}, {"wait": 2},
        {"mouse_row": "box"}, {"wait": 2}, {"up": "left"}, {"wait": 3},
        {"expect": {"parents": {"sphere": "box", "box": null}, "positions": {"sphere": [0, 0.5, 0]}}},
        {"mouse_row": "box"}, {"wait": 2}, {"down": "left"}, {"wait": 2}, {"mouse_row": "ground"}, {"wait": 2},
        {"mouse_row": "sphere"}, {"wait": 2}, {"up": "left"}, {"wait": 3},
        {"expect": {"parents": {"sphere": "box", "box": null}}},
        {"mouse_row": "box"}, {"wait": 2}, {"down": "left"}, {"wait": 2}, {"mouse_row": "ground"}, {"wait": 2},
        {"mouse_row": "camera", "offset": [0, -8]}, {"wait": 2}, {"up": "left"}, {"wait": 3},
        {"mouse_row": "sphere"}, {"wait": 2}, {"down": "left"}, {"wait": 2}, {"mouse_row": "ground"}, {"wait": 2},
        {"mouse_row": "ground", "offset": [0, 8]}, {"wait": 2}, {"up": "left"}, {"wait": 3},
        {"expect": {"parents": {"sphere": null}, "positions": {"sphere": [0, 0.5, 0]}}},
        {"key": "ctrl+z"}, {"wait": 2}, {"expect": {"parents": {"sphere": "box"}}},

        {"command": "select", "name": "box"}, {"command": "save_prefab", "name": "Pair"},
        {"command": "place", "asset": "prefabs/pair", "position": [2, 0.5, 0]}, {"wait": 3},
        {"command": "view", "position": [0, 4, 9], "target": [0, 0.5, 0]}, {"command": "select", "name": "camera"},
        {"mouse_world": [4, 0.7, 0.3]}, {"wait": 2}, {"click": "left"}, {"wait": 3}, {"expect": {"selection": ["box"]}},
        {"click": "left"}, {"wait": 3}, {"expect": {"selection": ["sphere"]}},
        {"mouse_handle": "y"}, {"wait": 2}, {"down": "left"}, {"wait": 1}, {"mouse_world": [4, 4, 0]}, {"wait": 2},
        {"up": "left"}, {"wait": 2}, {"key": "ctrl+s"}, {"wait": 3}, {"expect": {"dirty": false, "entities": 8}}
    ])") == 0);
    const Json scene = read_json(game / "scenes/main.json");
    CHECK(scene["entities"][0]["prefab"] == "prefabs/pair");  // moved to the top
    const Json second = scene["entities"].back();
    INFO(second.dump());
    REQUIRE(second.contains("overrides"));
    CHECK(second["overrides"]["sphere"]["components"]["Transform"].size() == 1);
}

TEST_CASE("models, materials and pictures in the asset browser") {
    if (!has_card()) return;
    TempDir dir("assets3d");
    const std::filesystem::path game = new_game(dir);
    write_robot(dir.path() / "Robot One.glb");
    REQUIRE_OK(write_png({4, 4, std::vector<std::uint8_t>(64, 255)}, path_to_utf8(dir.path() / "wall_normal.png")));
    CHECK(run_app(game, dir,
                  "[" + import_step(dir.path() / "Robot One.glb") + import_step(dir.path() / "wall_normal.png") + R"(
        {"command": "new_material", "name": "Red"}, {"wait": 12},
        {"command": "view", "position": [0, 2, 6], "target": [0, 1, 0]},
        {"mouse_asset": "models/robot-one"}, {"wait": 2}, {"down": "left"}, {"wait": 2}, {"mouse": [600, 200]}, {"wait": 2},
        {"mouse_world": [1, 0, 1]}, {"wait": 3}, {"up": "left"}, {"wait": 4},
        {"expect": {"selection": ["robot-one"], "positions": {"robot-one": [1, 0, 1]}}},
        {"command": "create", "entity": "Box", "position": [-1.5, 0.5, 0]}, {"wait": 2},
        {"mouse_asset": "materials/red"}, {"wait": 2}, {"down": "left"}, {"wait": 2}, {"mouse": [600, 200]}, {"wait": 2},
        {"mouse_world": [-1.5, 0.5, 0.5]}, {"wait": 3}, {"up": "left"}, {"wait": 3},
        {"expect": {"selection": ["box"], "fields": {"box": {"MeshRenderer": {"materials": ["materials/red"]}}}}},
        {"command": "select_asset", "asset": "materials/red"}, {"wait": 6},
        {"mouse": [938, 683]}, {"wait": 2}, {"click": "left"}, {"click": "left"}, {"wait": 3}, {"key": "ctrl+a"},
        {"text": "10"}, {"key": "enter"}, {"wait": 3},
        {"mouse": [979, 683]}, {"wait": 2}, {"click": "left"}, {"click": "left"}, {"wait": 3}, {"key": "ctrl+a"},
        {"text": "10"}, {"key": "enter"}, {"wait": 12}, {"screenshot": "material.png"}, {"wait": 2},
        {"command": "select", "name": "robot-one"}, {"command": "select_asset", "asset": "models/robot-one"},
        {"wait": 12}, {"screenshot": "model.png"}, {"wait": 2}, {"key": "ctrl+s"}, {"wait": 3}
    ])",
                  1) == 0);
    CHECK(read_json(game / "materials/red.json")["base_color"] == Json{200, 10, 10, 255});
    const Json manifest = read_json(game / "assets.json");
    for (const Json& asset : manifest["assets"])
        if (asset["type"] == "image") CHECK(asset["options"]["usage"] == "normal");

    const auto red = [](int r, int g, int b) { return r > 90 && g < r / 2 && b < r / 2; };
    const auto blue = [](int r, int g, int b) { return b > 90 && r < b * 2 / 3 && g < b * 5 / 6; };
    const Image material = picture("material.png"), model = picture("model.png");
    REQUIRE(material.width == 1440);
    CHECK(count(material, 240, 90, 1080, 600, red) > 1500);    // the box in the scene
    CHECK(count(material, 550, 670, 735, 852, red) > 4000);    // the ball in the details
    CHECK(count(material, 8, 690, 32, 852, red) > 40);         // and in the list
    CHECK(count(material, 846, 462, 1078, 593, red) > 100);    // what the game's camera sees
    CHECK(count(model, 550, 670, 735, 852, blue) > 3000);      // the shirt
}

TEST_CASE("imported models bring their files, and skies change the environment") {
    if (!has_card()) return;
    TempDir dir("import3d");
    auto session = open_session(new_game(dir));
    write_robot(dir.path() / "robot.glb");
    // The same model as text, with its data in a file of its own.
    const Bytes glb = read_bytes(dir.path() / "robot.glb").value();
    const auto number = [&](std::size_t at) {
        std::uint32_t value = 0;
        std::memcpy(&value, glb.data() + at, sizeof value);
        return static_cast<std::size_t>(value);
    };
    const std::size_t text_size = number(12);
    Json json = Json::parse(std::string(reinterpret_cast<const char*>(glb.data()) + 20, text_size));
    json["buffers"][0]["uri"] = "parts/my%20data.bin";
    for (const char* folder : {"one", "two"}) {
        dir.write(std::string(folder) + "/scene.gltf", json.dump());
        REQUIRE_OK(write_bytes(dir.path() / folder / "parts/my data.bin",
                               std::span(glb).subspan(28 + text_size, number(20 + text_size))));
    }
    AssetManager& assets = session->engine().assets();
    const Result<AssetId> one = session->import_file(dir.path() / "one/scene.gltf"),
                          two = session->import_file(dir.path() / "two/scene.gltf");
    REQUIRE_OK(one);
    REQUIRE_OK(two);
    CHECK(assets.info(one.value())->path == "models/scene/scene.gltf");
    CHECK(assets.info(two.value())->path == "models/scene-2/scene.gltf");
    const Errors errors;
    REQUIRE_OK(session->place_asset(two.value(), {0, 0, 0}));
    session->engine().frame();
    CHECK(errors.text() == "");

    std::filesystem::remove(dir.path() / "one/parts/my data.bin");
    const Result<AssetId> broken = session->import_file(dir.path() / "one/scene.gltf");
    REQUIRE_FALSE(broken.ok());
    CHECK(broken.error().find("needs another file") != std::string::npos);

    std::string sky = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 4\n";
    for (int i = 0; i < 8; ++i)
        sky += "\x40\x60\x80\x81";
    dir.write("evening.hdr", sky);
    const Result<AssetId> evening = session->import_file(dir.path() / "evening.hdr");
    REQUIRE_OK(evening);
    CHECK(assets.info(evening.value())->options["usage"] == "hdr");
    const std::size_t before = session->document().size();
    REQUIRE_OK(session->place_asset(evening.value(), {}));
    CHECK(session->document().size() == before);
    session->engine().frame();
    CHECK(errors.text() == "");
    CHECK(session->document().to_json()["entities"][3]["components"]["Environment"]["sky_texture"] ==
          evening.value().str());

    REQUIRE_OK(write_png({4, 4, std::vector<std::uint8_t>(64, 255)}, path_to_utf8(dir.path() / "wall.png")));
    const Result<AssetId> wall = session->import_file(dir.path() / "wall.png");
    REQUIRE_OK(wall);
    CHECK_FALSE(session->place_asset(wall.value(), {}).ok());
    REQUIRE_OK(session->set_asset_type(wall.value(), "texture"));
    REQUIRE_OK(session->place_asset(wall.value(), {1, 2, 3}));  // on the screen
    CHECK(session->document().to_json()["entities"].back()["components"]["Sprite"]["space"] == "screen");
    CHECK_FALSE(session->set_asset_type(wall.value(), "image").ok());  // the scene uses it
}

TEST_CASE("the game gets the mouse while it runs, and always gives it back") {
    if (!has_card()) return;
    TempDir dir("play3d");
    dir.write("look.lua", R"(
        local Look = {}
        function Look:on_update(dt) maze.input.capture_mouse(true) end
        return Look)");
    CHECK(run_app(new_game(dir), dir, "[" + import_step(dir.path() / "look.lua") + R"(
        {"command": "create", "entity": "Physics body", "position": [0, 4, 0]},
        {"command": "place", "asset": "scripts/look", "position": [0, 0, 0]}, {"wait": 10},
        {"expect": {"mouse_captured": false}}, {"key": "f5"}, {"wait": 5},
        {"expect": {"playing": true, "mouse_captured": true}},
        {"key": "escape"}, {"wait": 3}, {"expect": {"playing": true, "mouse_captured": false}},
        {"wait": 5}, {"expect": {"mouse_captured": false}},
        {"mouse": [600, 300]}, {"wait": 2}, {"click": "left"}, {"wait": 3}, {"expect": {"mouse_captured": true}},
        {"key": "f6"}, {"wait": 3}, {"expect": {"paused": true, "mouse_captured": false}},
        {"key": "f10"}, {"wait": 3}, {"expect": {"paused": true, "mouse_captured": false}},
        {"key": "f6"}, {"wait": 3}, {"expect": {"paused": false, "mouse_captured": true}},
        {"wait": 90}, {"expect": {"positions": {"body": [0, 0.48, 0]}}},
        {"key": "f5"}, {"wait": 3}, {"expect": {"playing": false, "mouse_captured": false, "dirty": true,
                                                "positions": {"body": [0, 4, 0]}}}
    ])") == 0);
}

TEST_CASE("without a usable graphics card there is a message") {
    if (!has_card()) return;
    TempDir dir("nocard");
    const std::filesystem::path game = new_game(dir);
    SDL_setenv_unsafe("MAZE_GPU_ADAPTER", "a card that nobody has", 1);
    EditorSession::Config config;
    config.project_dir = game;
    config.hidden_window = true;
    const Result<std::unique_ptr<EditorSession>> session = EditorSession::open(config);
    AppOptions options;
    options.project = game;
    options.frames = 2;
    options.hidden = true;
    CHECK(App(options).run() == 1);
    SDL_unsetenv_unsafe("MAZE_GPU_ADAPTER");
    REQUIRE_FALSE(session.ok());
    CHECK(session.error().find("the project is 3D, and 3D graphics could not be started") != std::string::npos);
    CHECK(open_session(game)->is_3d());
}

TEST_CASE("unsaved changes survive the loss of the graphics card") {
    if (!has_card()) return;
    TempDir dir("lost");
    const std::filesystem::path game = new_game(dir);
    AppOptions options;
    options.project = game;
    options.script = dir.write("steps.json", R"([{"wait": 5},
        {"command": "create", "entity": "Box", "position": [1, 2, 3]}, {"wait": 2},
        {"command": "lose_graphics"}, {"wait": 5}, {"expect": {"entities": 77}}])");
    options.hidden = true;
    CHECK(App(options).run() == 4);
    CHECK(read_json(game / "unsaved-scene.json")["entities"].size() == 5);
    CHECK(read_json(game / "scenes/main.json")["entities"].size() == 4);
}

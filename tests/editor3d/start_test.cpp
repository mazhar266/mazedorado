// What a beginner meets first: the new 3D project, a new character, a new script.
#include <cmath>

#include "maze/ecs/hierarchy.hpp"
#include "maze/platform/input.hpp"
#include "maze/runtime/project.hpp"
#include "support.hpp"

using namespace maze;
using namespace maze::editor;

namespace {

Vec3 place_of(EditorSession& session, const std::string& name) {
    const Registry& registry = session.engine().registry();
    for (const Entity e : registry.view<Name, Transform>().entities())
        if (registry.get<Name>(e).value == name) return world_transform(registry, e).position;
    FAIL("no entity " << name);
    return {};
}

void frames(EditorSession& session, int count) {
    for (int i = 0; i < count; ++i)
        session.engine().frame();
}

void hold(EditorSession& session, const char* binding, float value) {
    REQUIRE_OK(session.engine().input().simulate(binding, value));
}

}  // namespace

TEST_CASE("a new 3D project can be played at once") {
    if (!has_card()) return;
    TempDir dir("playground");
    const std::filesystem::path game = dir.path() / "game";
    REQUIRE_OK(create_project({game, "Play", 640, 360, Dimension::Three}));
    const Errors errors;
    {
        auto session = open_session(game);
        CHECK_FALSE(session->document().dirty());
        REQUIRE_OK(session->play());
        frames(*session, 20);
        const Vec3 start = place_of(*session, "hero"), box = place_of(*session, "box 2");
        CHECK(std::abs(start.y) < 0.05f);
        CHECK(length(box - Vec3{0, 0.5f, -2}) < 0.1f);  // the pile stands still

        hold(*session, "key:w", 1);
        frames(*session, 60);
        const Vec3 walked = place_of(*session, "hero");
        CHECK(walked.z < start.z - 4.0f);
        frames(*session, 120);
        CHECK(place_of(*session, "box 2").z < box.z - 0.5f);  // pushed
        hold(*session, "key:w", 0);

        hold(*session, "key:s", 1);
        frames(*session, 60);
        hold(*session, "key:s", 0);
        frames(*session, 5);
        const float ground = place_of(*session, "hero").y;
        hold(*session, "key:space", 1);
        frames(*session, 20);
        hold(*session, "key:space", 0);
        CHECK(place_of(*session, "hero").y > ground + 0.8f);

        // The camera follows, and the right stick turns it.
        const Vec3 before = place_of(*session, "camera") - place_of(*session, "hero");
        hold(*session, "pad:right_x", 1);
        frames(*session, 40);
        const Vec3 after = place_of(*session, "camera") - place_of(*session, "hero");
        CHECK(length(after) > 4.0f);
        CHECK(length(after) < 9.0f);
        CHECK(length(after - before) > 2.0f);
        REQUIRE_OK(session->stop());
    }
    CHECK(errors.text() == "");

    dir.write("input.json", R"([{"frame": 5, "binding": "key:w", "value": 1},
                                {"frame": 90, "binding": "key:space", "value": 1}])");
    CHECK(run_player({path_to_utf8(game), "--input", path_to_utf8(dir.path() / "input.json"), "--frames", "240",
                      "--fixed", "--hidden", "--strict", "--draw-every", "0"}) == 0);
}

TEST_CASE("the new project takes the mouse and gives it back") {
    if (!has_card()) return;
    TempDir dir("playground-mouse");
    const std::filesystem::path game = dir.path() / "game";
    REQUIRE_OK(create_project({game, "Play", 1280, 720, Dimension::Three}));
    CHECK(run_app(game, dir, R"([
        {"wait": 12}, {"expect": {"mouse_captured": false, "dirty": false}}, {"key": "f5"}, {"wait": 5},
        {"expect": {"playing": true, "mouse_captured": true, "positions": {"hero": [0, 0, 6]}}},
        {"game_key": "W"}, {"wait": 40}, {"game_key": "W", "pressed": false},
        {"key": "escape"}, {"wait": 4}, {"expect": {"playing": true, "mouse_captured": false}},
        {"wait": 5}, {"expect": {"mouse_captured": false}},
        {"mouse": [600, 300]}, {"wait": 2}, {"game_click": "left"}, {"wait": 4}, {"expect": {"mouse_captured": true}},
        {"key": "f5"}, {"wait": 5}, {"expect": {"playing": false, "mouse_captured": false, "dirty": false}}
    ])") == 0);
}

TEST_CASE("a new character can be seen and walks, also in a project without script and input") {
    if (!has_card()) return;
    TempDir dir("character3d");
    const std::filesystem::path game = new_game(dir);
    // As the first test versions made it.
    dir.write("game/assets.json",
              R"({"version": 1, "assets": [{"id": "scenes/main", "type": "scene", "path": "scenes/main.json"}]})");
    std::filesystem::remove_all(game / "scripts");
    Json project = read_json(game / "project.json");
    project["input"] = Json::parse(R"({"actions": {"fire": ["key:x"]},
        "axes": {"move_x": {"negative": ["key:j"], "positive": ["key:l"]}}})");
    dir.write("game/project.json", project.dump());

    const Errors errors;
    auto session = open_session(game);
    const std::size_t before = session->document().size();
    REQUIRE_OK(session->create_from_template(kind("Character"), {0, 0, 0}));
    CHECK(session->document().size() == before + 2);
    CHECK(read_text(game / "scripts/character.lua").value().find("properties") != std::string::npos);
    const Json input = read_json(game / "project.json")["input"];
    CHECK(input["actions"].contains("fire"));
    CHECK(input["actions"].contains("jump"));
    CHECK(input["axes"]["move_x"]["negative"] == Json{"key:j"});  // as it was
    CHECK(input["axes"].contains("move_z"));

    REQUIRE_OK(session->document().undo());  // both at once
    CHECK(session->document().size() == before);
    REQUIRE_OK(session->create_from_template(kind("Character"), {0, 0, 0}));
    REQUIRE_OK(session->create_from_template(kind("Character"), {2, 0, 0}));
    CHECK(session->engine().assets().entries("script").size() == 1);

    REQUIRE_OK(session->save());
    REQUIRE_OK(session->play());
    hold(*session, "key:w", 1);
    frames(*session, 60);
    CHECK(place_of(*session, "character").z < -3.0f);
    CHECK(place_of(*session, "body").z < -3.0f);
    REQUIRE_OK(session->stop());
    CHECK(errors.text() == "");
}

TEST_CASE("a new script turns its entity in 3D scenes, and is the one of version 2 in others") {
    if (!has_card()) return;
    TempDir dir("script3d");
    auto session = open_session(new_game(dir));
    const Errors errors;
    const Result<AssetId> script = session->create_script("Turn Me");
    REQUIRE_OK(script);
    REQUIRE_OK(session->create_from_template(kind("Box"), {0, 0.5f, 0}));
    const std::vector<EntityKey> box = session->document().selection();
    REQUIRE_OK(session->document().add_component(box, "Script"));
    REQUIRE_OK(session->document().set_field(box, "Script", "script", script.value().str()));
    REQUIRE_OK(session->play());
    frames(*session, 31);
    const Registry& registry = session->engine().registry();
    float angle = 0;
    for (const Entity e : registry.view<Name, Transform>().entities())
        if (registry.get<Name>(e).value == "box") angle = registry.get<Transform>(e).rotation.y;
    CHECK(angle > 40.0f);
    CHECK(angle < 50.0f);
    REQUIRE_OK(session->stop());
    CHECK(errors.text() == "");

    REQUIRE_OK(session->new_scene(Dimension::Two));
    const Result<AssetId> flat = session->create_script("Flat");
    REQUIRE_OK(flat);
    CHECK(read_text(dir.path() / "game/scripts/flat.lua").value() == script_template("Flat"));
}

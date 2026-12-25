// Works like a person with the editor: makes a small level through the same commands as the menus and panels, saves
// it, opens it again and runs it with maze_player.
#include <cstdlib>

#include "maze/render2d/components.hpp"
#include "maze/runtime/engine.hpp"
#include "model/project_files.hpp"
#include "model/session.hpp"
#include "test_support.hpp"

using namespace maze;
using namespace maze::editor;

namespace {

std::unique_ptr<EditorSession> open_session(const std::filesystem::path& dir) {
    EditorSession::Config config;
    config.project_dir = dir;
    config.hidden_window = true;
    config.one_step_per_frame = true;
    Result<std::unique_ptr<EditorSession>> session = EditorSession::open(config);
    REQUIRE_OK(session);
    return std::move(session).value();
}

const EntityTemplate& kind(const std::string& label) {
    for (const EntityTemplate& entity : entity_templates())
        if (entity.label == label) return entity;
    FAIL("no template " << label);
    return entity_templates().front();
}

Vec2 position_of(EditorSession& session, const std::string& name) {
    const Entity e = find_by_name(session.engine().registry(), name);
    REQUIRE(session.engine().registry().valid(e));
    return session.engine().registry().get<Transform>(e).position.xy();
}

std::filesystem::path player_program() {
#ifdef MAZE_PLAYER_PROGRAM
    return MAZE_PLAYER_PROGRAM;
#else
    const std::filesystem::path tests = executable_dir();
#ifdef _WIN32
    const char* name = "maze_player.exe";
#else
    const char* name = "maze_player";
#endif
    // Also covers generators that add a folder for the configuration.
    for (const std::filesystem::path& dir : {tests / "../bin", tests / "../../bin" / tests.filename(), tests})
        if (std::filesystem::exists(dir / name)) return (dir / name).lexically_normal();
    return {};
#endif
}

int run_player(const std::string& arguments) {
    const std::filesystem::path program = player_program();
    REQUIRE_MESSAGE(!program.empty(), "maze_player was not built");
    std::string command = "\"" + path_text(program) + "\" " + arguments;
#ifdef _WIN32
    command = "\"" + command + "\"";  // cmd.exe removes the outer quotes
#endif
    const int status = std::system(command.c_str());
#ifdef _WIN32
    return status;
#else
    return status == -1 ? -1 : (status >> 8) & 0xFF;
#endif
}

// A white picture of 8 x 8 pixels.
Image white_square() { return {8, 8, std::vector<std::uint8_t>(8 * 8 * 4, 255)}; }

}  // namespace

TEST_CASE("every kind of entity in the Create menu can be made") {
    TempDir dir("templates");
    REQUIRE_OK(create_project({dir.path() / "game", "Templates", 320, 180}));
    auto session = open_session(dir.path() / "game");
    const std::size_t before = session->document().size();
    for (const EntityTemplate& entity : entity_templates())
        REQUIRE_OK(session->create_from_template(entity, {16.0f, 32.0f}));
    CHECK(session->document().size() == before + entity_templates().size());
    session->engine().frame();
}

TEST_CASE("a small level is made, saved, opened again and played") {
    TempDir dir("level");
    const std::filesystem::path game = dir.path() / "game";
    REQUIRE_OK(create_project({game, "Small Level", 320, 180}));
    {
        auto session = open_session(game);
        Project project = session->engine().project();
        project.physics.gravity = {0.0f, 600.0f};
        REQUIRE_OK(session->save_project(project));
    }

    Json saved;
    {
        auto session = open_session(game);
        SceneDocument& doc = session->document();
        CHECK(session->engine().project().physics.gravity == Vec2{0.0f, 600.0f});

        // Ground from a template, stretched in the inspector.
        Result<EntityKey> ground = session->create_from_template(kind("Solid block"), {160.0f, 160.0f});
        REQUIRE_OK(ground);
        REQUIRE_OK(doc.rename(ground.value(), "ground"));
        REQUIRE_OK(doc.set_element({ground.value()}, "Shape", "size", 0, 320.0f));
        REQUIRE_OK(doc.set_element({ground.value()}, "Collider", "size", 0, 320.0f));

        // A crate from an imported picture, turned into a prefab and placed three times.
        REQUIRE_OK(write_png(white_square(), path_text(dir.path() / "Crate.png")));
        Result<AssetId> texture = session->import_file(dir.path() / "Crate.png");
        REQUIRE_OK(texture);
        Result<EntityKey> crate = session->place_asset(texture.value(), {100.0f, 40.0f});
        REQUIRE_OK(crate);
        REQUIRE_OK(doc.add_component({crate.value()}, "Collider"));
        REQUIRE_OK(doc.set_field({crate.value()}, "Collider", "size", Json{8, 8}));
        REQUIRE_OK(doc.add_component({crate.value()}, "RigidBody"));
        Result<AssetId> script = session->create_script("Crate Marker");
        REQUIRE_OK(script);
        REQUIRE_OK(doc.set_field({crate.value()}, "Script", "script", script.value().str()));
        Result<AssetId> prefab = session->save_as_prefab(crate.value(), "Crate");
        REQUIRE_OK(prefab);
        CHECK(prefab.value().str() == "prefabs/crate");
        CHECK(doc.position(crate.value()) == Vec2{100.0f, 40.0f});
        REQUIRE_OK(session->place_asset(prefab.value(), {140.0f, 20.0f}));
        doc.select(doc.primary());
        session->copy_selection();
        REQUIRE_OK(session->paste({40.0f, 0.0f}));
        CHECK(doc.size() == 5);  // with the camera of the new project

        // Playing changes the running game, not the document.
        const Json before = doc.to_json();
        REQUIRE_OK(session->play());
        CHECK_FALSE(doc.rename(ground.value(), "x").ok());
        for (int i = 0; i < 120; ++i) session->engine().frame();
        CHECK(session->engine().scripts().error_count() == 0);
        CHECK(position_of(*session, "crate").y == doctest::Approx(140.0f).epsilon(0.02));
        session->set_paused(true);
        const Vec2 paused = position_of(*session, "crate");
        session->engine().frame();
        CHECK(position_of(*session, "crate") == paused);
        REQUIRE_OK(session->stop());
        CHECK(doc.to_json() == before);
        CHECK(doc.position(crate.value()) == Vec2{100.0f, 40.0f});

        // A change to one instance reaches the others through the prefab.
        REQUIRE_OK(doc.set_field({crate.value()}, "Sprite", "color", Json{255, 0, 0, 255}));
        REQUIRE_OK(session->apply_to_prefab(crate.value()));
        CHECK(doc.position(crate.value()) == Vec2{100.0f, 40.0f});
        for (std::size_t i = 2; i < doc.size(); ++i)
            CHECK(session->engine().registry().get<Sprite>(doc.entity(doc.at(i).key)).color == Color{255, 0, 0, 255});

        CHECK(doc.dirty());
        REQUIRE_OK(session->save());
        CHECK_FALSE(doc.dirty());
        REQUIRE_OK(session->save_as("Second Level"));
        CHECK(session->scene_title() == "scenes/second-level");
        saved = doc.to_json();
    }
    {
        auto session = open_session(game);
        CHECK(session->scene_title() == "scenes/main");
        CHECK(session->document().to_json() == saved);
        REQUIRE_OK(session->open_scene(AssetId("scenes/second-level")));
        CHECK(session->document().size() == 5);
        CHECK_FALSE(session->remove_asset(AssetId("prefabs/crate")).ok());  // in use
        REQUIRE_OK(session->unlink_prefab(session->document().at(2).key));
        CHECK(session->document().prefab(session->document().at(2).key).empty());
        CHECK(session->engine().registry().size() == 5);
        REQUIRE_OK(session->new_scene());
        CHECK_FALSE(session->scene_has_file());
        CHECK_FALSE(session->save().ok());
    }
    CHECK(run_player("\"" + path_text(game) + "\" --frames 60 --fixed --hidden --strict") == 0);
    CHECK(run_player("\"" + path_text(game) +
                     "\" --scene scenes/second-level --frames 60 --fixed --hidden --strict") == 0);
}

TEST_CASE("a broken project gives a message, not a crash") {
    TempDir dir("broken");
    EditorSession::Config config;
    config.hidden_window = true;
    config.project_dir = dir.path();
    CHECK(EditorSession::open(config).error().find("project.json") != std::string::npos);
    REQUIRE_OK(create_project({dir.path() / "game", "Broken", 320, 180}));
    dir.write("game/scenes/main.json", R"({"version": 1, "entities": [{"components": {"Sprit": {}}}]})");
    config.project_dir = dir.path() / "game";
    Result<std::unique_ptr<EditorSession>> session = EditorSession::open(config);
    REQUIRE_FALSE(session.ok());
    CHECK(session.error().find("Sprit") != std::string::npos);
}

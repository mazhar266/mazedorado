// Works like a person with the editor: makes a small level through the same commands as the menus and panels, saves
// it, opens it again and runs it with maze_player.
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_process.h>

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
    return path_from_utf8(MAZE_PLAYER_PROGRAM);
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

// SDL takes UTF-8 on every system, std::system does not.
int run_player(std::vector<std::string> arguments) {
    const std::filesystem::path program = player_program();
    REQUIRE_MESSAGE(!program.empty(), "maze_player was not built");
    arguments.insert(arguments.begin(), path_to_utf8(program));
    std::vector<const char*> list;
    for (const std::string& argument : arguments)
        list.push_back(argument.c_str());
    list.push_back(nullptr);
    SDL_Process* process = SDL_CreateProcess(list.data(), false);
    REQUIRE_MESSAGE(process, SDL_GetError());
    int code = -1;
    SDL_WaitProcess(process, true, &code);
    SDL_DestroyProcess(process);
    return code;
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
        REQUIRE_OK(write_png(white_square(), path_to_utf8(dir.path() / "Crate.png")));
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
        const std::string text = read_text(game / "prefabs" / "crate.json").value();
        CHECK(text.find("\"size\": [8.0, 8.0]") != std::string::npos);  // short lists stay on one line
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
        for (int i = 0; i < 120; ++i)
            session->engine().frame();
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
    CHECK(run_player({path_to_utf8(game), "--frames", "60", "--fixed", "--hidden", "--strict"}) == 0);
    CHECK(run_player({path_to_utf8(game), "--scene", "scenes/second-level", "--frames", "60", "--fixed", "--hidden",
                      "--strict"}) == 0);
}

TEST_CASE("folders and names with Bengali and accented letters") {
    TempDir dir("unicode-\xE0\xA6\x96\xE0\xA7\x87\xE0\xA6\xB2\xE0\xA6\xBE-\xC3\xA9t\xC3\xA9");  // khela, ete
    const std::string word = "\xE0\xA6\xAC\xE0\xA6\xBE\xE0\xA6\x82\xE0\xA6\xB2\xE0\xA6\xBE";       // bangla
    const std::filesystem::path game = dir.path() / path_from_utf8(word + " jeu d'\xC3\xA9t\xC3\xA9");
    REQUIRE_OK(create_project({game, word, 320, 180}));
    const std::filesystem::path picture = dir.path() / path_from_utf8(word + ".png");
    REQUIRE_OK(write_png(white_square(), path_to_utf8(picture)));
    std::filesystem::create_directories(game / "textures");
    const std::filesystem::path inside = game / "textures" / path_from_utf8("\xC3\xA9toile.png");
    std::filesystem::copy_file(picture, inside);
    Json saved;
    {
        auto session = open_session(game);
        CHECK(session->engine().project().name == word);
        Result<AssetId> outside_id = session->import_file(picture);
        REQUIRE_OK(outside_id);
        Result<AssetId> inside_id = session->import_file(inside);
        REQUIRE_OK(inside_id);
        CHECK(session->engine().assets().info(inside_id.value())->path == "textures/\xC3\xA9toile.png");
        REQUIRE_OK(session->place_asset(outside_id.value(), {50.0f, 50.0f}));
        Result<EntityKey> star = session->place_asset(inside_id.value(), {80.0f, 50.0f});
        REQUIRE_OK(star);
        REQUIRE_OK(session->document().rename(star.value(), word));
        REQUIRE_OK(session->document().set_tags({star.value()}, {word, "\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A"}));
        REQUIRE_OK(session->save_as_prefab(star.value(), word));
        REQUIRE_OK(session->save());
        REQUIRE_OK(session->save_as(word));
        saved = session->document().to_json();
    }
    {
        auto session = open_session(game);
        CHECK(session->document().to_json() == saved);
        CHECK(position_of(*session, word) == Vec2{80.0f, 50.0f});
        REQUIRE_OK(session->play());
        session->engine().frame();
        REQUIRE_OK(session->stop());
    }
    CHECK(run_player({path_to_utf8(game), "--frames", "10", "--fixed", "--hidden", "--strict"}) == 0);
}

TEST_CASE("fallback fonts are chosen in the manifest") {
    TempDir dir("fallbacks");
    const std::filesystem::path game = dir.path() / "game";
    REQUIRE_OK(create_project({game, "Fonts", 320, 180}));
    dir.write("a.ttf", "a");
    dir.write("b.ttf", "b");
    auto session = open_session(game);
    const AssetId a = session->import_file(dir.path() / "a.ttf").value();
    const AssetId b = session->import_file(dir.path() / "b.ttf").value();
    REQUIRE_OK(session->set_asset_option(a, "fallbacks", Json::array({b.str()})));
    const AssetManager& assets = session->engine().assets();
    CHECK(font_fallbacks(*assets.info(a)) == std::vector<AssetId>{b});
    CHECK(uses_font(assets, a, b));
    CHECK_FALSE(uses_font(assets, b, a));
    CHECK_FALSE(session->remove_asset(b).ok());
    const std::string manifest = read_text(game / "assets.json").value();
    CHECK(manifest.find("fallbacks") != std::string::npos);
    REQUIRE_OK(session->set_asset_option(a, "fallbacks", Json()));
    CHECK(read_text(game / "assets.json").value().find("fallbacks") == std::string::npos);
    REQUIRE_OK(session->remove_asset(b));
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

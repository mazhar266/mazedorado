// A version 2 project that is opened and saved in the editor keeps its meaning.
#include "support.hpp"

#include "model/session.hpp"

using namespace maze;
using namespace maze::editor;
using namespace compat;
namespace fs = std::filesystem;

namespace {

std::unique_ptr<EditorSession> open_session(const fs::path& dir) {
    EditorSession::Config config;
    config.project_dir = dir;
    config.hidden_window = true;
    config.one_step_per_frame = true;
    Result<std::unique_ptr<EditorSession>> session = EditorSession::open(config);
    REQUIRE_OK(session);
    return std::move(session).value();
}

const std::vector<std::string> kScenes = {"api", "bare", "formats", "gallery", "second"};

}  // namespace

TEST_CASE("scenes that are opened and saved in the editor are the same as in version 2") {
    const PrefDir pref;
    const TempDir copy;
    fs::copy(data_dir() / "project", copy / "game", fs::copy_options::recursive);
    const auto session = open_session(copy / "game");
    SceneDocument& document = session->document();
    for (const std::string& name : kScenes) {
        CAPTURE(name);
        const fs::path file = copy.path() / "game/scenes" / (name + ".json");
        REQUIRE_OK(session->open_scene(AssetId("scenes/" + name)));
        CHECK_FALSE(document.dirty());
        REQUIRE_OK(session->save());
        check_expected("scenes-" + name, read_json(file));

        // A change that is undone leaves no trace.
        REQUIRE_OK(document.create(Json{{"name", "new"}, {"components", {{"Transform", Json::object()}}}}));
        REQUIRE_OK(document.undo());
        REQUIRE_OK(session->save());
        check_expected("scenes-" + name, read_json(file));
    }
}

TEST_CASE("a change in the editor changes only that value, and the file stays version 1") {
    const PrefDir pref;
    const TempDir copy;
    fs::copy(data_dir() / "project", copy / "game", fs::copy_options::recursive);
    const auto session = open_session(copy / "game");
    SceneDocument& document = session->document();
    REQUIRE_OK(session->open_scene(AssetId("scenes/formats")));

    Json expected = read_json(data_dir() / "expected/scenes-formats.json");
    REQUIRE(document.size() == 8);
    REQUIRE_OK(document.move({document.at(3).key}, {10.0f, 20.0f}));
    expected["entities"][3]["components"]["Transform"]["position"] = {11.5, 17.75, 0};
    REQUIRE_OK(document.set_field({document.at(6).key}, "Collider", "friction", 0.5f));
    expected["entities"][6]["components"]["Collider"]["friction"] = 0.5;
    REQUIRE_OK(session->save());
    const std::vector<std::string> found = differences(expected, read_json(copy.path() / "game/scenes/formats.json"));
    CHECK_MESSAGE(found.empty(), joined(found));

    // Prefabs that the editor writes are version 1 too.
    const Json components = read_json(data_dir() / "expected/components.json");
    const Result<AssetId> made = session->save_as_prefab(document.at(3).key, "Made");
    REQUIRE_OK(made);
    REQUIRE_OK(session->apply_to_prefab(document.at(6).key));
    const AssetInfo* info = session->engine().assets().info(made.value());
    REQUIRE(info);
    for (const fs::path& file :
         {copy.path() / "game" / path_from_utf8(info->path), copy.path() / "game/prefabs/crate.json"}) {
        const std::vector<std::string> unknown = not_in_version_1(read_json(file), components);
        CHECK_MESSAGE(unknown.empty(), joined(unknown));
    }

    // The settings dialog writes project.json.
    REQUIRE_OK(session->save_project(session->engine().project()));
    CHECK(differences(read_json(data_dir() / "project/project.json"), read_json(copy / "game/project.json")).empty());
}

TEST_CASE("every scene of the samples can be opened and saved in the editor") {
    const Json components = read_json(data_dir() / "expected/components.json");
    for (const fs::path& dir : sample_projects()) {
        CAPTURE(path_to_utf8(dir.filename()));
        const PrefDir pref;
        const TempDir copy;
        fs::copy(dir, copy / "game", fs::copy_options::recursive);
        const auto session = open_session(copy / "game");
        for (const AssetInfo& info : session->engine().assets().entries("scene")) {
            CAPTURE(info.id.str());
            REQUIRE_OK(session->open_scene(info.id));
            const Json before = session->document().to_json();
            REQUIRE_OK(session->save());
            const Json saved = read_json(copy.path() / "game" / path_from_utf8(info.path));
            CHECK(differences(before, saved).empty());
            const std::vector<std::string> unknown = not_in_version_1(saved, components);
            CHECK_MESSAGE(unknown.empty(), joined(unknown));
        }
    }
}

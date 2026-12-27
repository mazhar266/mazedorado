// Prefabs with children in a session, version 2 scene files, new 3D projects and the import of 3D files. None of these
// needs a graphics card.
#include <cstring>

#include "maze/runtime/engine.hpp"
#include "maze/scene/scene.hpp"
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

Json file(const std::filesystem::path& path) { return Json::parse(read_text(path).value()); }

struct Tank {
    TempDir dir{"parts"};
    std::filesystem::path game = dir.path() / "game";
    std::unique_ptr<EditorSession> session;
    EntityKey body = kNoEntity;

    // body with the child turret, which has the child barrel
    Tank() {
        REQUIRE_OK(create_project({game, "Parts", 320, 180}));
        session = open_session(game);
        body = add("body", {100, 50, 0}, kNoEntity);
        add("barrel", {8, 0, 0}, add("turret", {0, -10, 0}, body));
    }
    EntityKey add(const std::string& name, Vec3 place, EntityKey parent) {
        Result<EntityKey> made = session->create_from_template(kind("Shape"), place, parent);
        REQUIRE_OK(made);
        REQUIRE_OK(doc().rename(made.value(), name));
        return made.value();
    }
    SceneDocument& doc() { return session->document(); }
    const Registry& registry() { return session->engine().registry(); }
    std::vector<Vec2> all(const std::string& name) {
        std::vector<Vec2> places;
        for (const Entity e : registry().entities())
            if (const Name* n = registry().try_get<Name>(e); n && n->value == name)
                places.push_back(doc().position(doc().key_of(e)));
        return places;
    }
    EntityKey named(const std::string& name) { return doc().key_of(find_by_name(registry(), name)); }
};

}  // namespace

TEST_CASE("a prefab with children: save, place, change, apply, unlink") {
    Tank t;
    Result<AssetId> prefab = t.session->save_as_prefab(t.body, "Tank");
    REQUIRE_OK(prefab);
    CHECK(t.doc().size() == 2);  // with the camera
    CHECK(t.registry().size() == 4);
    CHECK(t.all("barrel") == std::vector<Vec2>{{108, 40}});
    const Json saved = file(t.game / "prefabs/tank.json");
    CHECK(saved["version"] == 2);
    CHECK(saved["children"].size() == 2);
    CHECK_FALSE(saved["components"]["Transform"].contains("position"));

    REQUIRE_OK(t.session->place_asset(prefab.value(), {200, 100}));
    const EntityKey second = t.doc().primary();
    CHECK(t.all("barrel") == std::vector<Vec2>{{108, 40}, {208, 90}});

    // A change to a part and something new below it reach the other instance.
    REQUIRE_OK(t.doc().set_field({t.named("turret")}, "Shape", "color", Json{255, 0, 0, 255}));
    t.add("flag", {0, -5, 0}, t.named("turret"));
    CHECK(t.all("flag").size() == 1);
    CHECK(t.doc().size() == 4);
    REQUIRE_OK(t.session->apply_to_prefab(t.body));
    CHECK(t.doc().size() == 3);
    CHECK(t.all("flag") == std::vector<Vec2>{{100, 35}, {200, 85}});
    CHECK(t.doc().position(second) == Vec2{200, 100});
    CHECK_FALSE(t.doc().at(1).json.contains("overrides"));

    // Another instance changes the flag, so it cannot be taken out of the prefab.
    REQUIRE_OK(t.doc().remove({t.named("flag")}));  // of the first one
    const EntityKey flag = t.named("flag");
    CHECK(t.doc().owner(flag) == second);
    REQUIRE_OK(t.doc().rename(flag, "banner"));
    const std::string before = read_text(t.game / "prefabs/tank.json").value();
    const Result<void> refused = t.session->apply_to_prefab(t.body);
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().find("\"flag\"") != std::string::npos);
    CHECK(read_text(t.game / "prefabs/tank.json").value() == before);
    CHECK(t.all("banner").size() == 1);
    REQUIRE_OK(t.doc().rename(flag, ""));
    REQUIRE_OK(t.session->apply_to_prefab(t.body));
    CHECK(t.all("flag").empty());

    // An instance below itself would never end.
    Result<EntityKey> inner = t.session->place_asset(prefab.value(), {0, 0});
    REQUIRE_OK(inner);
    REQUIRE_OK(t.doc().move_in_tree({inner.value()}, second));
    CHECK(t.session->apply_to_prefab(second).error().find("contain itself") != std::string::npos);
    REQUIRE_OK(t.doc().undo());

    REQUIRE_OK(t.session->unlink_prefab(second));
    CHECK(t.doc().prefab(second).empty());
    CHECK(t.all("barrel") == std::vector<Vec2>{{108, 40}, {208, 90}, {8, -10}});
    CHECK_FALSE(t.session->save_as_prefab(t.named("turret"), "x").ok());  // a part of the first one

    // Everything survives saving, opening and playing.
    REQUIRE_OK(t.session->save());
    const Json scene = t.doc().to_json();
    CHECK(scene["version"] == 2);
    CHECK(scene["dimension"] == "2d");
    REQUIRE_OK(t.session->open_scene(AssetId("scenes/main")));
    CHECK(t.doc().to_json() == scene);
    REQUIRE_OK(t.session->play());
    t.session->engine().frame();
    REQUIRE_OK(t.session->stop());
    CHECK(t.doc().to_json() == scene);
    CHECK(t.session->engine().project().dimension == Dimension::Two);
    REQUIRE_OK(t.session->save_project(t.session->engine().project()));
    CHECK(file(t.game / "project.json")["version"] == 1);
}

TEST_CASE("a part that another scene file changes stays in the prefab") {
    Tank t;
    Result<AssetId> prefab = t.session->save_as_prefab(t.body, "Tank");
    REQUIRE_OK(prefab);
    REQUIRE_OK(t.doc().set_field({t.named("turret")}, "Shape", "layer", 7));
    REQUIRE_OK(t.session->save_as("First"));
    REQUIRE_OK(t.session->new_scene());
    REQUIRE_OK(t.session->place_asset(prefab.value(), {0, 0}));
    const EntityKey here = t.doc().primary();
    REQUIRE_OK(t.doc().remove({t.named("turret")}));
    const Result<void> refused = t.session->apply_to_prefab(here);
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().find("scenes/first") != std::string::npos);
    CHECK(file(t.game / "prefabs/tank.json")["children"].size() == 2);
    REQUIRE_OK(t.session->open_scene(AssetId("scenes/first")));
}

TEST_CASE("a new 3D project and scene") {
    TempDir dir("new3d");
    REQUIRE_OK(create_project({dir.path() / "game", "Deep", 1280, 720, Dimension::Three}));
    const Json project = file(dir.path() / "game/project.json");
    CHECK(project["version"] == 2);
    CHECK(project["dimension"] == "3d");
    CHECK(project["window"]["scale"] == 1);
    REQUIRE_OK(Project::load(dir.path() / "game"));
    CHECK(file(dir.path() / "game/scenes/main.json")["dimension"] == "3d");
    CHECK(std::filesystem::exists(dir.path() / "game/scripts/character.lua"));
    CHECK(std::filesystem::exists(dir.path() / "game/scripts/camera.lua"));
    std::string names;
    const Json empty_scene = start_scene_3d();
    for (const Json& entity : empty_scene["entities"])  // File > New 3D scene
        names += entity["name"].get<std::string>() + " ";
    CHECK(names == "camera sun ground environment ");
    // The 2D editor does not offer anything of 3D.
    for (const EntityTemplate& entity : entity_templates())
        CHECK(entity.entity.dump().find("3D") == std::string::npos);

    // In a 2D project, a 3D scene is refused and the open scene stays.
    REQUIRE_OK(create_project({dir.path() / "flat", "Flat", 320, 180}));
    auto session = open_session(dir.path() / "flat");
    const Result<void> refused = session->new_scene(Dimension::Three);
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().find("3D") != std::string::npos);
    CHECK(session->document().size() == 1);
    CHECK_FALSE(session->document().dirty());
}

TEST_CASE("names of pictures say what they are for") {
    CHECK(guess_image_usage("Bark_Normal") == "normal");
    CHECK(guess_image_usage("wall-roughness") == "data");
    CHECK(guess_image_usage("floor_arm_2k") == "data");
    CHECK(guess_image_usage("abnormal charm") == "color");
    CHECK(guess_image_usage("bark_diff") == "color");
}

TEST_CASE("which files are materials") {
    CHECK(is_material(Json::parse(material_template())));
    CHECK_FALSE(is_material(Json::parse(R"({"version": 1, "texture": "a", "frame": [8, 8]})")));
    CHECK_FALSE(is_material(Json::parse("[]")));
    TempDir dir("materials");
    CHECK(asset_type_for(dir.write("a.json", R"({"version": 1, "roughness": 0.5})"), Dimension::Three) == "material");
    CHECK(asset_type_for(dir.write("b.json", R"({"version": 1, "frames": []})"), Dimension::Three) == "animation");
    CHECK(asset_type_for(dir.path() / "a.json") == "animation");
    CHECK_FALSE(asset_type_for("model.glb"));
    CHECK(asset_type_for("model.GLB", Dimension::Three) == "model");
    CHECK(asset_type_for("sky.hdr", Dimension::Three) == "image");
    CHECK(asset_type_for("wall.png", Dimension::Three) == "image");
    CHECK(asset_type_for("wall.png") == "texture");
}

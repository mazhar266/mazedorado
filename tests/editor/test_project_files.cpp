#include "maze/runtime/project.hpp"
#include "model/project_files.hpp"
#include "test_support.hpp"

using namespace maze;
using namespace maze::editor;

namespace {

struct Assets {
    TempDir dir{"assets"};
    TempDir outside{"outside"};
    JobSystem jobs{1};
    EventBus events;
    AssetManager assets{jobs, events};

    Assets() {
        const auto loader = [](const AssetSource&) -> Result<AssetFinish<int>> { return Error{"not used"}; };
        register_scene_assets(assets);
        register_script_assets(assets);
        assets.register_type<int>("texture", loader);
        assets.register_type<long>("tilemap",
                                   [](const AssetSource&) -> Result<AssetFinish<long>> { return Error{"not used"}; });
        dir.write("assets.json", R"({"version": 1, "assets": []})");
        REQUIRE_OK(assets.open_manifest(dir.path(), "assets.json"));
    }
    Json manifest() {
        Result<std::string> text = read_text(dir.path() / "assets.json");
        REQUIRE_OK(text);
        return Json::parse(text.value());
    }
};

}  // namespace

TEST_CASE("slugs are valid asset IDs") {
    CHECK(make_slug("My Tank (1)") == "my-tank-1");
    CHECK(make_slug("already_fine") == "already_fine");
    CHECK(make_slug("") == "asset");
    CHECK(make_slug("\xc3\xa9\xc3\xa9") == "asset");
    CHECK(AssetId::is_valid_text(make_slug("  B\xc3\xa4r!!  ")));
}

TEST_CASE("asset types by file name") {
    CHECK(asset_type_for("A.PNG") == "texture");
    CHECK(asset_type_for("map.tmj") == "tilemap");
    CHECK_FALSE(asset_type_for("notes.txt"));
}

TEST_CASE("a new project can be loaded") {
    TempDir dir("new-project");
    const NewProject options{dir.path() / "game", "My First Game", 320, 180};
    REQUIRE_OK(create_project(options));
    Result<Project> project = Project::load(options.dir);
    REQUIRE_OK(project);
    CHECK(project.value().name == "My First Game");
    CHECK(project.value().id == "my-first-game");
    CHECK(project.value().window.width == 320);
    CHECK(project.value().input.axes.size() == 2);
    CHECK_FALSE(create_project(options).ok());  // does not replace one
    CHECK_FALSE(create_project({dir.path() / "x", "", 320, 180}).ok());

    dir.write("used/assets.json", "{}");
    CHECK_FALSE(create_project({dir.path() / "used", "Game", 320, 180}).ok());
    CHECK_FALSE(is_project(dir.path() / "used"));
}

TEST_CASE("imported files are copied and registered with a free ID") {
    Assets a;
    const auto tank = a.outside.write("Big Tank.PNG", "one");
    Result<AssetId> first = import_asset(a.assets, tank);
    REQUIRE_OK(first);
    CHECK(first.value().str() == "textures/big-tank");
    CHECK(read_text(a.dir.path() / "textures/big-tank.png").value() == "one");
    CHECK(a.manifest()["assets"][0]["id"] == "textures/big-tank");
    Result<AssetId> second = import_asset(a.assets, tank);
    REQUIRE_OK(second);
    CHECK(second.value().str() == "textures/big-tank-2");
    CHECK_FALSE(import_asset(a.assets, a.outside.write("notes.txt", "")).ok());
    CHECK_FALSE(import_asset(a.assets, a.outside.path() / "missing.png").ok());
}

TEST_CASE("a file inside the project stays where it is") {
    Assets a;
    const auto file = a.dir.write("pictures/tree.png", "tree");
    Result<AssetId> id = import_asset(a.assets, file);
    REQUIRE_OK(id);
    CHECK(a.assets.info(id.value())->path == "pictures/tree.png");
    CHECK(import_asset(a.assets, file).value() == id.value());
    CHECK(a.assets.entries().size() == 1);
}

TEST_CASE("a Tiled map brings its images") {
    Assets a;
    a.outside.write("tiles.png", "pixels");
    a.outside.write("sets/rock.png", "rock");
    a.outside.write("sets/rock.tsj", R"({"image": "rock.png"})");
    const auto map =
        a.outside.write("level.tmj", R"({"tilesets": [{"image": "tiles.png"}, {"source": "sets/rock.tsj"}]})");
    REQUIRE_OK(import_asset(a.assets, map));
    CHECK(a.assets.find_by_path("tilemaps/level.tmj"));
    CHECK(a.assets.find_by_path("tilemaps/tiles.png"));
    CHECK(a.assets.find_by_path("tilemaps/sets/rock.png"));
    CHECK(std::filesystem::exists(a.dir.path() / "tilemaps/sets/rock.tsj"));

    const auto bad = a.outside.write("bad.tmj", R"({"tilesets": [{"image": "../../far/away.png"}]})");
    CHECK_FALSE(import_asset(a.assets, bad).ok());
}

TEST_CASE("tilesets that name themselves or each other are read once") {
    Assets a;
    a.outside.write("tiles.png", "pixels");
    a.outside.write("self.tsj", R"({"image": "tiles.png", "tilesets": [{"source": "self.tsj"}]})");
    a.outside.write("one.tsj", R"({"tilesets": [{"source": "sub/../two.tsj"}]})");
    a.outside.write("two.tsj", R"({"tilesets": [{"source": "one.tsj"}, {"source": "level.tmj"}]})");
    const auto map = a.outside.write("level.tmj", R"({"tilesets": [{"source": "self.tsj"}, {"source": "one.tsj"}]})");
    REQUIRE_OK(import_asset(a.assets, map));
    CHECK(a.assets.find_by_path("tilemaps/tiles.png"));
    CHECK(std::filesystem::exists(a.dir.path() / "tilemaps/two.tsj"));
    // The same for a map that is in the project already.
    const auto own = a.dir.write("own/level.tmj", R"({"tilesets": [{"source": "level.tmj"}]})");
    REQUIRE_OK(import_asset(a.assets, own));
}

TEST_CASE("file addresses and project IDs") {
    CHECK(file_url(path_from_utf8("/a b/\xC3\xA9#1.lua")) == "file:///a%20b/%C3%A9%231.lua");
    CHECK(file_url(path_from_utf8("C:/x.lua")) == "file:///C:/x.lua");
    CHECK(project_slug("My Game") == "my-game");
    const std::string first = project_slug("\xE0\xA6\x96\xE0\xA7\x87\xE0\xA6\xB2\xE0\xA6\xBE");
    CHECK(first.starts_with("game-"));
    CHECK(first != project_slug("\xE0\xA6\xAC\xE0\xA6\xBE\xE0\xA6\x82"));
    CHECK(AssetId::is_valid_text(first));
}

TEST_CASE("new scripts are registered") {
    Assets a;
    Result<AssetId> id = create_text_asset(a.assets, "script", "Red Enemy", ".lua", script_template("Red Enemy"));
    REQUIRE_OK(id);
    CHECK(id.value().str() == "scripts/red-enemy");
    const std::string text = read_text(a.dir.path() / "scripts/red-enemy.lua").value();
    CHECK(text.find("function RedEnemy:on_update(dt)") != std::string::npos);
    CHECK(script_template("2 fast").find("local Script2Fast") == 0);
}

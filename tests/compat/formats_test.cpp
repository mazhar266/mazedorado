// Version 1 files are read and written with the engine's own functions. The meaning stays, and so does the version.
#include "support.hpp"

#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/platform/files.hpp"
#include "maze/render2d/animation.hpp"
#include "maze/render2d/tilemap.hpp"
#include "maze/scene/scene_manager.hpp"

using namespace maze;
using namespace compat;
namespace fs = std::filesystem;

namespace {

std::string file_name(AssetId id) {  // "scenes/a" -> "scenes-a"
    std::string name(id.str());
    for (char& c : name)
        if (c == '/') c = '-';
    return name;
}

Json components() { return read_json(data_dir() / "expected/components.json"); }

// Every value that the file gives must be in `saved`. Values that are left out have their defaults, which
// components_test.cpp checks.
void check_kept(const Json& given, const Json& saved, const std::string& place) {
    INFO(place);
    if (given.is_object()) {
        REQUIRE(saved.is_object());
        for (const auto& [key, value] : given.items()) {
            REQUIRE_MESSAGE(saved.contains(key), key << " is missing");
            check_kept(value, saved[key], place + "/" + key);
        }
    } else if (given.is_array() && saved.is_array()) {  // [x, y] is short for [x, y, 0], [r, g, b] for [r, g, b, 255]
        REQUIRE(given.size() <= saved.size());
        for (std::size_t i = 0; i < given.size(); ++i)
            check_kept(given[i], saved[i], place + "/" + std::to_string(i));
    } else if (given.is_number() && saved.is_number()) {
        CHECK(given.get<float>() == saved.get<float>());
    } else if (given.is_number() && saved.is_array()) {  // "rotation": 90
        CHECK(given.get<float>() == saved.back().get<float>());
    } else {
        CHECK(given == saved);
    }
}

void check_scene(Engine& engine, AssetId id, const fs::path& file) {
    CAPTURE(id.str());
    const Json original = read_json(file);
    REQUIRE(original["version"] == 1);
    REQUIRE_OK(engine.scenes().load_now(id));
    const Json saved = engine.scenes().save_document();
    const std::vector<std::string> unknown = not_in_version_1(saved, components());
    CHECK_MESSAGE(unknown.empty(), "version 2 could not read the saved scene:" << joined(unknown));

    // Loading what was saved gives the same scene again.
    REQUIRE_OK(engine.scenes().load_document(saved, id));
    const std::vector<std::string> changed = differences(saved, engine.scenes().save_document());
    CHECK_MESSAGE(changed.empty(), "saved twice:" << joined(changed));
}

}  // namespace

TEST_CASE("the scenes and prefabs of the test project are loaded and saved as in version 2") {
    const PrefDir pref;
    const auto engine = open_project(data_dir() / "project");
    AssetManager& assets = engine->assets();
    for (const AssetInfo& info : assets.entries("scene")) {
        check_scene(*engine, info.id, assets.root() / path_from_utf8(info.path));
        REQUIRE_OK(engine->scenes().load_now(info.id));
        check_expected(file_name(info.id), engine->scenes().save_document());
    }
    for (const AssetInfo& info : assets.entries("prefab")) {
        CAPTURE(info.id.str());
        engine->scenes().clear();
        const SceneSerializer& serializer = engine->scenes().serializer();
        const Result<Entity> entity = serializer.spawn_prefab(engine->registry(), info.id, Json::object());
        REQUIRE_OK(entity);
        const Json saved = serializer.make_prefab(engine->registry(), entity.value());
        CHECK(not_in_version_1(saved, components()).empty());
        check_expected(file_name(info.id), saved);
        // An instance without own values stores nothing but the name of the prefab.
        CHECK(serializer.save_entity(engine->registry(), entity.value()) == Json{{"prefab", info.id.str()}});
    }
}

TEST_CASE("the scenes and prefabs of every sample are loaded and saved without a loss") {
    for (const fs::path& dir : sample_projects()) {
        CAPTURE(path_to_utf8(dir.filename()));
        const PrefDir pref;
        const auto engine = open_project(dir);
        AssetManager& assets = engine->assets();
        for (const AssetInfo& info : assets.entries("scene")) {
            const fs::path file = assets.root() / path_from_utf8(info.path);
            check_scene(*engine, info.id, file);
            const Json original = read_json(file);
            const Json saved = engine->scenes().save_document();
            if (!original.contains("entities")) continue;
            REQUIRE(saved["entities"].size() == original["entities"].size());
            for (std::size_t i = 0; i < saved["entities"].size(); ++i) {
                // Instances leave out what is the same as in the prefab, so only complete entities can be compared.
                if (!original["entities"][i].contains("prefab"))
                    check_kept(original["entities"][i], saved["entities"][i], std::to_string(i));
            }
        }
        for (const AssetInfo& info : assets.entries("prefab")) {
            CAPTURE(info.id.str());
            engine->scenes().clear();
            const SceneSerializer& serializer = engine->scenes().serializer();
            const Result<Entity> entity = serializer.spawn_prefab(engine->registry(), info.id, Json::object());
            REQUIRE_OK(entity);
            const Json saved = serializer.make_prefab(engine->registry(), entity.value());
            CHECK(not_in_version_1(saved, components()).empty());
            check_kept(read_json(assets.root() / path_from_utf8(info.path)), saved, "");
        }
    }
}

TEST_CASE("project files are read and written as in version 2") {
    for (const char* name : {"project", "project-minimal"}) {
        const Result<Project> project = Project::load(data_dir() / name);
        REQUIRE_OK(project);
        check_expected(name, project.value().to_json());
    }
    const Json project = read_json(data_dir() / "project/project.json");
    CHECK(differences(project, Project::load(data_dir() / "project").value().to_json()).empty());

    for (const fs::path& dir : sample_projects()) {
        CAPTURE(path_to_utf8(dir.filename()));
        const Result<Project> sample = Project::load(dir);
        REQUIRE_OK(sample);
        const Json saved = sample.value().to_json();
        CHECK(saved["version"] == 1);
        check_kept(read_json(dir / "project.json"), saved, "");
        // Only keys that version 2 knows, in every part of the file.
        const Json known = read_json(data_dir() / "expected/project.json");
        for (const auto& [key, value] : saved.items()) {
            CHECK_MESSAGE(known.contains(key), key << " is new");
            if (key != "window" && key != "physics" && key != "audio") continue;
            for (const auto& [inner, ignored] : value.items())
                CHECK_MESSAGE(known[key].contains(inner), key << "/" << inner << " is new");
        }
    }
}

TEST_CASE("manifests keep their meaning when they are saved") {
    std::vector<fs::path> projects = sample_projects();
    projects.push_back(data_dir() / "project");
    projects.push_back(data_dir() / "project-minimal");
    for (const fs::path& dir : projects) {
        CAPTURE(path_to_utf8(dir.filename()));
        const PrefDir pref;
        const TempDir copy;
        fs::copy(dir, copy / "game", fs::copy_options::recursive);
        const auto engine = open_project(copy / "game");
        const fs::path file = copy.path() / "game" / path_from_utf8(engine->project().asset_manifest);
        // By ID, and without options that are empty: the order of the entries has no meaning.
        const auto by_id = [](const Json& manifest) {
            Json result = Json::object();
            for (Json entry : manifest.at("assets")) {
                if (entry.contains("options") && entry["options"].empty()) entry.erase("options");
                const std::string id = entry.at("id");
                result[id] = std::move(entry);
            }
            return result;
        };
        const Json before = read_json(file);
        REQUIRE_OK(engine->assets().save_manifest());
        const Json after = read_json(file);
        CHECK(after["version"] == 1);
        CHECK(after.size() == before.size());
        const std::vector<std::string> found = differences(by_id(before), by_id(after));
        CHECK_MESSAGE(found.empty(), joined(found));
    }
}

TEST_CASE("animations and maps are read as in version 2") {
    const PrefDir pref;
    const auto engine = open_project(data_dir() / "project");
    const auto animation = engine->assets().load_now<AnimationSet>(AssetId("animations/walk"));
    REQUIRE(animation);
    Json clips = Json::object();
    for (const auto& [name, clip] : animation->clips)
        clips[name] = {{"frames", clip.frames}, {"fps", clip.fps}, {"loop", clip.loop}};
    const Rect region = animation->frame_region(6);
    check_expected("animations-walk", {{"clips", clips}, {"frame 6", {region.x, region.y, region.w, region.h}}});

    const auto map = engine->assets().load_now<TilemapData>(AssetId("maps/room"));
    REQUIRE(map);
    Json out = {{"size", {map->width, map->height, map->tile_size.x, map->tile_size.y}},
                {"properties", map->properties},
                {"tilesets", Json::array()},
                {"layers", Json::array()},
                {"objects", Json::array()},
                {"solid", Json::array()}};
    for (const Tileset& t : map->tilesets) {
        const Rect last = t.region(t.first_id + static_cast<std::uint32_t>(t.tile_count) - 1);
        out["tilesets"].push_back({{"first", t.first_id},
                                   {"texture", t.texture.str()},
                                   {"solid", t.solid},
                                   {"last region", {last.x, last.y, last.w, last.h}}});
    }
    for (const TileLayer& layer : map->layers) {
        Json tiles = Json::array();  // one text for each row
        for (std::size_t i = 0; i < layer.tiles.size(); ++i) {
            const Tile& tile = layer.tiles[i];
            if (i % static_cast<std::size_t>(map->width) == 0) tiles.push_back("");
            tiles.back().get_ref<std::string&>() += " " + std::to_string(tile.id) + (tile.flip_x ? "x" : "") +
                                                    (tile.flip_y ? "y" : "") + (tile.flip_diagonal ? "d" : "");
        }
        out["layers"].push_back({{"name", layer.name},
                                 {"tiles", tiles},
                                 {"offset", {layer.offset.x, layer.offset.y}},
                                 {"opacity", layer.opacity},
                                 {"visible", layer.visible},
                                 {"collision", layer.collision},
                                 {"layer", layer.layer}});
    }
    for (const ObjectLayer& layer : map->object_layers)
        for (const MapObject& o : layer.objects)
            out["objects"].push_back({{"layer", layer.name},
                                      {"id", o.id},
                                      {"name", o.name},
                                      {"type", o.type},
                                      {"position", {o.position.x, o.position.y}},
                                      {"size", {o.size.x, o.size.y}},
                                      {"rotation", o.rotation},
                                      {"properties", o.properties}});
    for (int row = 0; row < map->height; ++row)
        for (int column = 0; column < map->width; ++column)
            out["solid"].push_back(map->solid(column, row));
    check_expected("maps-room", out);
}

TEST_CASE("mistakes in version 1 files are still errors") {
    const PrefDir pref;
    const auto engine = open_project(data_dir() / "project");
    const SceneSerializer& serializer = engine->scenes().serializer();
    for (const char* text : {
             R"({"entities": []})",
             R"({"version": 99, "entities": []})",
             R"({"version": "1", "entities": []})",
             R"({"version": 1, "entities": {}})",
             R"({"version": 1, "things": []})",
             R"({"version": 1, "entities": [{"names": "a"}]})",
             R"({"version": 1, "entities": [{"components": {"Nothing": {}}}]})",
             R"({"version": 1, "entities": [{"components": {"Transform": {"place": [1, 2]}}}]})",
             R"({"version": 1, "entities": [{"components": {"Transform": {"position": "here"}}}]})",
             R"({"version": 1, "entities": [{"components": {"Sprite": {"texture": "sounds/beep"}}}]})",
             R"({"version": 1, "entities": [{"prefab": "prefabs/none"}]})",
             R"({"version": 1, "preload": ["textures/none"]})",
         }) {
        CAPTURE(text);
        CHECK_FALSE(serializer.validate(Json::parse(text)).ok());
    }
}

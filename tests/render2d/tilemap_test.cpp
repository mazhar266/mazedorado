#include "fixture.hpp"

#include "maze/core/log.hpp"
#include "maze/render2d/scene_renderer.hpp"
#include "maze/render2d/tilemap.hpp"

using namespace test;

namespace {

// Parses text as the map "maps/level.tmj". Files that it names come from `files`.
Result<TilemapData> parse(const std::string& text, const std::map<std::string, std::string>& files = {}) {
    const auto bytes = [](const std::string& s) {
        const auto* p = reinterpret_cast<const std::byte*>(s.data());
        return Bytes(p, p + s.size());
    };
    AssetSource source;
    source.info = {AssetId("maps/level"), "tilemap", "maps/level.tmj", {}};
    source.data = bytes(text);
    source.find_relative = [](std::string_view file) -> std::optional<AssetId> {
        if (file == "../images/tiles.png") return AssetId("textures/tiles");
        return std::nullopt;
    };
    source.read_relative = [&](std::string_view file) -> Result<Bytes> {
        const auto it = files.find(std::string(file));
        if (it == files.end()) return Error{"no such file"};
        return bytes(it->second);
    };
    return parse_tilemap(source);
}

Json tileset_json() {
    return Json::parse(R"({"columns":2,"image":"../images/tiles.png","imagewidth":16,"imageheight":16,"margin":0,
        "name":"tiles","spacing":0,"tilecount":4,"tilewidth":8,"tileheight":8,
        "tiles":[{"id":1,"properties":[{"name":"solid","type":"bool","value":true}]}]})");
}

Json map_json() {
    Json map = Json::parse(R"({"type":"map","version":"1.10","orientation":"orthogonal","infinite":false,
        "width":3,"height":2,"tilewidth":8,"tileheight":8,"layers":[
          {"type":"tilelayer","name":"ground","width":3,"height":2,"data":[1,2,0,3,4,2147483649],"opacity":0.5,"visible":true},
          {"type":"group","name":"g","offsetx":4,"offsety":2,"opacity":0.5,"visible":false,"layers":[
            {"type":"tilelayer","name":"walls","width":3,"height":2,"data":[0,0,3,0,0,0],"opacity":1,"visible":true,
             "properties":[{"name":"collision","type":"bool","value":true},{"name":"layer","type":"int","value":5}]},
            {"type":"objectgroup","name":"things","objects":[
              {"id":7,"name":"door","type":"exit","x":10,"y":20,"width":8,"height":4,"rotation":0,
               "properties":[{"name":"to","type":"string","value":"level2"},{"name":"cost","type":"int","value":3}]},
              {"id":8,"name":"spot","class":"spawn","x":1,"y":2,"width":0,"height":0,"point":true},
              {"id":9,"gid":1,"x":0,"y":16,"width":8,"height":8,"rotation":0},
              {"id":10,"x":10,"y":10,"width":8,"height":4,"rotation":90}
            ]}]}],
        "properties":[{"name":"music","type":"string","value":"theme"}]})");
    Json tileset = tileset_json();
    tileset["firstgid"] = 1;
    map["tilesets"] = Json::array({tileset});
    return map;
}

std::string error_of(const Json& map) {
    const auto r = parse(map.dump());
    REQUIRE_FALSE(r.ok());
    return r.error();
}

bool contains(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

}  // namespace

TEST_CASE("tilemap: layers, groups, flags, solid tiles and properties") {
    const auto parsed = parse(map_json().dump());
    REQUIRE_MESSAGE(parsed.ok(), (parsed.ok() ? std::string() : parsed.error()));
    const TilemapData& map = parsed.value();
    CHECK(map.size() == Vec2{24.0f, 16.0f});
    CHECK(map.properties.at("music") == "theme");
    REQUIRE(map.tilesets.size() == 1);
    CHECK(map.tilesets[0].texture == AssetId("textures/tiles"));
    CHECK(map.tilesets[0].region(4) == Rect{8.0f, 8.0f, 8.0f, 8.0f});
    CHECK(map.tilesets[0].region(5).empty());
    CHECK(map.tileset_for(4) == &map.tilesets[0]);
    CHECK(map.tileset_for(5) == nullptr);
    CHECK(map.tileset_for(0) == nullptr);

    REQUIRE(map.layers.size() == 2);
    const TileLayer* ground = map.find_layer("ground");
    REQUIRE(ground);
    CHECK(ground->opacity == 0.5f);
    CHECK(map.tile(*ground, 1, 1).id == 4);
    CHECK(map.tile(*ground, 2, 1).id == 1);
    CHECK(map.tile(*ground, 2, 1).flip_x);
    CHECK_FALSE(map.tile(*ground, 2, 1).flip_y);
    CHECK(map.tile(*ground, 3, 0).id == 0);
    CHECK(map.tile(*ground, -1, 0).id == 0);
    const TileLayer* walls = map.find_layer("walls");
    REQUIRE(walls);
    CHECK(walls->offset == Vec2{4.0f, 2.0f});
    CHECK(walls->opacity == 0.5f);
    CHECK_FALSE(walls->visible);
    CHECK(walls->collision);
    CHECK(walls->layer == 5);

    CHECK_FALSE(map.solid(0, 0));
    CHECK(map.solid(1, 0));            // the tile is solid
    CHECK(map.solid(2, 0));            // the layer is solid
    CHECK_FALSE(map.solid(1, 1));
    CHECK_FALSE(map.solid(5, 0));

    const ObjectLayer* things = map.find_objects("things");
    REQUIRE(things);
    REQUIRE(things->objects.size() == 4);
    const MapObject& door = things->objects[0];
    CHECK(door.type == "exit");
    CHECK(door.position == Vec2{18.0f, 24.0f});       // centre, moved with the group
    CHECK(door.properties.at("to") == "level2");
    CHECK(door.properties.at("cost") == 3);
    CHECK(things->objects[1].type == "spawn");
    CHECK(things->objects[1].position == Vec2{5.0f, 4.0f});
    CHECK(things->objects[2].position == Vec2{8.0f, 14.0f});    // tile objects start at the bottom left
    CHECK(things->objects[3].position == Vec2{12.0f, 16.0f});   // turned about its corner
    CHECK(map.find_objects("ground") == nullptr);
}

TEST_CASE("tilemap: base64 data and external tilesets") {
    Json map = map_json();
    // 1, 2, 0, 3, 4, 0xE0000002 as little endian numbers
    map["layers"][0]["data"] = "AQAAAAIAAAAAAAAAAwAAAAQAAAACAADg";
    map["layers"][0]["encoding"] = "base64";
    map["layers"][0]["compression"] = "";
    map["tilesets"] = Json::array({{{"firstgid", 1}, {"source", "sets/tiles.tsj"}}});
    Json tileset = tileset_json();
    tileset["image"] = "../../images/tiles.png";          // relative to the tileset
    const auto parsed = parse(map.dump(), {{"sets/tiles.tsj", tileset.dump()}});
    REQUIRE_MESSAGE(parsed.ok(), (parsed.ok() ? std::string() : parsed.error()));
    const Tile tile = parsed.value().layers[0].tiles[5];
    CHECK(tile.id == 2);
    CHECK(tile.flip_x);
    CHECK(tile.flip_y);
    CHECK(tile.flip_diagonal);
    CHECK(parsed.value().layers[0].tiles[4].id == 4);
    CHECK(parsed.value().tilesets[0].texture == AssetId("textures/tiles"));
}

TEST_CASE("tilemap: errors say what is wrong") {
    CHECK_FALSE(parse("nonsense").ok());
    CHECK_FALSE(parse("[]").ok());
    CHECK_FALSE(parse("{}").ok());
    Json map = map_json();
    map["infinite"] = true;
    CHECK(contains(error_of(map), "Infinite"));
    map = map_json();
    map["orientation"] = "isometric";
    CHECK(contains(error_of(map), "Orthogonal"));
    map = map_json();
    map["layers"][0]["compression"] = "zlib";
    map["layers"][0]["encoding"] = "base64";
    map["layers"][0]["data"] = "AAAA";
    CHECK(contains(error_of(map), "CSV"));
    map["layers"][0]["compression"] = "";
    CHECK(contains(error_of(map), "ground"));             // too few tiles
    map["layers"][0]["data"] = "A*AA";
    CHECK(contains(error_of(map), "base64"));
    map = map_json();
    map["layers"].push_back({{"type", "imagelayer"}, {"name", "sky"}});
    CHECK(contains(error_of(map), "sky"));
    map = map_json();
    map["layers"][0]["data"][0] = 99;
    CHECK(contains(error_of(map), "99"));
    map["layers"][0]["data"][0] = "x";
    error_of(map);
    map = map_json();
    map["tilesets"] = Json::array({{{"firstgid", 1}, {"source", "tiles.tsx"}}});
    CHECK(contains(error_of(map), ".tsj"));
    map["tilesets"] = Json::array({{{"firstgid", 1}, {"source", "missing.tsj"}}});
    CHECK(contains(error_of(map), "missing.tsj"));
    map = map_json();
    map["tilesets"][0]["image"] = "other.png";
    CHECK(contains(error_of(map), "manifest"));
    map["tilesets"][0].erase("image");
    CHECK(contains(error_of(map), "one image"));
    map = map_json();
    map["width"] = -3;
    error_of(map);
    map["width"] = "wide";
    error_of(map);
}

namespace {

// A tileset of two tiles of 8 x 8 (first: quarters of four colors, second: yellow), and a map with them.
struct MapScene {
    Screen screen;
    Project project;
    Registry registry;
    MapScene(const std::string& name, int width, int height, const Json& tiles, int cell = 8)
        : project(name, *screen.renderer) {
        Image sheet = blank(16, 8, kYellow);
        const Image first = quarters(8);
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x)
                set_pixel(sheet, x, y, pixel(first, x, y));
        }
        project.add_image("textures/tiles", "images/tiles.png", sheet);
        Json tileset = {{"firstgid", 1},  {"name", "t"},  {"image", "images/tiles.png"},
                        {"tilecount", 2}, {"columns", 2}, {"tilewidth", 8},
                        {"tileheight", 8}};
        Json map = {{"orientation", "orthogonal"},
                    {"infinite", false},
                    {"width", width},
                    {"height", height},
                    {"tilewidth", cell},
                    {"tileheight", cell},
                    {"tilesets", Json::array({tileset})},
                    {"layers", Json::array({{{"type", "tilelayer"}, {"name", "a"}, {"data", tiles}}})}};
        project.add_text("maps/level", "tilemap", "level.tmj", map.dump());
        project.open();
        project.assets->load<TilemapData>(AssetId("maps/level"));
        keep = project.assets->load<TilemapData>(AssetId("maps/level"));
        project.assets->wait_all();
        REQUIRE(keep);
    }
    AssetHandle<TilemapData> keep;
    Entity add_map(Vec2 position) {
        const Entity e = spawn(registry, position);
        registry.add<Tilemap>(e).map = AssetId("maps/level");
        return e;
    }
    CameraView view{{32.0f, 32.0f}, 1.0f, 0.0f, {64.0f, 64.0f}};
    void draw() {
        screen->begin_frame(kBlack);
        render_scene(*screen.renderer, *project.assets, registry, view, 1.0f);
        screen->flush();
    }
};

constexpr std::uint32_t kFlipX = 0x80000000u, kFlipY = 0x40000000u, kFlipD = 0x20000000u;

}  // namespace

TEST_CASE("tilemap: drawn tiles, in all eight orientations") {
    std::vector<std::uint32_t> tiles;
    for (std::uint32_t i = 0; i < 8; ++i)
        tiles.push_back(1u | (i & 1 ? kFlipX : 0) | (i & 2 ? kFlipY : 0) | (i & 4 ? kFlipD : 0));
    MapScene s("flips", 4, 2, tiles);
    CHECK(s.keep->tilesets[0].texture_slot);
    CHECK(s.keep->tilesets[0].texture_slot->state == AssetState::Ready);
    s.add_map({8.0f, 16.0f});
    s.draw();
    CHECK(s.screen->stats().draw_calls == 1);
    CHECK(s.screen->stats().sprites == 8);
    const Image image = s.screen.shot("tile_flips");
    const Image original = quarters(8);
    for (int i = 0; i < 8; ++i) {
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                // Tiled: first the diagonal flip (swap x and y), then the others.
                int u = i & 1 ? 7 - x : x, v = i & 2 ? 7 - y : y;
                if (i & 4) std::swap(u, v);
                INFO("orientation ", i, " at ", x, ", ", y);
                REQUIRE(pixel(image, 8 + i % 4 * 8 + x, 16 + i / 4 * 8 + y) == pixel(original, u, v));
            }
        }
    }
    CHECK(pixel(image, 7, 16) == kBlack);
    CHECK(pixel(image, 40, 16) == kBlack);
}

TEST_CASE("tilemap: only visible tiles are drawn, without gaps") {
    MapScene s("large", 200, 200, std::vector<int>(200 * 200, 2));
    s.add_map({0.0f, 0.0f});
    s.view.center = {803.3f, 797.7f};
    s.draw();
    CHECK(count_pixels(s.screen.shot(), kYellow) == 64 * 64);
    CHECK(s.screen->stats().sprites <= 100);
    CHECK(s.screen->stats().sprites >= 81);
    CHECK(s.screen->stats().draw_calls == 1);
    s.view.zoom = 1.7f;
    s.draw();
    CHECK(count_pixels(s.screen.shot(), kYellow) == 64 * 64);
    s.view = {{0.0f, 0.0f}, 1.0f, 0.0f, {64.0f, 64.0f}};     // the corner of the map is in the middle
    s.draw();
    CHECK(count_pixels(s.screen.shot(), kYellow) == 32 * 32);
    CHECK(s.screen->stats().sprites <= 25);
    s.view.center = {-100.0f, 0.0f};
    s.draw();
    CHECK(s.screen->stats().sprites == 0);
    CHECK(s.screen->stats().culled == 1);
}

TEST_CASE("tilemap: tiles larger than a cell stand on its bottom left corner") {
    MapScene s("tall", 2, 2, {0, 0, 2, 0}, 4);               // tiles of 8 in cells of 4
    s.add_map({16.0f, 16.0f});
    s.draw();
    const Image image = s.screen.shot();
    CHECK(count_pixels(image, kYellow) == 64);
    CHECK(pixel(image, 16, 23) == kYellow);
    CHECK(pixel(image, 23, 16) == kYellow);
    CHECK(pixel(image, 16, 15) == kBlack);
    CHECK(pixel(image, 16, 24) == kBlack);
    s.view.center = {32.0f + 22.0f, 32.0f};                   // only the part outside its cell is in view
    s.draw();
    CHECK(count_pixels(s.screen.shot(), kYellow) > 0);
}

TEST_CASE("tilemap: entity bounds and scale") {
    MapScene s("scaled", 2, 2, {2, 2, 2, 2});
    const Entity e = s.add_map({8.0f, 8.0f});
    s.registry.get<Transform>(e).scale = {2.0f, 3.0f, 1.0f};
    s.draw();
    CHECK(count_pixels(s.screen.shot(), kYellow) == 32 * 48);
    CHECK(entity_bounds(*s.project.assets, s.registry, e) == Rect{8.0f, 8.0f, 32.0f, 48.0f});
}

TEST_CASE("tilemap: a tileset image of the wrong asset type is an error") {
    Screen screen;
    Project project("wrong_type", *screen.renderer);
    project.add_text("sheets/tiles", "animation", "tiles.png", "{}");
    Json tileset = {{"firstgid", 1}, {"name", "t"},    {"image", "tiles.png"}, {"tilecount", 1},
                    {"columns", 1},  {"tilewidth", 8}, {"tileheight", 8}};
    const Json map = {{"width", 1},
                      {"height", 1},
                      {"tilewidth", 8},
                      {"tileheight", 8},
                      {"tilesets", Json::array({tileset})},
                      {"layers", Json::array()}};
    project.add_text("maps/level", "tilemap", "level.tmj", map.dump());
    project.open();
    const auto handle = project.assets->load_now<TilemapData>(AssetId("maps/level"));
    CHECK(handle.state() == AssetState::Failed);
}

TEST_CASE("tilemap: maps that are too large or too deep fail with a clear error") {
    Json map = map_json();
    map["layers"] = Json::array();
    map["width"] = map["height"] = 1'000'000;             // no layer, so no tile data that could be missing
    CHECK(contains(error_of(map), "too large"));
    map["width"] = 4'000'001, map["height"] = 1;
    CHECK_FALSE(parse(map.dump()).ok());
    map["width"] = map["height"] = 2000;                  // just allowed
    CHECK(parse(map.dump()).ok());

    // Each layer is allowed, all together are not.
    map["width"] = map["height"] = 1500;
    const Json layer = {{"type", "tilelayer"}, {"name", "l"}, {"data", std::vector<int>(1500 * 1500, 0)}};
    map["layers"] = Json::array({layer});
    CHECK(parse(map.dump()).ok());
    map["layers"].push_back(layer);
    CHECK(contains(error_of(map), "too large"));

    const auto nested = [](int depth) {
        Json layers = Json::array();
        for (int i = 0; i < depth; ++i)
            layers = Json::array({{{"type", "group"}, {"name", "g"}, {"layers", layers}}});
        Json out = map_json();
        out["layers"] = layers;
        return out;
    };
    CHECK(parse(nested(32).dump()).ok());
    CHECK(contains(error_of(nested(33)), "groups"));
    std::string deep = nested(0).dump();
    const std::string group = R"({"type":"group","name":"g","layers":[)";
    std::string open, close;
    for (int i = 0; i < 100'000; ++i)
        open += group, close += "]}";
    const std::string empty = R"("layers":[])";
    deep.replace(deep.find(empty), empty.size(), R"("layers":[)" + open + close + "]");
    CHECK_FALSE(parse(deep).ok());
}

TEST_CASE("tilemap: one warning names the features that are not read") {
    const auto warnings = [](const Json& map) {
        const auto old = log::recent();
        const std::uint64_t after = old.empty() ? 0 : old.back().sequence;
        REQUIRE(parse(map.dump()).ok());
        std::vector<std::string> out;
        for (const log::Message& m : log::recent(after)) {
            if (contains(m.text, "not supported")) out.push_back(m.text);
        }
        return out;
    };
    Json map = map_json();
    map["tilesets"][0]["tileoffset"] = {{"x", 0}, {"y", 0}};
    CHECK(warnings(map).empty());
    map["tilesets"][0]["tileoffset"]["y"] = 3;
    for (int id : {2, 3}) {
        map["tilesets"][0]["tiles"].push_back({{"id", id}, {"animation", {{{"tileid", 0}, {"duration", 100}}}}});
    }
    Json& objects = map["layers"][1]["layers"][1]["objects"];
    objects.push_back({{"id", 20}, {"polygon", {{{"x", 0}, {"y", 0}}}}});
    objects.push_back({{"id", 21}, {"polyline", {{{"x", 0}, {"y", 0}}}}});
    const auto found = warnings(map);
    REQUIRE(found.size() == 1);
    CHECK(contains(found[0], "maps/level.tmj"));
    CHECK(contains(found[0], "offset"));
    CHECK(contains(found[0], "animated"));
    CHECK(contains(found[0], "polygons"));
}

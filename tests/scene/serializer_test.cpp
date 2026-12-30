#include "fixture.hpp"

using namespace maze;
using namespace test;

namespace {

struct Fixture : SceneFixture {
    SceneSerializer serializer{components, assets};
    Registry registry;

    // Error text for one entity of a scene; empty when it is valid.
    std::string error_of(const char* entity) {
        const Json scene = {{"version", 1}, {"entities", Json::array({Json::object(), Json::parse(entity)})}};
        const Result<void> checked = serializer.validate(scene);
        const Result<void> loaded = serializer.load(scene, registry);
        CHECK(checked.ok() == loaded.ok());
        CHECK(checked.error() == loaded.error());
        if (!loaded) CHECK(registry.size() == 0);  // nothing is made on error
        registry.clear();
        return checked.error();
    }
};

const char* const kFullScene = R"({"version": 1, "preload": ["pictures/extra"], "entities": [
    {"name": "first", "tags": ["a", "b"], "components": {
        "Transform": {"position": [0.1, 2, 3], "rotation": 90, "scale": [2, 2]},
        "Thing": {"picture": "pictures/player", "layer": -4, "speed": 0.333, "kind": "large", "names": ["x"],
                  "properties": {"text": "\u00e4 \"q\"", "list": [1, 2.5, null], "deep": {"er": {}}}}}},
    {},
    {"prefab": "prefabs/enemy"},
    {"prefab": "prefabs/enemy", "name": "", "tags": ["other"], "components": {
        "Transform": {"position": [500, 300]}, "Marker": null,
        "Thing": {"layer": 7, "properties": {"health": 50}}}},
    {"components": {"Marker": {"on": false}}}]})";

}  // namespace

TEST_CASE_FIXTURE(Fixture, "load, save, load gives the same file") {
    const Json scene = Json::parse(kFullScene);
    const Result<void> loaded = serializer.load(scene, registry);
    REQUIRE_MESSAGE(loaded.ok(), loaded.error());
    CHECK(registry.size() == 5);
    const std::string first = format_json(serializer.save(registry, scene));

    for (int i = 0; i < 3; ++i) {
        Registry other;
        REQUIRE(serializer.load(Json::parse(first), other).ok());
        CHECK(format_json(serializer.save(other, Json::parse(first))) == first);
    }
    // The same registry again: indices, and with them the order, start from the beginning.
    registry.clear();
    REQUIRE(serializer.load(Json::parse(first), registry).ok());
    CHECK(format_json(serializer.save(registry, scene)) == first);

    const Json saved = Json::parse(first);
    CHECK(saved["preload"] == scene["preload"]);
    CHECK(saved["entities"][0]["components"]["Thing"] == scene["entities"][0]["components"]["Thing"]);
    CHECK(saved["entities"][0]["components"]["Transform"]["position"].dump() == "[0.1,2.0,3.0]");
    CHECK(saved["entities"][1] == Json::object());
}

TEST_CASE_FIXTURE(Fixture, "lists of objects") {
    const Json scene = Json::parse(R"({"version": 1, "entities": [
        {"components": {"Chain": {"links": [{"node": "a", "weight": 0.25}, {"node": "", "names": ["x", "y"]}], "stiffness": 1.0}}},
        {"components": {"Chain": {"stiffness": 0.5}}}]})");
    REQUIRE(serializer.load(scene, registry).ok());
    const Entity e = registry.view<Chain>().first();
    REQUIRE(registry.get<Chain>(e).links.size() == 2);
    CHECK(registry.get<Chain>(e).links[0] == Chain::Link{"a", 0.25f, {}});
    CHECK(registry.get<Chain>(e).links[1] == Chain::Link{"", 1.0f, {"x", "y"}});
    // Only what is not the default, and no empty list.
    const Json saved = serializer.save(registry, scene);
    CHECK(saved["entities"] == scene["entities"]);

    // A list of an instance takes the place of the prefab's list, and is saved only when it differs.
    const Json instances = Json::parse(R"({"version": 1, "entities": [{"prefab": "prefabs/chain"},
        {"prefab": "prefabs/chain", "components": {"Chain": {"links": [{"node": "c", "weight": 0.5}]}}}]})");
    registry.clear();
    REQUIRE(serializer.load(instances, registry).ok());
    CHECK(serializer.save(registry, instances)["entities"] == instances["entities"]);

    CHECK(error_of(R"({"components": {"Chain": {"links": [{"node": "a"}, {"node": "b", "weigth": 1}]}}})") ==
          "entity 1: Chain.links[1]: unknown field \"weigth\" (fields: node, weight, names)");
    CHECK(error_of(R"({"components": {"Chain": {"links": [{"weight": 2}]}}})").find("Chain.links[0].weight") !=
          std::string::npos);
    CHECK(error_of(R"({"components": {"Chain": {"links": {"node": "a"}}}})").find("Chain.links: expected a list") !=
          std::string::npos);
}

TEST_CASE_FIXTURE(Fixture, "loading makes entities in file order") {
    REQUIRE(serializer.load(Json::parse(kFullScene), registry).ok());
    const std::vector<Entity> e = registry.entities();
    CHECK(registry.get<Name>(e[0]).value == "first");
    CHECK(registry.get<Tags>(e[0]).values == std::vector<std::string>{"a", "b"});
    CHECK(registry.get<Transform>(e[0]).rotation == Vec3{0, 0, 90});
    CHECK(registry.get<Transform>(e[0]).scale == Vec3{2, 2, 1});
    CHECK_FALSE(registry.has<Transform>(e[1]));
}

TEST_CASE_FIXTURE(Fixture, "an instance's values go on top of the prefab") {
    REQUIRE(serializer.load(Json::parse(kFullScene), registry).ok());
    const std::vector<Entity> e = registry.entities();

    CHECK(registry.get<Name>(e[2]).value == "enemy");
    CHECK(registry.get<Thing>(e[2]).layer == 3);
    CHECK(registry.get<PrefabInstance>(e[2]).prefab == AssetId("prefabs/enemy"));

    CHECK_FALSE(registry.has<Name>(e[3]));
    CHECK(registry.get<Tags>(e[3]).values == std::vector<std::string>{"other"});
    CHECK_FALSE(registry.has<Marker>(e[3]));
    const Thing& thing = registry.get<Thing>(e[3]);
    CHECK(thing.layer == 7);
    CHECK(thing.speed == 0.1f);
    CHECK(thing.names == std::vector<std::string>{"a", "b"});
    CHECK(thing.properties == Json::parse(R"({"health": 50, "drops": {"coin": 1}})"));
    CHECK(registry.get<Transform>(e[3]).position == Vec3{500, 300, 5});
}

TEST_CASE_FIXTURE(Fixture, "saving a prefab instance writes only the differences") {
    REQUIRE(serializer.load(Json::parse(kFullScene), registry).ok());
    const std::vector<Entity> e = registry.entities();
    CHECK(serializer.save_entity(registry, e[2]) == Json{{"prefab", "prefabs/enemy"}});
    CHECK(serializer.save_entity(registry, e[3]) == Json::parse(R"({
        "prefab": "prefabs/enemy", "name": "", "tags": ["other"], "components": {
            "Transform": {"position": [500, 300, 5]}, "Marker": null,
            "Thing": {"layer": 7, "properties": {"health": 50}}}})"));

    // Changes made by the program count too, and arrays are written as a whole.
    registry.get<Thing>(e[2]).names = {"a"};
    registry.get<Thing>(e[2]).properties["new"] = true;
    registry.remove<Name>(e[2]);
    CHECK(serializer.save_entity(registry, e[2]) == Json::parse(R"({"prefab": "prefabs/enemy", "name": "",
        "components": {"Thing": {"names": ["a"], "properties": {"new": true}}}})"));
}

TEST_CASE_FIXTURE(Fixture, "a later change of the prefab reaches saved instances") {
    REQUIRE(serializer.load(Json::parse(kFullScene), registry).ok());
    const Json saved = serializer.save(registry);
    std::string prefab = dir.read("enemy.json");
    prefab.replace(prefab.find("0.1"), 3, "0.9");
    dir.write("enemy.json", prefab);
    assets.reload(AssetId("prefabs/enemy"));
    assets.wait_all();
    registry.clear();
    REQUIRE(serializer.load(saved, registry).ok());
    CHECK(registry.get<Thing>(registry.entities()[3]).speed == 0.9f);
    CHECK(registry.get<Thing>(registry.entities()[3]).layer == 7);
}

TEST_CASE_FIXTURE(Fixture, "errors name entity, component and field") {
    CHECK(error_of(R"({"name": "tank", "components": {"Thing": {"layer": "top"}}})") ==
          "entity 1 \"tank\": Thing.layer: expected an integer, got string \"top\"");
    CHECK(error_of(R"({"name": "tank", "components": {"Thing": {"colour": 1}}})")
              .starts_with("entity 1 \"tank\": Thing: unknown field \"colour\" (fields: picture,"));
    CHECK(error_of(R"({"name": "tank", "components": {"Wheel": {}}})")
              .starts_with("entity 1 \"tank\": unknown component \"Wheel\" (known: Marker, Thing, Transform)"));
    CHECK(error_of(R"({"components": {"Thing": {"picture": "pictures/nothing"}}})") ==
          "entity 1: Thing.picture: asset \"pictures/nothing\" is not in the manifest");
    CHECK(error_of(R"({"components": {"Thing": {"picture": "scenes/level1"}}})") ==
          "entity 1: Thing.picture: asset \"scenes/level1\" is a scene, not a picture");
    CHECK(error_of(R"({"prefab": "prefabs/enemy", "components": {"Thing": {"kind": "huge"}}})") ==
          "entity 1 \"prefabs/enemy\": Thing.kind: \"huge\" is not one of \"small\", \"large\"");
    CHECK(error_of(R"({"prefab": "prefabs/none"})").find("prefabs/none") != std::string::npos);
    CHECK(error_of(R"({"prefab": "pictures/enemy"})").find("is a picture, not a prefab") != std::string::npos);
    CHECK(error_of(R"({"nam": "x"})").starts_with("entity 1: unknown key \"nam\""));
    for (const char* bad :
         {"5", R"({"name": 5})", R"({"tags": "a"})", R"({"tags": [1]})", R"({"components": [1]})",
          R"({"components": {"Thing": 5}})", R"({"components": {"Thing": {"properties": 5}}})", R"({"prefab": 5})"}) {
        CAPTURE(bad);
        CHECK(error_of(bad).starts_with("entity 1"));
    }
    CHECK(error_of(R"({"components": {"Thing": null}})").empty());
}

TEST_CASE_FIXTURE(Fixture, "errors in the scene itself and in a prefab file") {
    for (const char* bad :
         {"[]", "{}", R"({"version": 2})", R"({"version": 1, "x": 1})", R"({"version": 1, "entities": {}})",
          R"({"version": 1, "preload": "a"})", R"({"version": 1, "preload": ["pictures/none"]})"}) {
        CAPTURE(bad);
        CHECK_FALSE(serializer.validate(Json::parse(bad)).ok());
    }
    dir.write("enemy.json", R"({"version": 1, "components": {"Thing": {"layer": 1000}}})");
    CHECK(error_of(R"({"prefab": "prefabs/enemy"})") ==
          "entity 1 \"prefabs/enemy\": prefab \"prefabs/enemy\": Thing.layer: must be at most 100, got 1000");
}

TEST_CASE_FIXTURE(Fixture, "a prefab cannot name a prefab") {
    dir.write("enemy.json", R"({"version": 1, "prefab": "prefabs/enemy"})");
    CHECK(error_of(R"({"prefab": "prefabs/enemy"})").find("unknown key \"prefab\"") != std::string::npos);
}

TEST_CASE_FIXTURE(Fixture, "spawning while the game runs") {
    const Result<Entity> spawned = serializer.spawn_prefab(
        registry, AssetId("prefabs/enemy"),
        Json::parse(R"({"name": "boss", "components": {"Thing": {"properties": {"health": 1}}}})"));
    REQUIRE(spawned.ok());
    CHECK(registry.get<Name>(spawned.value()).value == "boss");
    CHECK(registry.get<Thing>(spawned.value()).properties["drops"]["coin"] == 1);
    CHECK(serializer.spawn_prefab(registry, AssetId("prefabs/enemy"), Json::object()).ok());
    CHECK(registry.size() == 2);

    const Result<Entity> bad = serializer.spawn_prefab(registry, AssetId("prefabs/enemy"),
                                                       Json::parse(R"({"components": {"Thing": {"layer": "x"}}})"));
    REQUIRE_FALSE(bad.ok());
    CHECK(bad.error().find("Thing.layer") != std::string::npos);
    CHECK_FALSE(serializer.spawn_prefab(registry, AssetId("prefabs/none"), Json::object()).ok());
    CHECK_FALSE(serializer.create_entity(registry, Json::parse(R"({"components": {"X": {}}})")).ok());
    CHECK(registry.size() == 2);
    CHECK(serializer.create_entity(registry, Json::parse(R"({"prefab": "prefabs/enemy"})")).ok());
}

TEST_CASE_FIXTURE(Fixture, "making a prefab from an entity") {
    const Entity e =
        serializer.create_entity(registry, Json::parse(R"({"prefab": "prefabs/enemy", "name": "new"})")).value();
    const Json prefab = serializer.make_prefab(registry, e);
    CHECK(prefab["version"] == 1);
    CHECK(prefab["name"] == "new");
    CHECK_FALSE(prefab.contains("prefab"));
    CHECK(prefab["components"]["Thing"]["properties"]["health"] == 100);
    dir.write("enemy.json", format_json(prefab));
    assets.reload(AssetId("prefabs/enemy"));
    assets.wait_all();
    const Entity again = serializer.spawn_prefab(registry, AssetId("prefabs/enemy"), Json::object()).value();
    CHECK(serializer.make_prefab(registry, again) == prefab);
}

TEST_CASE_FIXTURE(Fixture, "collecting assets") {
    const Json scene = Json::parse(dir.read("level1.json"));
    CHECK(serializer.collect_assets(scene) == std::vector{AssetId("pictures/extra"), AssetId("pictures/player"),
                                                          AssetId("prefabs/enemy"), AssetId("pictures/enemy")});
    // A prefab that is only preloaded brings its assets too.
    CHECK(serializer.collect_assets(Json::parse(R"({"version": 1, "preload": ["prefabs/enemy"]})")).size() == 2);
    CHECK(serializer.collect_assets(Json::parse(dir.read("enemy.json"))) == std::vector{AssetId("pictures/enemy")});
}

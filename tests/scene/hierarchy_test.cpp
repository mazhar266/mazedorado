// Version 2 of the scene and prefab files: dimension, parents, and prefabs with several entities.
#include "fixture.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/scene/scene_manager.hpp"

using namespace maze;
using namespace test;

namespace {

struct Lamp {
    float power = 1.0f;
    std::vector<AssetId> pictures;
};
struct Flat {};
// A component of version 1 that got a new field, and a new component for both kinds of scenes.
struct Old {
    int first = 1;
    int added = 5;
};
struct New {};

struct Fixture : SceneFixture {
    SceneSerializer serializer{components, assets};
    Registry registry;

    Fixture() {
        components.add<Lamp>("Lamp")
            .field("power", &Lamp::power)
            .field("pictures", &Lamp::pictures, {.asset_type = "picture"})
            .only_in(Dimension::Three);
        components.add<Flat>("Flat").only_in(Dimension::Two);
        components.add<Old>("Old").field("first", &Old::first).field("added", &Old::added, {.since = 2});
        components.add<New>("New").since(2);
        prefab("hand", R"({"version": 2, "name": "hand", "components": {"Transform": {}}, "children": [
            {"id": "finger", "name": "finger", "components": {"Transform": {"position": [0, 0, 1]}, "Marker": {}}}]})");
        prefab("robot", R"({"version": 2, "name": "robot", "tags": ["machine"], "components": {"Transform": {}},
            "children": [
            {"id": "ring", "parent": "arm/finger", "name": "ring", "components": {"Transform": {}}},
            {"id": "head", "name": "head", "components": {"Transform": {"position": [0, 2, 0]}, "Thing": {"layer": 1}}},
            {"id": "arm", "parent": "head", "prefab": "prefabs/hand", "name": "arm",
             "overrides": {"finger": {"components": {"Marker": {"on": false}}}}}]})");
    }
    void prefab(const std::string& name, std::string_view text) {
        dir.write(name + ".json", text);
        const AssetId id("prefabs/" + name);
        if (assets.info(id)) {
            assets.reload(id);
            assets.wait_all();
        } else {
            REQUIRE(assets.add_entry({id, "prefab", name + ".json"}).ok());
        }
    }
    void load(std::string_view text) {
        registry.clear();
        const Result<void> r = serializer.load(Json::parse(text), registry);
        REQUIRE_MESSAGE(r.ok(), r.error());
    }
    std::string error_of(std::string_view scene) {
        const Result<void> r = serializer.validate(Json::parse(scene));
        Registry other;
        CHECK(serializer.load(Json::parse(scene), other).error() == r.error());
        CHECK(other.size() == 0);
        return r.error();
    }
    std::string error_of_2d(const std::string& entities) {
        return error_of(R"({"version": 2, "dimension": "2d", "entities": [)" + entities + "]}");
    }
    Entity find(std::string_view name) const { return find_by_name(registry, name); }
    // Saved text, after checking that loading and saving again gives the same, three times.
    std::string stable_save(const Json& base) {
        const std::string first = format_json(serializer.save(registry, base));
        for (int i = 0; i < 3; ++i) {
            Registry other;
            const Result<void> r = serializer.load(Json::parse(first), other);
            REQUIRE_MESSAGE(r.ok(), r.error());
            CHECK(format_json(serializer.save(other, Json::parse(first))) == first);
            CHECK(other.size() == registry.size());
        }
        return first;
    }
};

const char* const kScene3D = R"({"version": 2, "dimension": "3d", "preload": ["pictures/extra"], "entities": [
    {"name": "lamp", "id": "lamp", "parent": "house", "components": {
        "Transform": {"position": [0.1, 2.5, -3], "rotation": [10, 20, 30]}, "Lamp": {"power": 0.7, "pictures": ["pictures/player", ""]}}},
    {"name": "house", "id": "house", "components": {"Transform": {"scale": [2, 2, 2]}}},
    {"name": "bulb", "parent": "lamp", "tags": ["small"], "components": {"Transform": {}}},
    {"name": "alone", "id": "kept"}]})";

}  // namespace

TEST_CASE_FIXTURE(Fixture, "a 3D scene with parents loads back the same") {
    load(kScene3D);
    CHECK(registry.parent(find("lamp")) == find("house"));
    CHECK(registry.parent(find("bulb")) == find("lamp"));
    CHECK(registry.entities()[0] == find("lamp"));  // still in file order
    const Json scene = Json::parse(kScene3D);
    const Json saved = Json::parse(stable_save(scene));
    CHECK(saved["version"] == 2);
    CHECK(saved["dimension"] == "3d");
    CHECK(saved["preload"] == scene["preload"]);
    REQUIRE(saved["entities"].size() == 4);
    CHECK(saved["entities"][0]["parent"] == "house");
    CHECK(saved["entities"][0]["components"]["Lamp"] == scene["entities"][0]["components"]["Lamp"]);
    CHECK(saved["entities"][0]["components"]["Transform"]["rotation"].dump() == "[10.0,20.0,30.0]");
    CHECK_FALSE(saved["entities"][2].contains("id"));
    CHECK(saved["entities"][3]["id"] == "kept");
}

TEST_CASE_FIXTURE(Fixture, "the version is 1 when nothing new is used") {
    load(R"({"version": 2, "dimension": "2d", "entities": [{"name": "a"}, {"prefab": "prefabs/enemy"}]})");
    Json saved = serializer.save(registry, Json{{"version", 2}, {"dimension", "2d"}});
    CHECK(saved["version"] == 1);
    CHECK_FALSE(saved.contains("dimension"));
    REQUIRE(registry.set_parent(registry.entities()[0], registry.entities()[1]).ok());
    saved = serializer.save(registry);
    CHECK(saved["version"] == 2);
    CHECK(saved["dimension"] == "2d");
    CHECK(saved["entities"][0]["parent"] == "enemy");
    CHECK(saved["entities"][1]["id"] == "enemy");
    stable_save(Json::object());
}

TEST_CASE_FIXTURE(Fixture, "a version 1 scene stays version 1 until something new is added") {
    const Json scene = Json::parse(R"({"version": 1, "preload": ["pictures/extra"], "entities": [
        {"name": "a", "components": {"Old": {"first": 2}}}, {"name": "b"}]})");
    REQUIRE(serializer.load(scene, registry).ok());
    CHECK(serializer.save(registry, scene) == scene);  // no new field, key or component
    const Entity a = find("a"), b = find("b");
    CHECK(serializer.make_prefab(registry, a) ==
          Json::parse(R"({"version": 1, "name": "a", "components": {"Old": {"first": 2}}})"));

    Json changed;
    SUBCASE("a new field") {
        registry.get<Old>(a).added = 6;
        changed = serializer.save(registry, scene);
        CHECK(changed["entities"][0]["components"]["Old"] == Json{{"first", 2}, {"added", 6}});
        CHECK(serializer.make_prefab(registry, a)["version"] == 2);
    }
    SUBCASE("a new component") {
        registry.add(b, New{});
        changed = serializer.save(registry, scene);
        const Json prefab = serializer.make_prefab(registry, b);
        CHECK(prefab["version"] == 2);
        CHECK_FALSE(prefab.contains("dimension"));
    }
    SUBCASE("a parent") {
        REQUIRE(registry.set_parent(b, a).ok());
        changed = serializer.save(registry, scene);
    }
    CHECK(changed["version"] == 2);
    CHECK(changed["dimension"] == "2d");
    stable_save(scene);

    // The same for a document that was changed as JSON, as the editor does.
    Json document = changed;
    document["version"] = 1;
    document.erase("dimension");
    serializer.set_version(document);
    CHECK(document == changed);
    document = scene;
    document["version"] = 2;
    document["dimension"] = "2d";
    serializer.set_version(document);
    CHECK(document == scene);
}

TEST_CASE_FIXTURE(Fixture, "a new field of a prefab instance") {
    prefab("old", R"({"version": 2, "components": {"Old": {"added": 7}}})");
    load(R"({"version": 1, "entities": [{"prefab": "prefabs/old"}]})");
    CHECK(serializer.save(registry)["version"] == 1);
    registry.get<Old>(registry.entities()[0]).added = 5;  // the default, but not what the prefab says
    const Json saved = Json::parse(stable_save(Json::object()));
    CHECK(saved["version"] == 2);
    CHECK(saved["entities"][0]["components"]["Old"] == Json{{"added", 5}});
}

TEST_CASE_FIXTURE(Fixture, "IDs for entities that got children while the program runs") {
    for (const char* name : {"Big House!", "child", "Big House!", "child"})
        registry.add(registry.create(), Name{name});
    const std::vector<Entity> e = registry.entities();
    registry.add(e[0], EntityId{"same"});
    registry.add(e[2], EntityId{"same"});  // for example a copy
    REQUIRE(registry.set_parent(e[1], e[0]).ok());
    REQUIRE(registry.set_parent(e[3], e[2]).ok());
    const Json entities = Json::parse(stable_save(Json::object()))["entities"];
    CHECK(entities[0]["id"] == "same");
    CHECK(entities[1]["parent"] == "same");
    CHECK(entities[2]["id"] == "Big_House_");
    CHECK(entities[3]["parent"] == "Big_House_");
}

TEST_CASE_FIXTURE(Fixture, "errors of the scene file") {
    CHECK(error_of(R"({"version": 3})") == "\"version\" must be 1 or 2");
    CHECK(error_of(R"({"version": 2})").starts_with("\"dimension\" is missing"));
    CHECK(error_of(R"({"version": 2, "dimension": 3})") == "dimension: expected \"2d\" or \"3d\", got number 3");
    CHECK(error_of(R"({"version": 1, "dimension": "2d"})") == "\"dimension\" needs \"version\": 2");
    CHECK(error_of(R"({"version": 1, "entities": [{"name": "a", "parent": "b"}]})") ==
          "entity 0 \"a\": \"parent\" needs \"version\": 2 of the scene");
    CHECK(error_of_2d(R"({"id": "a"}, {"id": "a"})") == "entity 1: id: \"a\" is used twice");
    CHECK(error_of_2d(R"({"id": "a/b"})").starts_with("entity 0: id: expected a name"));
    CHECK(error_of_2d(R"({"parent": 5})").starts_with("entity 0: parent: expected"));
    CHECK(error_of_2d(R"({"parent": ""})").starts_with("entity 0: parent: is empty"));
    CHECK(error_of_2d(R"({"name": "x", "parent": "none"})") ==
          "entity 0 \"x\": parent: no entity here has the id \"none\"");
    CHECK(error_of_2d(R"({"id": "a", "parent": "a"})").find("circle") != std::string::npos);
    CHECK(error_of_2d(R"({}, {"id": "a", "parent": "c"}, {"id": "b", "parent": "a"}, {"id": "c", "parent": "b"})") ==
          "entity 1: parent: \"c\" is below this entity, which makes a circle");
    CHECK(error_of_2d(R"({"overrides": {"a": {}}})") == "entity 0: overrides: works only together with \"prefab\"");
    CHECK(error_of_2d(R"({"components": {"Lamp": {}}})") ==
          "entity 0: Lamp is only for 3d scenes, and this scene is 2d");
    CHECK(error_of(R"({"version": 2, "dimension": "3d", "entities": [{"components": {"Flat": {}}}]})") ==
          "entity 0: Flat is only for 2d scenes, and this scene is 3d");
    CHECK(error_of(R"({"version": 2, "dimension": "3d", "entities": [
              {"components": {"Lamp": {"pictures": ["prefabs/enemy"]}}}]})") ==
          "entity 0: Lamp.pictures: asset \"prefabs/enemy\" is a prefab, not a picture");
}

TEST_CASE_FIXTURE(Fixture, "a prefab with several entities") {
    load(R"({"version": 1, "entities": [{"prefab": "prefabs/robot"}, {"name": "last"}]})");
    CHECK(registry.size() == 6);
    const Entity robot = find("robot"), head = find("head"), arm = find("arm"), finger = find("finger");
    CHECK(registry.parent(head) == robot);
    CHECK(registry.parent(arm) == head);
    CHECK(registry.parent(finger) == arm);
    CHECK(registry.parent(find("ring")) == finger);
    CHECK_FALSE(registry.get<Marker>(finger).on);
    CHECK(registry.get<PrefabPart>(finger).path == "arm/finger");
    CHECK(registry.has<PrefabInstance>(robot));
    CHECK_FALSE(registry.has<PrefabInstance>(arm));
    CHECK(world_transform(registry, finger).position == Vec3{0, 2, 1});
    CHECK(registry.entities().back() == find("last"));  // parts follow their instance

    // Nothing was changed, so nothing but the prefab is written.
    const Json saved = Json::parse(stable_save(Json::object()));
    CHECK(saved["version"] == 1);
    CHECK(saved["entities"][0] == Json{{"prefab", "prefabs/robot"}});
    CHECK(saved["entities"].size() == 2);
}

TEST_CASE_FIXTURE(Fixture, "changes to the parts of an instance") {
    load(R"({"version": 2, "dimension": "2d", "entities": [
        {"prefab": "prefabs/robot", "id": "r1", "overrides": {
            "head": {"components": {"Thing": {"layer": 7}}}, "arm/finger": {"name": "thumb", "components": {"Marker": null}}}},
        {"name": "hat", "parent": "r1/head"},
        {"prefab": "prefabs/robot", "overrides": {"arm": null}}]})");
    CHECK(registry.size() == 5 + 1 + 2);
    CHECK(registry.get<Thing>(find("head")).layer == 7);
    CHECK_FALSE(registry.has<Marker>(find("thumb")));
    CHECK(registry.parent(find("hat")) == find("head"));
    const Json saved = Json::parse(stable_save(Json::object()));
    CHECK(saved["entities"][0]["overrides"] == Json::parse(R"({"head": {"components": {"Thing": {"layer": 7}}},
        "arm/finger": {"name": "thumb", "components": {"Marker": null}}})"));
    CHECK(saved["entities"][1]["parent"] == "r1/head");
    CHECK(saved["entities"][2] == Json::parse(R"({"prefab": "prefabs/robot", "overrides": {"arm": null}})"));

    CHECK(error_of_2d(R"({"prefab": "prefabs/robot", "overrides": {"leg": {}}})") ==
          "entity 0 \"prefabs/robot\": overrides: the prefab has no part \"leg\" (parts: ring, head, arm, arm/finger)");
    CHECK(
        error_of_2d(R"({"prefab": "prefabs/robot", "overrides": {"head": {"components": {"Thing": {"layer": "x"}}}}})")
            .find("overrides: \"head\": Thing.layer: expected an integer") != std::string::npos);
    CHECK(error_of_2d(R"({"prefab": "prefabs/robot", "id": "r", "overrides": {"arm": null}}, {"parent": "r/arm"})")
              .find("no entity here has the id \"r/arm\"") != std::string::npos);
}

TEST_CASE_FIXTURE(Fixture, "parts that were moved or destroyed") {
    load(R"({"version": 1, "entities": [{"prefab": "prefabs/robot"}, {"name": "table"}]})");
    // The arm is on the table now. It is still an instance of its own prefab, and the ring is on its finger.
    REQUIRE(registry.set_parent(find("arm"), find("table")).ok());
    Json saved = Json::parse(stable_save(Json::object()));
    CHECK(saved["entities"][0]["overrides"] == Json{{"arm", nullptr}});
    REQUIRE(saved["entities"].size() == 4);
    const Json* arm = nullptr;
    const Json* ring = nullptr;
    for (const Json& e : saved["entities"]) {
        if (e.value("name", "") == "arm") arm = &e;
        if (e.value("name", "") == "ring") ring = &e;
    }
    REQUIRE(arm);
    REQUIRE(ring);
    CHECK((*arm)["prefab"] == "prefabs/hand");
    CHECK((*arm)["parent"] == "table");
    CHECK((*arm)["overrides"]["finger"]["components"]["Marker"]["on"] == false);
    CHECK((*ring)["parent"] == "arm/finger");

    registry.queue_destroy(find("head"));
    saved = serializer.save(registry);
    CHECK(saved["entities"][0]["overrides"] == Json{{"head", nullptr}});
    // What destroy_queued leaves out must not be asked for. The table still has the arm.
    CHECK(saved["entities"].size() == 4);
}

TEST_CASE_FIXTURE(Fixture, "a prefab with parts from a tree of entities") {
    load(R"({"version": 2, "dimension": "2d", "entities": [
        {"name": "shop", "id": "s", "components": {"Transform": {"position": [9, 9]}}},
        {"name": "Front Door", "id": "d", "parent": "s"},
        {"parent": "d"},
        {"prefab": "prefabs/robot", "parent": "d", "overrides": {"head": {"name": "boss"}}}]})");
    const Json made = serializer.make_prefab(registry, find("shop"));
    CHECK(made["version"] == 2);
    REQUIRE(made["children"].size() == 3);
    CHECK_FALSE(made.contains("id"));
    CHECK(made["children"][0] == Json::parse(R"({"id": "d", "name": "Front Door"})"));
    CHECK(made["children"][1] == Json::parse(R"({"id": "entity", "parent": "d"})"));
    CHECK(made["children"][2] == Json::parse(R"({"id": "robot", "parent": "d", "prefab": "prefabs/robot",
        "overrides": {"head": {"name": "boss"}}})"));

    prefab("shop", format_json(made));
    const Result<Entity> again = serializer.spawn_prefab(registry, AssetId("prefabs/shop"), Json::object());
    REQUIRE_MESSAGE(again.ok(), again.error());
    CHECK(serializer.make_prefab(registry, again.value()) == made);
    registry.destroy(again.value());
    CHECK(registry.size() == 8);

    // Changing an instance and making the prefab again keeps the IDs of the parts and the prefabs inside.
    load(R"({"version": 1, "entities": [{"prefab": "prefabs/robot"}]})");
    const Json robot = serializer.make_prefab(registry, find("robot"));
    REQUIRE(robot["children"].size() == 3);
    CHECK(robot["children"][0]["parent"] == "arm/finger");
    CHECK(robot["children"][1]["id"] == "head");
    CHECK(robot["children"][2]["prefab"] == "prefabs/hand");
    CHECK(robot["children"][2]["overrides"] == Json::parse(R"({"finger": {"components": {"Marker": {"on": false}}}})"));
}

TEST_CASE_FIXTURE(Fixture, "errors in a prefab with parts") {
    const auto error = [&](const char* text) {
        prefab("robot", text);
        return error_of(R"({"version": 1, "entities": [{"prefab": "prefabs/robot"}]})");
    };
    const std::string place = "entity 0 \"prefabs/robot\": prefab \"prefabs/robot\": ";
    CHECK(error(R"({"version": 1, "children": []})") == place + "\"children\" needs \"version\": 2");
    CHECK(error(R"({"version": 2, "children": {}})") == place + "children: expected a list");
    CHECK(error(R"({"version": 2, "children": [{"name": "a"}]})")
              .starts_with(place + "children: entity 0 \"a\": needs an \"id\""));
    CHECK(error(R"({"version": 2, "children": [5]})").starts_with(place + "children: entity 0: expected an object"));
    CHECK(error(R"({"version": 2, "children": [{"id": "a", "parent": "b"}, {"id": "b", "parent": "a"}]})")
              .find("circle") != std::string::npos);
    CHECK(error(R"({"version": 2, "children": [{"id": "a", "prefab": "prefabs/robot"}]})").find("contains itself") !=
          std::string::npos);
    CHECK(error(R"({"version": 2, "children": [{"id": "a", "components": {"Lamp": {}}}]})") ==
          "entity 0 \"prefabs/robot\": part \"a\": Lamp is only for 3d scenes, and this scene is 2d");
}

TEST_CASE_FIXTURE(Fixture, "creating below an entity of the running scene") {
    load(R"({"version": 2, "dimension": "2d", "entities": [{"id": "base"}, {"prefab": "prefabs/robot", "id": "r"}]})");
    const Result<Entity> a = serializer.create_entity(registry, Json::parse(R"({"name": "x", "parent": "base"})"));
    REQUIRE(a.ok());
    CHECK(registry.parent(a.value()) == registry.entities()[0]);
    const Result<Entity> b =
        serializer.spawn_prefab(registry, AssetId("prefabs/enemy"), Json{{"parent", "r/arm/finger"}});
    REQUIRE(b.ok());
    CHECK(registry.parent(b.value()) == find("finger"));
    const std::size_t size = registry.size();
    CHECK(serializer.create_entity(registry, Json{{"parent", "none"}}).error() ==
          "parent: no entity has the id \"none\"");
    CHECK_FALSE(serializer.create_entity(registry, Json{{"parent", 5}}).ok());
    CHECK_FALSE(serializer.create_entity(registry, Json{{"id", "?"}}).ok());
    CHECK_FALSE(serializer.create_entity(registry, Json{{"components", {{"Lamp", Json::object()}}}}).ok());
    CHECK(registry.size() == size);
    serializer.set_dimension(Dimension::Three);
    CHECK(serializer.create_entity(registry, Json{{"components", {{"Lamp", Json::object()}}}}).ok());
}

TEST_CASE_FIXTURE(Fixture, "collecting assets of parts, changes and lists") {
    prefab("sign", R"({"version": 2, "children": [
        {"id": "a", "components": {"Thing": {"picture": "pictures/player"}}}, {"id": "b", "prefab": "prefabs/enemy"}]})");
    const Json scene = Json::parse(R"({"version": 2, "dimension": "3d", "entities": [
        {"prefab": "prefabs/sign", "overrides": {"a": {"components": {"Thing": {"picture": "pictures/unused"}}}}},
        {"components": {"Lamp": {"pictures": ["", "pictures/extra"]}}}]})");
    CHECK(serializer.collect_assets(scene) == std::vector{AssetId("prefabs/sign"), AssetId("pictures/unused"),
                                                          AssetId("pictures/extra"), AssetId("pictures/player"),
                                                          AssetId("prefabs/enemy"), AssetId("pictures/enemy")});
}

TEST_CASE_FIXTURE(Fixture, "the scene manager knows the dimension and can refuse it") {
    SceneManager scenes(assets, components, events);
    CHECK(scenes.dimension() == Dimension::Two);
    REQUIRE(scenes.load_document(Json::parse(kScene3D)).ok());
    CHECK(scenes.dimension() == Dimension::Three);
    CHECK(scenes.serializer().create_entity(scenes.registry(), Json{{"components", {{"Lamp", Json::object()}}}}).ok());
    CHECK(scenes.save_document()["dimension"] == "3d");
    REQUIRE(scenes.load_now(AssetId("scenes/level1")).ok());
    CHECK(scenes.dimension() == Dimension::Two);

    scenes.set_dimension_check([](Dimension d) -> Result<void> {
        if (d == Dimension::Three) return Error{"no 3D here"};
        return {};
    });
    CHECK(scenes.load_document(Json::parse(kScene3D)).error() == "scene: no 3D here");
    CHECK(scenes.current() == AssetId("scenes/level1"));
    CHECK(scenes.registry().size() == 2);
    REQUIRE(scenes.load_now(AssetId("scenes/level2")).ok());
}

#include "maze/scene/scene_manager.hpp"

#include <chrono>
#include <thread>

#include "fixture.hpp"

using namespace maze;
using namespace test;

namespace {

struct Fixture : SceneFixture {
    SceneManager scenes{assets, components, events};
    std::vector<std::string> log_of_events;
    Subscription on_unloading = events.subscribe<SceneUnloading>([this](const SceneUnloading& e) {
        log_of_events.push_back("unloading " + e.id.str() + " " + std::to_string(scenes.registry().size()));
    });
    Subscription on_loaded = events.subscribe<SceneLoaded>([this](const SceneLoaded& e) {
        log_of_events.push_back("loaded " + e.id.str() + " " + std::to_string(scenes.registry().size()));
    });

    // Runs frames until the request is finished; true if the scene was switched.
    bool finish_request() {
        for (int i = 0; i < 1000 && scenes.loading(); ++i) {
            assets.update();
            if (scenes.update()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }
};

}  // namespace

TEST_CASE_FIXTURE(Fixture, "a requested scene replaces the current one when its assets are ready") {
    REQUIRE(scenes.load_now(AssetId("scenes/level2")).ok());
    CHECK(scenes.current() == AssetId("scenes/level2"));
    const Registry* registry = &scenes.registry();
    const Entity boss = find_by_name(scenes.registry(), "boss");
    REQUIRE(boss);

    scenes.request(AssetId("scenes/level1"));
    CHECK(scenes.loading());
    CHECK_FALSE(scenes.update());  // the old scene goes on
    CHECK(scenes.registry().valid(boss));
    CHECK(scenes.current() == AssetId("scenes/level2"));

    REQUIRE(finish_request());
    CHECK_FALSE(scenes.loading());
    CHECK(scenes.current() == AssetId("scenes/level1"));
    CHECK(&scenes.registry() == registry);
    CHECK_FALSE(scenes.registry().valid(boss));
    CHECK(scenes.registry().size() == 2);
    CHECK(pictures_loaded == 3);  // all ready at the moment of the switch
    CHECK(log_of_events ==
          std::vector<std::string>{"loaded scenes/level2 1", "unloading scenes/level2 1", "loaded scenes/level1 2"});
}

TEST_CASE_FIXTURE(Fixture, "assets of the old scene are dropped, shared ones are kept") {
    REQUIRE(scenes.load_now(AssetId("scenes/level1")).ok());
    CHECK(pictures_loaded == 3);
    REQUIRE(scenes.load_now(AssetId("scenes/level1")).ok());
    CHECK(pictures_loaded == 3);
    REQUIRE(scenes.load_now(AssetId("scenes/level2")).ok());
    REQUIRE(scenes.load_now(AssetId("scenes/level1")).ok());
    CHECK(pictures_loaded == 6);
}

TEST_CASE_FIXTURE(Fixture, "a scene that cannot be loaded leaves the current one") {
    REQUIRE(scenes.load_now(AssetId("scenes/level2")).ok());
    for (const char* bad : {"scenes/broken", "scenes/syntax", "scenes/unknown", "pictures/enemy"}) {
        CAPTURE(bad);
        scenes.request(AssetId(bad));
        CHECK_FALSE(finish_request());
        CHECK_FALSE(scenes.loading());
        CHECK_FALSE(scenes.load_now(AssetId(bad)).ok());
        CHECK(scenes.current() == AssetId("scenes/level2"));
        CHECK(find_by_name(scenes.registry(), "boss"));
    }
    CHECK(scenes.load_now(AssetId("scenes/broken")).error() ==
          "scene \"scenes/broken\": entity 0 \"x\": Thing.layer: expected an integer, got string \"top\"");
    scenes.request({});
    CHECK_FALSE(scenes.loading());
}

TEST_CASE_FIXTURE(Fixture, "the last request wins") {
    scenes.request(AssetId("scenes/level1"));
    scenes.request(AssetId("scenes/level2"));
    REQUIRE(finish_request());
    CHECK(scenes.current() == AssetId("scenes/level2"));
}

TEST_CASE_FIXTURE(Fixture, "a scene may be requested when another was just loaded") {
    const Subscription next = events.subscribe<SceneLoaded>([this](const SceneLoaded& e) {
        if (e.id == AssetId("scenes/level2")) scenes.request(AssetId("scenes/level1"));
    });
    scenes.request(AssetId("scenes/level2"));
    REQUIRE(finish_request());
    CHECK(scenes.loading());
    REQUIRE(finish_request());
    CHECK(scenes.current() == AssetId("scenes/level1"));
}

TEST_CASE_FIXTURE(Fixture, "saving the current scene keeps its preload list") {
    REQUIRE(scenes.load_now(AssetId("scenes/level1")).ok());
    const Json saved = scenes.save_document();
    CHECK(saved["preload"] == Json::array({"pictures/extra"}));
    CHECK(saved["entities"][1]["prefab"] == "prefabs/enemy");

    dir.write("level1.json", format_json(saved));
    assets.reload(AssetId("scenes/level1"));
    assets.wait_all();
    REQUIRE(scenes.load_now(AssetId("scenes/level1")).ok());
    CHECK(format_json(scenes.save_document()) == dir.read("level1.json"));
}

TEST_CASE_FIXTURE(Fixture, "documents and clear") {
    REQUIRE(scenes.load_document(Json::parse(R"({"version": 1, "entities": [{"name": "a"}]})")).ok());
    CHECK(scenes.current().empty());
    CHECK(scenes.registry().size() == 1);
    CHECK_FALSE(scenes.load_document(Json::parse(R"({"version": 1, "entities": [5]})")).ok());
    CHECK(scenes.registry().size() == 1);
    scenes.request(AssetId("scenes/level1"));
    scenes.clear();
    CHECK(scenes.registry().size() == 0);
    CHECK_FALSE(scenes.loading());
    CHECK(scenes.save_document() == Json::parse(R"({"version": 1, "entities": []})"));
    CHECK(log_of_events.back() == "unloading  1");
}

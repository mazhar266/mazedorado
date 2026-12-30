// Components with lists of objects, in scenes and prefabs.
#include "fixture.hpp"

using namespace maze;
using namespace test;

namespace {

struct Chain {
    struct Link {
        std::string node;
        float weight = 1.0f;
        std::vector<std::string> names;
        bool operator==(const Link&) const = default;
    };
    std::vector<Link> links;
    float stiffness = 0.5f;
};

struct Fixture : SceneFixture {
    SceneSerializer serializer{components, assets};
    Registry registry;

    Fixture() {
        components.add<Chain>("Chain")
            .list_field("links", &Chain::links,
                        [](ComponentBuilder<Chain::Link>& link) {
                            link.field("node", &Chain::Link::node)
                                .field("weight", &Chain::Link::weight, {.min = 0, .max = 1})
                                .field("names", &Chain::Link::names);
                        })
            .field("stiffness", &Chain::stiffness);
        dir.write("chain.json", R"({"version": 1, "name": "chain", "components": {"Transform": {},
            "Chain": {"links": [{"node": "a"}, {"node": "b"}]}}})");
        dir.write("chains.json", R"({"version": 1, "assets": [
            {"id": "prefabs/chain", "type": "prefab", "path": "chain.json"}]})");
        const Result<void> opened = assets.open_manifest(dir.path(), "chains.json");
        REQUIRE_MESSAGE(opened.ok(), opened.error());
    }
    std::string error_of(const char* entity) {
        const Json scene = {{"version", 1}, {"entities", Json::array({Json::parse(entity)})}};
        const Result<void> loaded = serializer.load(scene, registry);
        CHECK(serializer.validate(scene).ok() == loaded.ok());
        if (!loaded) CHECK(registry.size() == 0);  // nothing is made on error
        registry.clear();
        return loaded.ok() ? std::string() : loaded.error();
    }
};

}  // namespace

TEST_CASE_FIXTURE(Fixture,
                  "lists of objects are loaded, and saved with their first field and what is not the default") {
    const Json scene = Json::parse(R"({"version": 1, "entities": [
        {"components": {"Chain": {"links": [{"node": "a", "weight": 0.25}, {"node": "", "names": ["x", "y"]}], "stiffness": 1.0}}},
        {"components": {"Chain": {}}}]})");
    REQUIRE(serializer.load(scene, registry).ok());
    const Entity e = registry.view<Chain>().first();
    REQUIRE(registry.get<Chain>(e).links.size() == 2);
    CHECK(registry.get<Chain>(e).links[0] == Chain::Link{"a", 0.25f, {}});
    CHECK(registry.get<Chain>(e).links[1] == Chain::Link{"", 1.0f, {"x", "y"}});

    const Json saved = serializer.save(registry, scene);
    CHECK(saved["entities"][0]["components"]["Chain"]["links"] == scene["entities"][0]["components"]["Chain"]["links"]);
    registry.clear();
    REQUIRE(serializer.load(saved, registry).ok());
    CHECK(serializer.save(registry, saved) == saved);
}

TEST_CASE_FIXTURE(Fixture, "a list of an instance takes the place of the list of its prefab") {
    const Json scene = Json::parse(R"({"version": 1, "entities": [{"prefab": "prefabs/chain"},
        {"prefab": "prefabs/chain", "components": {"Chain": {"links": [{"node": "c", "weight": 0.5}]}}}]})");
    REQUIRE(serializer.load(scene, registry).ok());
    CHECK(serializer.save(registry, scene)["entities"] == scene["entities"]);
}

TEST_CASE_FIXTURE(Fixture, "errors in a list name the component, the number and the field") {
    const std::string unknown = error_of(R"({"components": {"Chain": {"links": [{"node": "a"}, {"weigth": 1}]}}})");
    CHECK(unknown.find("Chain.links[1]: unknown field \"weigth\" (fields: node, weight, names)") != std::string::npos);
    CHECK(error_of(R"({"components": {"Chain": {"links": [{"weight": 2}]}}})").find("Chain.links[0].weight") !=
          std::string::npos);
    CHECK(error_of(R"({"components": {"Chain": {"links": {"node": "a"}}}})").find("Chain.links: expected a list") !=
          std::string::npos);
}

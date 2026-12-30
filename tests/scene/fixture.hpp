#pragma once
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "../support/temp_dir.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/components.hpp"
#include "maze/scene/scene.hpp"

namespace test {

enum class Kind { Small, Large };

// A component with everything the scene format has to handle.
struct Thing {
    maze::AssetId picture;
    int layer = 0;
    float speed = 1.0f;
    Kind kind = Kind::Small;
    std::vector<std::string> names;
    maze::Json properties = maze::Json::object();
};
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
struct Marker {
    bool on = true;
};
struct Picture {};

struct SceneFixture {
    TempDir dir;
    maze::JobSystem jobs{2};
    maze::EventBus events;
    maze::AssetManager assets{jobs, events};
    maze::ComponentRegistry components;
    int pictures_loaded = 0;

    SceneFixture() {
        using namespace maze;
        REQUIRE(log::configure({.console = false}).ok());
        register_scene_assets(assets);
        assets.register_type<Picture>("picture", [this](const AssetSource&) -> Result<AssetFinish<Picture>> {
            return AssetFinish<Picture>([this]() -> Result<std::shared_ptr<const Picture>> {
                ++pictures_loaded;
                return std::make_shared<const Picture>();
            });
        });
        register_ecs_components(components);
        components.add<Thing>("Thing")
            .field("picture", &Thing::picture, {.asset_type = "picture"})
            .field("layer", &Thing::layer, {.min = -100, .max = 100})
            .field("speed", &Thing::speed)
            .enum_field("kind", &Thing::kind, {{"small", Kind::Small}, {"large", Kind::Large}})
            .field("names", &Thing::names)
            .field("properties", &Thing::properties);
        components.add<Chain>("Chain")
            .list_field("links", &Chain::links,
                        [](ComponentBuilder<Chain::Link>& link) {
                            link.field("node", &Chain::Link::node)
                                .field("weight", &Chain::Link::weight, {.min = 0, .max = 1})
                                .field("names", &Chain::Link::names);
                        })
            .field("stiffness", &Chain::stiffness);
        components.add<Marker>("Marker").field("on", &Marker::on);

        dir.write("p.png", "x");
        dir.write("enemy.json", R"({"version": 1, "name": "enemy", "tags": ["bad"], "components": {
            "Transform": {"position": [1, 2, 5]},
            "Thing": {"picture": "pictures/enemy", "layer": 3, "speed": 0.1, "names": ["a", "b"],
                      "properties": {"health": 100, "drops": {"coin": 1}}},
            "Marker": {}}})");
        dir.write("chain.json", R"({"version": 1, "name": "chain", "components": {"Transform": {},
            "Chain": {"links": [{"node": "a"}, {"node": "b"}]}}})");
        dir.write("level1.json", R"({"version": 1, "preload": ["pictures/extra"], "entities": [
            {"name": "player", "components": {"Transform": {"position": [10, 20]}, "Thing": {"picture": "pictures/player"}}},
            {"prefab": "prefabs/enemy", "components": {"Transform": {"position": [50, 60]}}}]})");
        dir.write("level2.json", R"({"version": 1, "entities": [{"name": "boss"}]})");
        dir.write("broken.json",
                  R"({"version": 1, "entities": [{"name": "x", "components": {"Thing": {"layer": "top"}}}]})");
        dir.write("syntax.json", "{");
        dir.write("assets.json", R"({"version": 1, "assets": [
            {"id": "pictures/enemy", "type": "picture", "path": "p.png"},
            {"id": "pictures/player", "type": "picture", "path": "p.png"},
            {"id": "pictures/extra", "type": "picture", "path": "p.png"},
            {"id": "pictures/unused", "type": "picture", "path": "p.png"},
            {"id": "prefabs/enemy", "type": "prefab", "path": "enemy.json"},
            {"id": "prefabs/chain", "type": "prefab", "path": "chain.json"},
            {"id": "scenes/level1", "type": "scene", "path": "level1.json"},
            {"id": "scenes/level2", "type": "scene", "path": "level2.json"},
            {"id": "scenes/broken", "type": "scene", "path": "broken.json"},
            {"id": "scenes/syntax", "type": "scene", "path": "syntax.json"}]})");
        const Result<void> opened = assets.open_manifest(dir.path(), "assets.json");
        REQUIRE_MESSAGE(opened.ok(), opened.error());
    }
    ~SceneFixture() { (void)maze::log::configure({}); }
};

}  // namespace test

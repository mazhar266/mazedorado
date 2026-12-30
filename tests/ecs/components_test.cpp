#include <doctest/doctest.h>

#include "maze/core/log.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"

using namespace maze;

namespace {

enum class Mode { Slow, Fast };

struct Everything {
    bool flag = true;
    int count = 3;
    float ratio = 0.1f;
    std::string text = "hi";
    Vec2 size{1, 2};
    Vec3 place{1, 2, 3};
    Rect area{1, 2, 3, 4};
    Color color{10, 20, 30, 40};
    AssetId asset;
    Mode mode = Mode::Slow;
    std::vector<std::string> names;
    Json data = Json::object();
    int not_registered = 0;
};

void register_everything(ComponentRegistry& components) {
    components.add<Everything>("Everything")
        .field("flag", &Everything::flag)
        .field("count", &Everything::count, {.min = 0, .max = 10})
        .field("ratio", &Everything::ratio, {.min = 0})
        .field("text", &Everything::text)
        .field("size", &Everything::size)
        .field("place", &Everything::place)
        .field("area", &Everything::area)
        .field("color", &Everything::color)
        .field("asset", &Everything::asset, {.asset_type = "texture"})
        .enum_field("mode", &Everything::mode, {{"slow", Mode::Slow}, {"fast", Mode::Fast}})
        .field("names", &Everything::names)
        .field("data", &Everything::data);
}

struct Fixture {
    ComponentRegistry components;
    Registry registry;
    Entity entity = registry.create();
    Fixture() { register_everything(components); }
    const ComponentInfo& info() { return *components.find("Everything"); }
    std::string error_of(const char* json) {
        const Result<void> r = components.apply(registry, entity, info(), Json::parse(json));
        return r ? "" : r.error();
    }
};

}  // namespace

TEST_CASE_FIXTURE(Fixture, "every field type survives a round trip") {
    const Json values = Json::parse(R"({
        "flag": false, "count": 7, "ratio": 0.3, "text": "a \"b\"", "size": [0.1, 5], "place": [1, 2, 0.7],
        "area": [0, 0, 10, 20], "color": [1, 2, 3, 4], "asset": "textures/x", "mode": "fast",
        "names": ["a", "b"], "data": {"speed": 5, "nested": {"list": [1, 2]}}})");
    REQUIRE(components.apply(registry, entity, info(), values).ok());
    CHECK(components.save(registry, entity, info()) == values);
    const Entity other = registry.create();
    REQUIRE(components.apply(registry, other, info(), components.save(registry, entity, info())).ok());
    CHECK(components.save(registry, other, info()) == values);
    CHECK(registry.get<Everything>(other).mode == Mode::Fast);
}

TEST_CASE("asset fields give their IDs without JSON") {
    struct Look {
        AssetId model{"models/a"};
        std::vector<AssetId> materials{AssetId("materials/a"), AssetId(), AssetId("materials/b")};
        std::string text = "models/a";
    };
    ComponentRegistry components;
    components.add<Look>("Look")
        .field("model", &Look::model, {.asset_type = "model"})
        .field("materials", &Look::materials, {.asset_type = "material"})
        .field("text", &Look::text);
    const ComponentInfo& look = *components.find("Look");
    const Look value;
    for (const char* name : {"model", "materials"}) {
        CAPTURE(name);
        const FieldInfo& field = *look.find_field(name);
        REQUIRE(field.asset_ids);
        std::vector<std::string> ids;
        for (const AssetId id : field.asset_ids(&value))
            ids.push_back(id.str());
        const Json json = field.get(&value);
        CHECK(ids == (json.is_array() ? json.get<std::vector<std::string>>() : std::vector{json.get<std::string>()}));
    }
    CHECK_FALSE(look.find_field("text")->asset_ids);
}

TEST_CASE_FIXTURE(Fixture, "a field that is newer than its component is saved only when it is used") {
    struct Old {
        int first = 1, added = 5;
    };
    components.add<Old>("Old").field("first", &Old::first).field("added", &Old::added, {.since = 2});
    const ComponentInfo& old = *components.find("Old");
    REQUIRE(components.apply(registry, entity, old, Json::object()).ok());
    CHECK(components.save(registry, entity, old) == Json{{"first", 1}});
    REQUIRE(components.apply(registry, entity, old, {{"added", 6}}).ok());
    CHECK(components.save(registry, entity, old) == Json{{"first", 1}, {"added", 6}});
}

TEST_CASE_FIXTURE(Fixture, "a list of objects") {
    struct Part {
        std::string name;
        float weight = 1;
        std::vector<std::string> tags;
        AssetId model;
    };
    struct Item {
        std::string name;
        std::vector<Part> parts;
    };
    struct Bag {
        std::vector<Item> items;
    };
    components.add<Bag>("Bag").list_field("items", &Bag::items, [](ComponentBuilder<Item>& item) {
        item.field("name", &Item::name).list_field("parts", &Item::parts, [](ComponentBuilder<Part>& part) {
            part.field("name", &Part::name)
                .field("weight", &Part::weight, {.min = 0})
                .field("tags", &Part::tags)
                .field("model", &Part::model, {.asset_type = "model"});  // refused, with an error in the log
        });
    });
    const ComponentInfo& bag = *components.find("Bag");
    const FieldInfo& field = *bag.find_field("items");
    CHECK(field.type == FieldType::Json);
    CHECK_FALSE(field.asset_ids);
    const Json items = Json::parse(R"([{"name": "a", "parts": [{"name": "x", "weight": 0.5}, {"name": ""}]},
                                       {"name": "b"}])");
    REQUIRE(components.apply(registry, entity, bag, {{"items", items}}).ok());
    CHECK(registry.get<Bag>(entity).items[0].parts[0].weight == 0.5f);
    CHECK(registry.get<Bag>(entity).items[0].parts[1].weight == 1);
    CHECK(components.save(registry, entity, bag) == Json{{"items", items}});

    const auto error = [&](const Json& value) {
        const Result<void> r = components.apply(registry, entity, bag, {{"items", value}});
        return r ? std::string() : r.error();
    };
    CHECK(error(5) == "Bag.items: expected a list of objects, got number 5");
    CHECK(error(Json::parse("[5]")) == "Bag.items[0]: expected an object, got number 5");
    CHECK(error(Json::parse(R"([{}, {"nam": 5}])")) ==
          "Bag.items[1]: unknown field \"nam\" (fields: name, parts)");
    CHECK(error(Json::parse(R"([{"parts": [{"weight": -1}]}])")) ==
          "Bag.items[0].parts[0].weight: must be at least 0, got -1");
    CHECK(error(Json::parse(R"([{"parts": [{"name": "x"}, {"model": "a"}]}])")) ==
          "Bag.items[0].parts[1]: unknown field \"model\" (fields: name, weight, tags)");
    CHECK(error(Json::array_t(kMaxListItems + 1, Json::object())) ==
          "Bag.items: has 257 entries, but at most 256 are allowed");
    CHECK(registry.get<Bag>(entity).items.size() == 2);  // an error changes nothing
    CHECK(error(Json::array_t(kMaxListItems, Json::object())).empty());
    CHECK(error(Json::object()).empty());  // an empty Lua table
    CHECK(registry.get<Bag>(entity).items.empty());
    CHECK(components.save(registry, entity, bag).empty());
}

TEST_CASE_FIXTURE(Fixture, "missing fields have defaults, and later keep their value") {
    REQUIRE(components.apply(registry, entity, info(), Json::object()).ok());
    CHECK(registry.get<Everything>(entity).count == 3);
    CHECK(components.save(registry, entity, info())["ratio"].dump() == "0.1");
    registry.get<Everything>(entity).not_registered = 9;
    REQUIRE(components.apply(registry, entity, info(), {{"text", "new"}}).ok());
    CHECK(registry.get<Everything>(entity).text == "new");
    CHECK(registry.get<Everything>(entity).count == 3);
    CHECK(registry.get<Everything>(entity).not_registered == 9);
}

TEST_CASE_FIXTURE(Fixture, "an error changes nothing and names component, field and problem") {
    REQUIRE(components.apply(registry, entity, info(), {{"count", 5}}).ok());
    CHECK(error_of(R"({"count": 6, "text": 5})") == "Everything.text: expected a string, got number 5");
    CHECK(registry.get<Everything>(entity).count == 5);
    CHECK(error_of(R"({"mode": "medium"})") == "Everything.mode: \"medium\" is not one of \"slow\", \"fast\"");
    CHECK(error_of(R"({"count": 11})") == "Everything.count: must be at most 10, got 11");
    CHECK(error_of(R"({"count": -1})") == "Everything.count: must be at least 0, got -1");
    CHECK(error_of(R"({"count": 1.5})").starts_with("Everything.count: expected an integer"));
    CHECK(error_of(R"({"count": 1e20})").starts_with("Everything.count: expected an integer"));
    CHECK(error_of(R"({"speed": 1})").starts_with("Everything: unknown field \"speed\""));
    CHECK(error_of("5").starts_with("Everything: expected an object"));
    for (const char* bad :
         {R"({"flag": 1})", R"({"ratio": "x"})", R"({"ratio": 1e60})", R"({"size": [1]})", R"({"size": 5})",
          R"({"place": [1, 2, 3, 4]})", R"({"area": [1, 2, 3]})", R"({"color": [1, 2, 300]})", R"({"asset": "Bad ID"})",
          R"({"names": [1]})", R"({"names": "a"})", R"({"data": 5})", R"({"data": [1]})", R"({"text": null})"}) {
        CAPTURE(bad);
        CHECK(error_of(bad).starts_with("Everything."));
    }
    // A new component is not added by a failed call.
    const Entity other = registry.create();
    CHECK_FALSE(components.apply(registry, other, info(), {{"count", "x"}}).ok());
    CHECK_FALSE(registry.has<Everything>(other));
    CHECK_FALSE(components.apply(registry, kNullEntity, info(), Json::object()).ok());
}

TEST_CASE_FIXTURE(Fixture, "forms that come from Lua are accepted") {
    CHECK(error_of(R"({"count": 4.0, "names": {}, "data": []})").empty());
    CHECK(registry.get<Everything>(entity).count == 4);
    CHECK(registry.get<Everything>(entity).data.is_object());
    CHECK(error_of("[]").empty());
    CHECK(error_of(R"({"place": 90})").empty());
    CHECK(registry.get<Everything>(entity).place == Vec3{1, 2, 90});
    CHECK(error_of(R"({"place": [7, 8]})").empty());
    CHECK(registry.get<Everything>(entity).place == Vec3{7, 8, 90});
}

TEST_CASE_FIXTURE(Fixture, "component info") {
    register_ecs_components(components);
    REQUIRE(components.all().size() == 2);
    CHECK(components.all()[0]->name == "Everything");
    CHECK(components.find("Transform") == components.all()[1]);
    CHECK(components.find("Nothing") == nullptr);
    CHECK(info().find_field("asset")->options.asset_type == "texture");
    CHECK(info().find_field("nothing") == nullptr);
    CHECK(info().type == typeid(Everything));
    CHECK_FALSE(info().has(registry, entity));
    CHECK(info().data(registry, entity) == nullptr);
    info().add_default(registry, entity);
    CHECK(info().has(registry, entity));
    CHECK(info().const_data(registry, entity) == &registry.get<Everything>(entity));
    info().remove(registry, entity);
    CHECK_FALSE(registry.has<Everything>(entity));
}

TEST_CASE_FIXTURE(Fixture, "a name can be registered only once") {
    REQUIRE(log::configure({.console = false}).ok());
    components.add<Name>("Everything").field("value", &Name::value);
    CHECK(components.all().size() == 1);
    CHECK(info().type == typeid(Everything));
    REQUIRE(log::configure({}).ok());
}

TEST_CASE("find by name and tag") {
    Registry r;
    const Entity a = r.create(), b = r.create(), c = r.create();
    r.add(c, Name{"enemy"});
    r.add(b, Name{"enemy"});
    r.add(c, Tags{{"red", "big"}});
    r.add(a, Tags{{"red"}});
    CHECK(find_by_name(r, "enemy") == b);
    CHECK(find_by_name(r, "nobody") == kNullEntity);
    CHECK(find_by_tag(r, "red") == std::vector{a, c});
    CHECK(has_tag(r, c, "big"));
    CHECK_FALSE(has_tag(r, b, "big"));
    r.queue_destroy(b);
    r.queue_destroy(a);
    CHECK(find_by_name(r, "enemy") == c);
    CHECK(find_by_tag(r, "red") == std::vector{c});
}

TEST_CASE("interpolation between steps") {
    Registry r;
    const Entity e = r.create();
    CHECK(interpolated_transform(r, e, 0.5f) == Transform{});
    r.add(e, Transform{{10, 0, 0}, {0, 0, 350}, {1, 1, 1}});
    CHECK(interpolated_transform(r, e, 0.5f).position.x == 10);  // made in this step
    store_previous_transforms(r);
    r.get<Transform>(e) = Transform{{20, 0, 0}, {0, 0, 10}, {3, 1, 1}};
    const Transform half = interpolated_transform(r, e, 0.5f);
    CHECK(half.position.x == 15);
    CHECK(half.rotation.z == doctest::Approx(360));
    CHECK(half.scale.x == 2);
    CHECK(interpolated_transform(r, e, 1.0f).position.x == 20);
    teleport(r, e, {100, 0, 0});
    CHECK(interpolated_transform(r, e, 0.0f).position.x == 100);
    CHECK(interpolated_transform(r, e, 1.0f).position.x == 100);
}

#include "test_support.hpp"

using namespace maze;
using namespace maze::editor;

TEST_CASE("a loaded document is clean and matches the registry") {
    World w;
    CHECK(w.names() == "a,b,crate");
    CHECK_FALSE(w.doc().dirty());
    CHECK_FALSE(w.doc().can_undo());
    CHECK(w.doc().preload() == std::vector<std::string>{"prefabs/crate"});
    w.check_in_sync();
}

TEST_CASE("an invalid scene is refused and the old one stays") {
    World w;
    CHECK_FALSE(w.doc().load(Json::parse(R"({"version": 1, "entities": [{"components": {"Nothing": {}}}]})"), {}).ok());
    CHECK(w.names() == "a,b,crate");
    CHECK(w.doc().id() == AssetId("scenes/test"));
    w.check_in_sync();
}

TEST_CASE("create, undo and redo") {
    World w;
    Result<EntityKey> created = w.doc().create({{"name", "a"}, {"components", {{"Transform", Json::object()}}}});
    REQUIRE_OK(created);
    CHECK(w.names() == "a,b,crate,a 2");  // names stay unique
    CHECK(w.doc().primary() == created.value());
    CHECK(w.doc().dirty());
    w.check_in_sync();

    REQUIRE_OK(w.doc().undo());
    CHECK(w.names() == "a,b,crate");
    CHECK_FALSE(w.doc().dirty());
    CHECK(w.doc().selection().empty());
    w.check_in_sync();

    REQUIRE_OK(w.doc().redo());
    CHECK(w.names() == "a,b,crate,a 2");
    CHECK(w.doc().primary() == created.value());
    w.check_in_sync();
}

TEST_CASE("an invalid entity changes nothing") {
    World w;
    CHECK_FALSE(w.doc().create({{"components", {{"Collider", {{"size", "big"}}}}}}).ok());
    CHECK_FALSE(w.doc().set_field({w.key(1)}, "Collider", "friction", "slippery").ok());
    CHECK(w.names() == "a,b,crate");
    CHECK_FALSE(w.doc().dirty());
    CHECK(w.get<Collider>(w.key(1)).friction == doctest::Approx(0.3f));
    w.check_in_sync();
}

TEST_CASE("deleting keeps the order after undo") {
    World w;
    REQUIRE_OK(w.doc().remove({w.key(0), w.key(2)}));
    CHECK(w.names() == "b");
    w.check_in_sync();
    REQUIRE_OK(w.doc().undo());
    CHECK(w.names() == "a,b,crate");
    w.check_in_sync();
}

TEST_CASE("duplicate moves the copies and selects them") {
    World w;
    REQUIRE_OK(w.doc().duplicate({w.key(1), w.key(0)}, {5.0f, 6.0f}));
    CHECK(w.names() == "a,b,crate,a 2,b 2");
    CHECK(w.doc().position(w.key(3)) == Vec2{15.0f, 26.0f});
    CHECK(w.get<Transform>(w.key(4)).position == Vec3{35.0f, 46.0f, 5.0f});
    CHECK(w.doc().selection() == std::vector<EntityKey>{w.key(3), w.key(4)});
    REQUIRE_OK(w.doc().duplicate({w.key(3)}, {}));
    CHECK(w.names() == "a,b,crate,a 2,b 2,a 3");
}

TEST_CASE("dragging is one undo step and keeps z") {
    World w;
    const EntityKey b = w.key(1);
    for (float x = 1.0f; x <= 10.0f; ++x)
        REQUIRE_OK(w.doc().set_positions({{b, {30.0f + x, 40.0f}}}, "drag"));
    CHECK(w.get<Transform>(b).position == Vec3{40.0f, 40.0f, 5.0f});
    w.doc().end_merge();
    REQUIRE_OK(w.doc().set_positions({{b, {100.0f, 100.0f}}}, "drag"));
    REQUIRE_OK(w.doc().undo());
    CHECK(w.doc().position(b) == Vec2{40.0f, 40.0f});
    REQUIRE_OK(w.doc().undo());
    CHECK(w.doc().position(b) == Vec2{30.0f, 40.0f});
    CHECK_FALSE(w.doc().can_undo());
    CHECK_FALSE(w.doc().dirty());
}

TEST_CASE("fields of several entities") {
    World w;
    REQUIRE_OK(w.doc().add_component({w.key(0)}, "Collider"));
    REQUIRE_OK(w.doc().set_element({w.key(0), w.key(2)}, "Collider", "size", 0, 99.0f));
    CHECK(w.get<Collider>(w.key(0)).size == Vec2{99.0f, 32.0f});
    CHECK(w.get<Collider>(w.key(2)).size == Vec2{99.0f, 10.0f});
    REQUIRE_OK(w.doc().reset_field({w.key(0)}, "Collider", "size"));
    CHECK(w.get<Collider>(w.key(0)).size == Vec2{32.0f, 32.0f});
    REQUIRE_OK(w.doc().remove_component({w.key(0)}, "Collider"));
    CHECK_FALSE(w.doc().has_component(w.key(0), "Collider"));
    CHECK_FALSE(w.doc().add_component({w.key(0)}, "Unknown").ok());
}

TEST_CASE("prefab instances store only what differs") {
    World w;
    const EntityKey crate = w.key(2);
    CHECK(w.doc().prefab(crate) == AssetId("prefabs/crate"));
    CHECK_FALSE(w.doc().overrides(crate, "Collider", "friction"));
    REQUIRE_OK(w.doc().set_field({crate}, "Collider", "friction", 0.9f));
    CHECK(w.doc().overrides(crate, "Collider", "friction"));
    CHECK_FALSE(w.doc().overrides(crate, "Collider", "size"));
    CHECK(w.get<Collider>(crate).size == Vec2{10.0f, 10.0f});
    const Json saved = w.doc().to_json()["entities"][2];
    CHECK(saved["prefab"] == "prefabs/crate");
    CHECK(saved["components"]["Collider"].size() == 1);
    REQUIRE_OK(w.doc().reset_field({crate}, "Collider", "friction"));
    CHECK(w.get<Collider>(crate).friction == doctest::Approx(0.5f));

    REQUIRE_OK(w.doc().remove_component({crate}, "Collider"));
    CHECK_FALSE(w.doc().has_component(crate, "Collider"));
    CHECK(w.doc().at(2).json["components"]["Collider"].is_null());
    REQUIRE_OK(w.doc().add_component({crate}, "Collider"));
    CHECK(w.get<Collider>(crate).friction == doctest::Approx(0.5f));  // the prefab's value again
}

TEST_CASE("script properties are changed one by one") {
    World w;
    const EntityKey crate = w.key(2);
    REQUIRE_OK(w.doc().set_property(crate, "health", Json(7)));
    CHECK(w.get<Script>(crate).properties == Json{{"health", 7}, {"loot", "coin"}});
    REQUIRE_OK(w.doc().set_property(crate, "health", std::nullopt));
    CHECK(w.get<Script>(crate).properties == Json{{"health", 3}, {"loot", "coin"}});
}

TEST_CASE("names, tags and order") {
    World w;
    REQUIRE_OK(w.doc().rename(w.key(0), "first"));
    REQUIRE_OK(w.doc().set_tags(w.key(2), {}));
    CHECK_FALSE(has_tag(w.scenes->registry(), w.doc().entity(w.key(2)), "box"));
    const EntityKey first = w.key(0);
    REQUIRE_OK(w.doc().reorder(first, 2));
    CHECK(w.names() == "b,crate,first");
    CHECK(w.doc().name(first) == "first");
    w.check_in_sync();
    REQUIRE_OK(w.doc().undo());
    CHECK(w.names() == "first,b,crate");
    w.check_in_sync();
}

TEST_CASE("selection") {
    World w;
    w.doc().select(w.key(0));
    w.doc().select_range(w.key(2));
    CHECK(w.doc().selection().size() == 3);
    CHECK(w.doc().primary() == w.key(2));
    w.doc().toggle(w.key(2));
    CHECK(w.doc().primary() == w.key(1));
    w.doc().set_selection({w.key(0), 12345});
    CHECK(w.doc().selection() == std::vector<EntityKey>{w.key(0)});
    w.doc().select(kNoEntity);
    CHECK(w.doc().selection().empty());
    CHECK_FALSE(w.doc().can_undo());  // selecting is not a change
}

TEST_CASE("saving and dirty state") {
    World w;
    REQUIRE_OK(w.doc().rename(w.key(0), "x"));
    w.doc().mark_saved(AssetId("scenes/other"));
    CHECK_FALSE(w.doc().dirty());
    CHECK(w.doc().id() == AssetId("scenes/other"));
    REQUIRE_OK(w.doc().undo());
    CHECK(w.doc().dirty());
    REQUIRE_OK(w.doc().redo());
    CHECK_FALSE(w.doc().dirty());

    const Json saved = w.doc().to_json();
    CHECK(saved["preload"] == Json{"prefabs/crate"});
    REQUIRE_OK(w.doc().load(saved, AssetId("scenes/other")));
    CHECK(w.doc().to_json() == saved);
}

TEST_CASE("a frozen document refuses changes") {
    World w;
    w.doc().set_frozen(true);
    CHECK_FALSE(w.doc().rename(w.key(0), "x").ok());
    CHECK_FALSE(w.doc().remove({w.key(0)}).ok());
    w.doc().set_frozen(false);
    w.scenes->registry().clear();  // what play mode does
    REQUIRE_OK(w.doc().rebuild());
    CHECK(w.names() == "a,b,crate");
    w.check_in_sync();
}

TEST_CASE("the preload list is checked") {
    World w;
    REQUIRE_OK(w.doc().set_preload({}));
    CHECK(w.doc().preload().empty());
    REQUIRE_OK(w.doc().undo());
    CHECK(w.doc().preload().size() == 1);
}

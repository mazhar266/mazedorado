// Parents, children and the parts of prefabs in the scene document.
#include "maze/ecs/hierarchy.hpp"
#include "maze/scene/scene.hpp"
#include "model/entity_tree.hpp"
#include "test_support.hpp"

using namespace maze;
using namespace maze::editor;

namespace {

// a, b and crate of the shared world, and a robot: a prefab with the parts head, arm and arm/finger.
struct TreeWorld : World {
    EntityKey a, b, robot;

    TreeWorld() {
        dir.write("hand.json", R"({"version": 2, "name": "hand", "components": {"Transform": {}}, "children": [
            {"id": "finger", "name": "finger", "components": {"Transform": {"position": [0, 3]}}}]})");
        dir.write("robot.json", R"({"version": 2, "name": "robot", "components": {"Transform": {}}, "children": [
            {"id": "head", "name": "head", "components": {"Transform": {"position": [0, -10]}, "Collider": {}}},
            {"id": "arm", "parent": "head", "prefab": "prefabs/hand",
             "components": {"Transform": {"position": [5, 0]}}}]})");
        for (const char* name : {"hand", "robot"})
            REQUIRE_OK(assets.add_entry(
                {AssetId(std::string("prefabs/") + name), "prefab", std::string(name) + ".json", Json::object()}));
        a = key(0);
        b = key(1);
        Result<EntityKey> made =
            doc().create({{"prefab", "prefabs/robot"}, {"components", {{"Transform", {{"position", {100, 200}}}}}}});
        REQUIRE_OK(made);
        robot = made.value();
        doc().mark_saved(doc().id());
    }

    EntityKey named(const std::string& name) {
        const EntityKey found = doc().key_of(find_by_name(scenes->registry(), name));
        INFO(name);
        REQUIRE(found != kNoEntity);
        return found;
    }
    Vec2 place(const std::string& name) { return doc().position(named(name)); }
    int version() { return doc().to_json()["version"].get<int>(); }

    // The registry must be what loading the saved file gives.
    void check_saved() {
        const Json saved = doc().to_json();
        REQUIRE_OK(scenes->serializer().validate(saved));
        Registry loaded;
        REQUIRE_OK(scenes->serializer().load(saved, loaded));
        const std::vector<Entity> now = scenes->registry().entities(), then = loaded.entities();
        REQUIRE(now.size() == then.size());
        for (std::size_t i = 0; i < now.size(); ++i) {
            const Name* name = scenes->registry().try_get<Name>(now[i]);
            const Name* other = loaded.try_get<Name>(then[i]);
            CHECK((name ? name->value : "") == (other ? other->value : ""));
            CHECK(scenes->registry().parent(now[i]).index == loaded.parent(then[i]).index);
            const Vec3 one = world_transform(scenes->registry(), now[i]).position,
                       two = world_transform(loaded, then[i]).position;
            CHECK(length(one - two) < 1e-3f);
        }
        CHECK(scenes->serializer().save(loaded, {{"preload", saved.value("preload", Json::array())}}) == saved);
    }
};

}  // namespace

TEST_CASE("a parent is chosen, and everything stays in its place") {
    TreeWorld w;
    REQUIRE_OK(w.doc().remove({w.robot}));
    CHECK(w.version() == 1);
    REQUIRE_OK(w.doc().move_in_tree({w.b}, w.a));
    CHECK(w.doc().parent(w.b) == w.a);
    CHECK(w.doc().position(w.b) == Vec2{30.0f, 40.0f});
    CHECK(w.get<Transform>(w.b).position == Vec3{20.0f, 20.0f, 5.0f});
    CHECK(w.version() == 2);
    CHECK(w.doc().to_json()["entities"][1]["parent"] == "a");
    w.check_saved();

    // The child goes along, also when the parent is made again by a change.
    REQUIRE_OK(w.doc().move({w.a}, {1.0f, 2.0f}));
    CHECK(w.doc().position(w.b) == Vec2{31.0f, 42.0f});
    REQUIRE_OK(w.doc().add_component({w.a}, "Collider"));
    CHECK(w.doc().parent(w.b) == w.a);
    // Both selected: the child must not move twice.
    REQUIRE_OK(w.doc().move({w.a, w.b}, {10.0f, 0.0f}));
    CHECK(w.doc().position(w.b) == Vec2{41.0f, 42.0f});
    w.check_saved();

    // Without anything new, the file is version 1 again.
    REQUIRE_OK(w.doc().move_in_tree({w.b}, kNoEntity));
    CHECK(w.doc().position(w.b) == Vec2{41.0f, 42.0f});
    CHECK(w.version() == 1);
    CHECK_FALSE(w.doc().to_json()["entities"][0].contains("id"));
    for (int i = 0; i < 5; ++i)
        REQUIRE_OK(w.doc().undo());
    CHECK(w.doc().position(w.b) == Vec2{30.0f, 40.0f});
    CHECK(w.version() == 1);
    for (int i = 0; i < 4; ++i)
        REQUIRE_OK(w.doc().redo());
    CHECK(w.doc().parent(w.b) == w.a);
    w.check_saved();
}

TEST_CASE("a circle is refused with a message") {
    TreeWorld w;
    REQUIRE_OK(w.doc().move_in_tree({w.b}, w.a));
    const Result<void> circle = w.doc().move_in_tree({w.a}, w.b);
    REQUIRE_FALSE(circle.ok());
    CHECK(circle.error().find("\"a\" cannot be placed below \"b\"") != std::string::npos);
    CHECK_FALSE(w.doc().move_in_tree({w.a}, w.a).ok());
    CHECK(w.doc().parent(w.b) == w.a);
    CHECK(w.doc().parent(w.a) == kNoEntity);
    // Also below a part of a prefab instance.
    REQUIRE_OK(w.doc().move_in_tree({w.a}, w.named("head")));
    CHECK_FALSE(w.doc().move_in_tree({w.robot}, w.b).ok());
    w.check_saved();
}

TEST_CASE("the order in the tree") {
    TreeWorld w;
    const EntityKey crate = w.key(2);
    REQUIRE_OK(w.doc().move_in_tree({crate}, kNoEntity, w.a));
    CHECK(w.names() == "crate,a,b,robot");
    REQUIRE_OK(w.doc().move_in_tree({w.a, w.b}, crate));
    CHECK(w.names() == "crate,a,b,robot");
    REQUIRE_OK(w.doc().move_in_tree({w.b}, crate, w.a));
    CHECK(w.names() == "crate,b,a,robot");
    // The children go along with their parent.
    REQUIRE_OK(w.doc().move_in_tree({crate}, kNoEntity));
    CHECK(w.names() == "robot,crate,b,a");
    CHECK(w.doc().parent(w.a) == crate);
    // In front of one that is moved too: nothing changes, and there is no undo step.
    REQUIRE_OK(w.doc().move_in_tree({crate}, kNoEntity, crate));
    CHECK(w.names() == "robot,crate,b,a");
    CHECK(w.doc().undo_label() == "Change order");
    w.check_saved();

    const std::vector<TreeRow> rows = tree_rows(w.scenes->registry(), [](Entity) { return true; });
    std::string text;
    for (const TreeRow& row : rows)
        text += std::string(static_cast<std::size_t>(row.depth), '.') + w.doc().name(w.doc().key_of(row.entity)) + " ";
    CHECK(text == "robot .head ..hand ...finger crate .b .a ");
    CHECK(tree_rows(w.scenes->registry(), [](Entity) { return false; }).size() == 2);
    // A search shows what is above a match.
    const Entity finger = find_by_name(w.scenes->registry(), "finger");
    CHECK(tree_rows(
              w.scenes->registry(), [](Entity) { return false; }, [&](Entity e) { return e == finger; })
              .size() == 4);
}

TEST_CASE("deleting, copying and pasting with children") {
    TreeWorld w;
    REQUIRE_OK(w.doc().move_in_tree({w.b}, w.a));
    REQUIRE_OK(w.doc().duplicate({w.a, w.b}, {1.0f, 1.0f}));
    CHECK(w.names() == "a,b,crate,robot,a 2,b");  // the names of children stay: scripts look for them
    CHECK(w.doc().selection() == std::vector<EntityKey>{w.key(4)});
    CHECK(w.doc().parent(w.key(5)) == w.key(4));
    CHECK(w.doc().position(w.key(5)) == Vec2{31.0f, 41.0f});
    w.check_saved();

    // A child alone gets the same parent.
    REQUIRE_OK(w.doc().duplicate({w.b}, {}));
    CHECK(w.doc().parent(w.doc().primary()) == w.a);
    CHECK(w.doc().name(w.doc().primary()) == "b 2");
    REQUIRE_OK(w.doc().undo());

    const Clipboard copied = w.doc().copy({w.b});
    REQUIRE_OK(w.doc().remove({w.a}));
    CHECK(w.names() == "crate,robot,a 2,b");
    CHECK_FALSE(w.doc().contains(w.b));
    // Its parent is gone, so it is placed where it was in the world.
    Result<std::vector<EntityKey>> pasted = w.doc().paste(copied, {});
    REQUIRE_OK(pasted);
    CHECK(w.doc().parent(pasted.value().front()) == kNoEntity);
    CHECK(w.doc().position(pasted.value().front()) == Vec2{30.0f, 40.0f});
    REQUIRE_OK(w.doc().undo());
    REQUIRE_OK(w.doc().undo());
    CHECK(w.doc().parent(w.b) == w.a);
    CHECK(w.names() == "a,b,crate,robot,a 2,b");
    w.check_saved();

    // Into another scene.
    REQUIRE_OK(w.doc().load(Json::parse(R"({"version": 2, "dimension": "2d", "entities": [
        {"name": "a", "id": "a", "components": {"Transform": {"position": [500, 0]}}},
        {"name": "c", "parent": "a", "components": {"Transform": {}}}]})"),
                            {}));
    pasted = w.doc().paste(copied, {});
    REQUIRE_OK(pasted);
    CHECK(w.doc().parent(pasted.value().front()) == kNoEntity);
    CHECK(w.doc().position(pasted.value().front()) == Vec2{30.0f, 40.0f});
}

TEST_CASE("parts of a prefab instance are changed by overrides") {
    TreeWorld w;
    const EntityKey head = w.named("head"), finger = w.named("finger");
    CHECK(w.doc().is_part(head));
    CHECK(w.doc().owner(finger) == w.robot);
    CHECK(w.doc().part_path(finger) == "arm/finger");
    CHECK(w.place("finger") == Vec2{105.0f, 193.0f});

    REQUIRE_OK(w.doc().set_field({head}, "Collider", "friction", 0.9f));
    CHECK(w.doc().overrides(head, "Collider", "friction"));
    CHECK_FALSE(w.doc().overrides(head, "Collider", "size"));
    REQUIRE_OK(w.doc().set_positions({{finger, {110.0f, 193.0f}}}));
    CHECK(w.place("finger") == Vec2{110.0f, 193.0f});
    REQUIRE_OK(w.doc().rename(finger, "thumb"));
    CHECK(w.named("thumb") == finger);  // the key stays
    REQUIRE_OK(w.doc().add_component({finger}, "Collider"));
    REQUIRE_OK(w.doc().remove_component({head}, "Collider"));
    CHECK_FALSE(w.doc().has_component(head, "Collider"));
    w.check_saved();
    const Json saved = w.doc().to_json()["entities"][3];
    CHECK(saved["overrides"]["head"]["components"]["Collider"].is_null());
    CHECK(saved["overrides"]["arm/finger"]["name"] == "thumb");

    REQUIRE_OK(w.doc().add_component({head}, "Collider"));
    CHECK(w.get<Collider>(head).friction == doctest::Approx(0.3f));  // the prefab's again
    REQUIRE_OK(w.doc().remove_component({finger}, "Collider"));
    REQUIRE_OK(w.doc().rename(finger, ""));
    CHECK(w.doc().name(finger) == "finger");
    REQUIRE_OK(w.doc().reset_field({finger}, "Transform", "position"));
    CHECK_FALSE(w.doc().at(3).json.contains("overrides"));

    CHECK_FALSE(w.doc().move_in_tree({head}, w.a).ok());
    CHECK(w.doc().move_in_tree({head}, w.a).error().find("Unlink") != std::string::npos);
}

TEST_CASE("something below a part, and deleting the part") {
    TreeWorld w;
    REQUIRE_OK(w.doc().move_in_tree({w.a}, w.named("finger")));
    CHECK(w.doc().at(3).key == w.a);
    CHECK(w.doc().at(3).json["parent"] == "robot/arm/finger");
    CHECK(w.doc().position(w.a) == Vec2{10.0f, 20.0f});
    REQUIRE_OK(w.doc().move({w.robot}, {1.0f, 0.0f}));
    CHECK(w.doc().position(w.a) == Vec2{11.0f, 20.0f});
    w.check_saved();

    REQUIRE_OK(w.doc().remove({w.named("hand")}));
    CHECK(w.names() == "b,crate,robot");
    CHECK(w.doc().to_json()["entities"][2]["overrides"]["arm"].is_null());
    CHECK_FALSE(find_by_name(w.scenes->registry(), "finger"));
    w.check_saved();
    REQUIRE_OK(w.doc().undo());
    CHECK(w.doc().parent(w.a) == w.named("finger"));

    // The part alone, as an ordinary entity, with what the scene put below it.
    const Clipboard copied = w.doc().copy({w.named("hand")});
    Result<std::vector<EntityKey>> pasted = w.doc().paste(copied, {});
    REQUIRE_OK(pasted);
    REQUIRE(pasted.value().size() == 1);
    CHECK_FALSE(w.doc().is_part(pasted.value().front()));
    CHECK(w.scenes->registry().children(w.doc().entity(pasted.value().front())).size() == 1);
    w.check_saved();
}

TEST_CASE("unlinking an instance with parts") {
    TreeWorld w;
    const EntityKey head = w.named("head");
    REQUIRE_OK(w.doc().set_field({w.named("finger")}, "Transform", "position", Json{1, 1}));
    REQUIRE_OK(w.doc().move_in_tree({w.a}, w.named("finger")));
    REQUIRE_OK(w.doc().move_in_tree({w.b}, head));
    const Vec2 finger = w.place("finger"), hand = w.place("hand");
    REQUIRE_OK(w.doc().unlink(w.robot));
    CHECK(w.doc().prefab(w.robot).empty());
    CHECK_FALSE(w.doc().is_part(w.named("head")));
    CHECK(w.doc().is_part(w.named("finger")));  // of the hand, which is an instance of its own now
    CHECK(w.doc().prefab(w.named("hand")) == AssetId("prefabs/hand"));
    CHECK(w.place("finger") == finger);
    CHECK(w.place("hand") == hand);
    CHECK(w.doc().parent(w.a) == w.named("finger"));
    CHECK(w.doc().parent(w.b) == w.named("head"));
    CHECK(w.doc().position(w.a) == Vec2{10.0f, 20.0f});
    w.check_saved();
    REQUIRE_OK(w.doc().undo());
    CHECK(w.doc().is_part(head));
    CHECK(w.named("head") == head);
    w.check_saved();
}

TEST_CASE("two instances of the same prefab") {
    TreeWorld w;
    REQUIRE_OK(w.doc().duplicate({w.robot}, {50.0f, 0.0f}));
    CHECK(w.doc().size() == 5);
    CHECK(w.scenes->registry().size() == 3 + 2 * 4);
    REQUIRE_OK(w.doc().unlink(w.robot));
    REQUIRE_OK(w.doc().unlink(w.doc().primary()));  // the IDs of its parts must be new ones
    CHECK(w.scenes->registry().size() == 3 + 2 * 4);
    w.check_saved();
}

TEST_CASE("an ID that is written in the file stays") {
    TreeWorld w;
    REQUIRE_OK(w.doc().move_in_tree({w.b}, w.a));  // makes the ID "a"
    REQUIRE_OK(w.doc().load(Json::parse(R"({"version": 2, "dimension": "2d", "entities": [
        {"name": "x", "id": "a", "components": {"Transform": {}}}, {"name": "y", "components": {"Transform": {}}}]})"),
                            {}));
    REQUIRE_OK(w.doc().move_in_tree({w.key(1)}, w.key(0)));
    REQUIRE_OK(w.doc().move_in_tree({w.key(1)}, kNoEntity));
    CHECK(w.doc().to_json()["entities"][0]["id"] == "a");
}

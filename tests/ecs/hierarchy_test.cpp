#include "maze/ecs/hierarchy.hpp"

#include <doctest/doctest.h>

#include <string>

#include "maze/ecs/component_registry.hpp"

using namespace maze;

namespace {

bool near(float a, float b) { return std::abs(a - b) < 1e-3f; }
bool near(Vec3 a, Vec3 b) { return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z); }

struct Tree {
    Registry r;
    Entity make(Entity parent = {}, Transform t = {}) {
        const Entity e = r.create();
        r.add(e, t);
        if (parent) REQUIRE(r.set_parent(e, parent).ok());
        return e;
    }
};

struct Tracked {
    std::string name;
};

}  // namespace

TEST_CASE_FIXTURE(Tree, "parents and children") {
    const Entity a = make(), b = make(), c = make(), d = make();
    CHECK_FALSE(r.has_hierarchy());
    CHECK(r.hierarchy().empty());
    CHECK(r.parent(a) == kNullEntity);
    CHECK(r.children(a).empty());

    // Children are in index order, however they were added.
    REQUIRE(r.set_parent(d, a).ok());
    REQUIRE(r.set_parent(b, a).ok());
    REQUIRE(r.set_parent(c, d).ok());
    CHECK(r.has_hierarchy());
    CHECK(r.children(a) == std::vector{b, d});
    CHECK(r.parent(c) == d);
    CHECK(r.hierarchy() == std::vector{b, d, c});

    REQUIRE(r.set_parent(d, b).ok());
    CHECK(r.children(a) == std::vector{b});
    CHECK(r.children(b) == std::vector{d});
    REQUIRE(r.set_parent(d, kNullEntity).ok());
    REQUIRE(r.set_parent(b, kNullEntity).ok());
    REQUIRE(r.set_parent(c, kNullEntity).ok());
    CHECK_FALSE(r.has_hierarchy());
}

TEST_CASE_FIXTURE(Tree, "circles and missing entities are refused") {
    const Entity a = make(), b = make(a), c = make(b), gone = make();
    r.destroy(gone);
    CHECK(r.set_parent(a, a).error() == "an entity cannot be its own parent");
    CHECK(r.set_parent(a, c).error().find("circle") != std::string::npos);
    CHECK_FALSE(r.set_parent(a, gone).ok());
    CHECK_FALSE(r.set_parent(gone, a).ok());
    CHECK(r.parent(a) == kNullEntity);
    CHECK(r.parent(c) == b);
    CHECK(r.children(gone).empty());
}

TEST_CASE_FIXTURE(Tree, "destroying a parent destroys what is below it") {
    const Entity a = make(), b = make(a), c = make(b), d = make(a), other = make();
    std::string order;
    const auto sub = r.on_remove<Tracked>([&](Registry& reg, Entity e) {
        order += reg.get<Tracked>(e).name;
        if (e != a) CHECK(reg.valid(reg.parent(e)));  // the parents are still there
    });
    r.add(a, Tracked{"a"});
    r.add(b, Tracked{"b"});
    r.add(c, Tracked{"c"});
    r.add(d, Tracked{"d"});

    SUBCASE("at once") {
        r.destroy(a);
        CHECK(order == "cdba");
    }
    SUBCASE("at the end of the step") {
        r.queue_destroy(a);
        CHECK(r.destroy_queued(c));
        CHECK_FALSE(r.destroy_queued(other));
        CHECK(r.valid(c));
        r.flush_destroyed();
        CHECK(order == "cdba");
    }
    SUBCASE("only a part") {
        r.destroy(b);
        CHECK(order == "cb");
        CHECK(r.children(a) == std::vector{d});
        // The index is used again; the new entity has no family.
        const Entity again = r.create();
        CHECK(again.index == b.index);
        CHECK_FALSE(r.parent(again));
        CHECK_FALSE(r.parent(b));
        return;
    }
    SUBCASE("clear") { r.clear(); }
    CHECK_FALSE(r.valid(b));
    CHECK_FALSE(r.valid(c));
    CHECK_FALSE(r.has_hierarchy());
}

TEST_CASE_FIXTURE(Tree, "a very deep hierarchy") {
    Entity top = make(), e = top;
    for (int i = 0; i < 50000; ++i) {
        const Entity next = r.create();
        r.add(next, Transform{{1, 0, 0}, {}, {1, 1, 1}});
        REQUIRE(r.set_parent(e, next).ok());  // from below, so that looking for circles is short
        e = next;
    }
    CHECK(world_transform(r, top).position.x == 50000);
    WorldPoses poses;
    poses.update(r, 1.0f);
    CHECK(poses.get(top).position.x == 50000);
    r.destroy(e);
    CHECK(r.size() == 0);
}

TEST_CASE_FIXTURE(Tree, "2D world transforms are exact") {
    const Entity tank = make({}, {{100, 50, 4}, {0, 0, 90}, {2, 2, 1}});
    const Entity turret = make(tank, {{10, 0, 1}, {0, 0, 300}, {1, 1, 1}});
    CHECK(world_transform(r, tank) == r.get<Transform>(tank));
    CHECK(world_transform(r, turret) == Transform{{100, 70, 5}, {0, 0, 390}, {2, 2, 1}});
    // A mirrored parent turns its children the other way.
    r.get<Transform>(tank) = {{0, 0, 0}, {}, {-1, 1, 1}};
    CHECK(world_transform(r, turret) == Transform{{-10, 0, 1}, {0, 0, -300}, {-1, 1, 1}});

    set_world_transform(r, turret, {{7, 8, 9}, {0, 0, 45}, {1, 1, 1}});
    CHECK(world_transform(r, turret) == Transform{{7, 8, 9}, {0, 0, 45}, {1, 1, 1}});
    set_world_transform(r, tank, {{1, 2, 3}, {0, 0, 5}, {1, 1, 1}});
    CHECK(r.get<Transform>(tank).position == Vec3{1, 2, 3});
}

TEST_CASE_FIXTURE(Tree, "3D world transforms") {
    const Entity arm = make({}, {{0, 1, 0}, {0, 90, 0}, {1, 1, 1}});
    const Entity empty = r.create();  // without Transform: changes nothing
    REQUIRE(r.set_parent(empty, arm).ok());
    const Entity hand = make(empty, {{0, 0, -2}, {30, 0, 0}, {1, 1, 1}});
    CHECK(near(world_transform(r, hand).position, {-2, 1, 0}));
    CHECK(near(world_transform(r, hand).rotation, {30, 90, 0}));
    CHECK(near(world_pose(r, hand).position, {-2, 1, 0}));
    set_world_transform(r, hand, {{5, 5, 5}, {0, 45, 0}, {1, 1, 1}});
    CHECK(near(world_transform(r, hand).position, {5, 5, 5}));
    CHECK(near(world_transform(r, hand).rotation, {0, 45, 0}));
}

TEST_CASE_FIXTURE(Tree, "drawing between two steps") {
    const Entity parent = make({}, {{0, 0, 0}, {0, 0, 0}, {1, 1, 1}});
    const Entity child = make(parent, {{10, 0, 0}, {}, {1, 1, 1}});
    store_previous_transforms(r);
    r.get<Transform>(parent) = {{20, 0, 0}, {0, 0, 90}, {1, 1, 1}};
    r.get<Transform>(child).position.x = 20;
    // Each one is mixed below its parent: 10 along x, turned by 45 degrees, and 15 further.
    const float s = std::sqrt(0.5f) * 15;
    CHECK(near(interpolated_transform(r, child, 0.5f).position, {10 + s, s, 0}));
    CHECK(near(interpolated_transform(r, child, 1.0f).position, {20, 20, 0}));
    CHECK(interpolated_transform(r, parent, 0.5f).rotation.z == 45);

    WorldPoses poses;
    poses.update(r, 0.5f);
    CHECK(near(poses.get(child).position, {10 + s, s, 0}));
    CHECK(near(poses.get(child).rotation.to_euler(), {0, 0, 45}));
    CHECK(poses.get(Entity{1000, 0}) == Pose{});
}

TEST_CASE_FIXTURE(Tree, "a new parent without a jump") {
    const Entity a = make({}, {{10, 0, 0}, {0, 0, 90}, {2, 2, 1}}), b = make({}, {{-5, 5, 0}, {}, {1, 1, 1}});
    const Entity e = make({}, {{1, 2, 0}, {}, {1, 1, 1}});
    store_previous_transforms(r);
    r.get<Transform>(e).position = {3, 2, 0};
    r.get<Transform>(a).position = {20, 0, 0};
    const Vec3 half = interpolated_transform(r, e, 0.0f).position;
    REQUIRE(set_parent(r, e, a, KeepWorld::Yes).ok());
    CHECK(near(world_transform(r, e).position, {3, 2, 0}));
    CHECK(near(world_transform(r, e).scale, {1, 1, 1}));
    CHECK(near(interpolated_transform(r, e, 0.0f).position, half));
    CHECK(near(interpolated_transform(r, e, 1.0f).position, {3, 2, 0}));

    const Transform local = r.get<Transform>(e);
    REQUIRE(set_parent(r, e, b, KeepWorld::No).ok());
    CHECK(r.get<Transform>(e) == local);
    REQUIRE(set_parent(r, b, a, KeepWorld::Yes).ok());
    CHECK_FALSE(set_parent(r, a, e, KeepWorld::Yes).ok());
    CHECK(r.get<Transform>(a).position == Vec3{20, 0, 0});
    REQUIRE(set_parent(r, e, kNullEntity, KeepWorld::Yes).ok());
    CHECK_FALSE(r.parent(e));
}

TEST_CASE("a list of assets as a field") {
    struct Slots {
        std::vector<AssetId> materials;
    };
    ComponentRegistry components;
    components.add<Slots>("Slots")
        .field("materials", &Slots::materials, {.asset_type = "material"})
        .only_in(Dimension::Three);
    const ComponentInfo& info = *components.find("Slots");
    CHECK(info.only_in == Dimension::Three);
    CHECK(info.fields[0].type == FieldType::StringList);
    Slots slots;
    REQUIRE(info.fields[0].set(&slots, Json::parse(R"(["a/b", ""])")).ok());
    CHECK(slots.materials == std::vector{AssetId("a/b"), AssetId()});
    CHECK(info.fields[0].get(&slots) == Json::parse(R"(["a/b", ""])"));
    CHECK(info.fields[0]
              .set(&slots, Json::parse(R"(["Not Valid"])"))
              .error()
              .starts_with("materials: expected an asset ID"));
    CHECK(info.fields[0].set(&slots, Json::object()).ok());  // an empty Lua table
    CHECK(slots.materials.empty());
}

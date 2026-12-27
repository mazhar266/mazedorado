// Colliders from models.
#include "world.hpp"

using namespace test;

namespace {

// An L: two boxes in one part, so that its hull is larger than the form.
ModelData corner() {
    std::vector<Vec3> points;
    std::vector<std::uint32_t> indices;
    const auto box = [&](Vec3 low, Vec3 high) {
        const auto first = static_cast<std::uint32_t>(points.size());
        for (int i = 0; i < 8; ++i)
            points.push_back(
                {(i & 1) != 0 ? high.x : low.x, (i & 2) != 0 ? high.y : low.y, (i & 4) != 0 ? high.z : low.z});
        for (const std::uint32_t k : {0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4,
                                      2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5})
            indices.push_back(first + k);
    };
    box({0, 0, 0}, {4, 1, 1});
    box({0, 1, 0}, {1, 4, 1});
    return model(points, indices);
}

Collider3D from(ColliderShape3D kind, const char* name) {
    Collider3D c;
    c.shape = kind;
    c.model = AssetId(std::string("models/") + name);
    return c;
}

}  // namespace

TEST_CASE("models: convex and mesh") {
    World w;
    w.models["corner"] = corner();
    w.open_models();
    const Entity hull = w.add({0, 0, 0}, from(ColliderShape3D::Convex, "corner"));
    const Entity mesh = w.add({10, 0, 0}, from(ColliderShape3D::Mesh, "corner"));
    w.run(1);
    // In the inner corner.
    CHECK(w.physics->raycast({2.2f, 9, 0.5f}, {2.2f, 0, 0.5f})->point.y == doctest::Approx(2.8f).epsilon(0.01));
    CHECK(w.physics->raycast({12.2f, 9, 0.5f}, {12.2f, 0, 0.5f})->point.y == doctest::Approx(1.0f).epsilon(0.001));
    CHECK(w.physics->raycast({12.2f, 9, 0.5f}, {12.2f, 0, 0.5f})->entity == mesh);
    // From inside, the back of the triangles.
    const auto hit = w.physics->raycast({12, 0.5f, 0.5f}, {12, 5, 0.5f});
    REQUIRE(hit);
    CHECK(near(hit->normal, {0, -1, 0}));
    CHECK_FALSE(w.physics->raycast({2, 0.5f, 0.5f}, {2, 0.6f, 0.5f}));
    CHECK(w.physics->overlap_sphere({2.0f, 1.8f, 0.5f}, 0.3f) == std::vector<Entity>{hull});
    CHECK(w.physics->overlap_sphere({12.0f, 1.8f, 0.5f}, 0.3f).empty());
}

TEST_CASE("models: scale, mirror and offset") {
    World w;
    w.models["corner"] = corner();
    w.open_models();
    for (const ColliderShape3D kind : {ColliderShape3D::Convex, ColliderShape3D::Mesh}) {
        Collider3D c = from(kind, "corner");
        c.offset = {1, 0, 0};
        const Entity e = w.add({0, 0, 0}, c);
        w.at(e).scale = {-1, 2, 1};
        const Entity ball = w.add({-4, 7, 0.5f}, World::shape(ColliderShape3D::Sphere, {0.5f, 0, 0}), World::body());
        w.run(1);
        const auto hit = w.physics->raycast({-4.5f, 9, 0.5f}, {-4.5f, 0, 0.5f});
        REQUIRE(hit);
        CHECK(hit->entity == e);
        CHECK(hit->normal.y > 0.3f);
        const auto events = w.run(120);
        CHECK(count(events, kBegin) >= 1);  // the outside is still the outside
        w.registry.destroy(ball);
        w.registry.destroy(e);
    }
}

TEST_CASE("models: bodies") {
    World w;
    w.models["corner"] = corner();
    w.models["hill"] = ground(20, 40, [](float x, float) { return -0.2f * std::abs(x); });
    w.open_models();
    const Entity hill = w.add({0, 0, 0}, from(ColliderShape3D::Mesh, "hill"));
    const Entity a = w.add({5, 3, 0}, from(ColliderShape3D::Convex, "corner"), World::body());
    const Entity b = w.add({-9, 3, 0}, from(ColliderShape3D::Mesh, "corner"), World::body());  // becomes convex
    w.collider(a).friction = w.collider(b).friction = w.collider(hill).friction = 1.0f;
    w.run(300);
    for (const Entity e : {a, b}) {
        CHECK(near(w.rigid(e).velocity, {}, 0.1f));
        CHECK(w.at(e).position.y > -3.0f);
        CHECK(w.physics->mass(e) == doctest::Approx(1000.0f * (4 * 4 - 4.5f)).epsilon(0.01));
    }
    // A mesh that moves by itself carries something.
    const Entity lift =
        w.add({0, 20, 30}, from(ColliderShape3D::Mesh, "corner"), World::body(BodyType3D::Kinematic, {0, 1, 0}));
    const Entity ball = w.add({2.5f, 21.3f, 30.5f}, World::box({0.4f, 0.4f, 0.4f}), World::body());
    w.run(60);
    CHECK(w.at(lift).position.y == doctest::Approx(21.0f).epsilon(0.001));
    CHECK(w.at(ball).position.y == doctest::Approx(22.2f).epsilon(0.01));
}

TEST_CASE("models: nodes, skins and problems") {
    World w;
    ModelData two = corner();
    two.nodes[0].name = "left";
    ModelNode right = two.nodes[0];
    right.name = "right";
    right.local.position = {10, 0, 0};
    two.nodes.push_back(right);
    ModelNode child = right;
    child.name = "child";
    child.parent = 1;
    two.nodes.push_back(child);
    w.models["two"] = two;
    // The skin moves everything up by 5.
    ModelData skinned = corner();
    ModelNode joint;
    joint.name = "joint";
    joint.local.position = {0, 5, 0};
    skinned.nodes.push_back(joint);
    skinned.skins.push_back({"skin", {1}, {Mat4{}}});
    skinned.nodes[0].skin = 0;
    MeshPart& part = skinned.meshes[0].parts[0];
    part.skin.assign(part.vertices.size(), VertexSkin{{0, 0, 0, 0}, {1, 0, 0, 0}});
    w.models["skinned"] = skinned;
    w.models["empty"] = ModelData{};
    w.models["flat"] = ground(1, 2, [](float, float) { return 0.0f; });
    w.models["broken"] = model({{0, 0, 0}, {1, std::numeric_limits<float>::quiet_NaN(), 0}, {0, 0, 1}}, {0, 1, 2});
    w.models["points"] = model({{0, 0, 0}, {0, 0, 0}, {0, 0, 0}}, {0, 1, 2});
    w.open_models();
    Collider3D c = from(ColliderShape3D::Mesh, "two");
    c.node = "right";
    const Entity e = w.add({0, 0, 0}, c);
    w.run(1);
    CHECK_FALSE(w.physics->raycast({0.5f, 9, 0.5f}, {0.5f, 0, 0.5f}));
    CHECK(w.physics->raycast({10.5f, 9, 0.5f}, {10.5f, 0, 0.5f}));
    CHECK(w.physics->raycast({20.5f, 9, 0.5f}, {20.5f, 0, 0.5f}));
    w.collider(e).node = "";
    w.run(1);
    CHECK(w.physics->raycast({0.5f, 9, 0.5f}, {0.5f, 0, 0.5f}));
    w.collider(e).model = AssetId("models/skinned");
    w.run(1);
    CHECK(w.physics->raycast({0.5f, 19, 0.5f}, {0.5f, 0, 0.5f})->point.y == doctest::Approx(9.0f));
    // A sensor of a mesh has an inside.
    w.collider(e).model = AssetId("models/two");
    w.collider(e).sensor = true;
    w.add({0.5f, 0.5f, 0.5f}, World::box({0.1f, 0.1f, 0.1f}));
    CHECK(count(w.run(1), kBegin) == 1);
    w.registry.destroy(e);

    for (const char* name : {"empty", "flat", "broken", "points", "missing"}) {
        for (const ColliderShape3D kind : {ColliderShape3D::Convex, ColliderShape3D::Mesh}) {
            CAPTURE(name);
            const Entity bad = w.add({0, 0, 0}, from(kind, name));
            w.registry.add<RigidBody3D>(bad, World::body());
            w.run(3);
            CHECK(std::isfinite(w.at(bad).position.y));
            w.rigid(bad).type = BodyType3D::Static;
            w.run(3);
            w.registry.destroy(bad);
        }
    }
    Collider3D wrong = from(ColliderShape3D::Convex, "two");
    wrong.node = "nobody";
    w.add({0, 0, 0}, wrong);
    w.run(2);
}

TEST_CASE("models: a changed file") {
    World w;
    w.models["corner"] = corner();
    w.open_models();
    const Entity e = w.add({0, 0, 0}, from(ColliderShape3D::Mesh, "corner"));
    w.run(1);
    CHECK(w.physics->raycast({0.5f, 9, 0.5f}, {0.5f, -9, 0.5f})->point.y == doctest::Approx(4.0f));
    for (Vertex& v : w.models["corner"].meshes[0].parts[0].vertices)
        v.position.y *= 0.5f;
    w.assets.reload(AssetId("models/corner"));
    w.assets.wait_all();
    w.run(1);
    const auto hit = w.physics->raycast({0.5f, 9, 0.5f}, {0.5f, -9, 0.5f});
    CHECK(hit->entity == e);
    CHECK(hit->point.y == doctest::Approx(2.0f));
}

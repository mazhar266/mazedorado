#pragma once
// A 3D physics world without files. Models come from code, see `model`.
#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/model/model.hpp"
#include "maze/physics3d/components.hpp"
#include "maze/physics3d/physics_world.hpp"
#include "maze/platform/files.hpp"

namespace test {

using namespace maze;

constexpr float kStep = 1.0f / 60.0f;
constexpr Vec3 kGravity{0.0f, -9.81f, 0.0f};

inline bool near(Vec3 a, Vec3 b, float most = 0.01f) { return length(a - b) <= most; }

struct World {
    JobSystem jobs;
    EventBus events;
    AssetManager assets{jobs, events};
    Registry registry;
    std::unique_ptr<PhysicsWorld3D> physics;
    std::map<std::string, ModelData> models;  // by file name
    std::filesystem::path root;               // of the models, below the working directory; removed at the end

    explicit World(Vec3 gravity = kGravity, unsigned threads = 2) : jobs(threads) {
        physics = std::make_unique<PhysicsWorld3D>(registry, assets, jobs, gravity);
    }

    ~World() {
        std::error_code ignored;
        if (!root.empty()) std::filesystem::remove_all(root, ignored);
    }

    Entity entity(Vec3 position, Vec3 rotation = {}, Vec3 scale = {1.0f, 1.0f, 1.0f}) {
        const Entity e = registry.create();
        registry.add<Transform>(e, {position, rotation, scale});
        return e;
    }
    Entity add(Vec3 position, const Collider3D& collider, Vec3 rotation = {}) {
        const Entity e = entity(position, rotation);
        registry.add<Collider3D>(e, collider);
        return e;
    }
    Entity add(Vec3 position, const Collider3D& collider, const RigidBody3D& body, Vec3 rotation = {}) {
        const Entity e = add(position, collider, rotation);
        registry.add<RigidBody3D>(e, body);
        return e;
    }
    // Its top is at y = 0.
    Entity floor(float size = 100.0f) { return add({0.0f, -0.5f, 0.0f}, box({size, 1.0f, size})); }
    Entity character(Vec3 position, const CharacterController3D& c = {}) {
        const Entity e = entity(position);
        registry.add<CharacterController3D>(e, c);
        return e;
    }

    static Collider3D box(Vec3 size) {
        Collider3D c;
        c.size = size;
        return c;
    }
    static Collider3D shape(ColliderShape3D kind, Vec3 size = {1.0f, 1.0f, 1.0f}) {
        Collider3D c;
        c.shape = kind;
        c.size = size;
        return c;
    }
    static Collider3D sensor(Vec3 size) {
        Collider3D c = box(size);
        c.sensor = true;
        return c;
    }
    static RigidBody3D body(BodyType3D type = BodyType3D::Dynamic, Vec3 velocity = {}) {
        RigidBody3D b;
        b.type = type;
        b.velocity = velocity;
        return b;
    }

    // Steps as the engine does, and collects the contacts.
    std::vector<ContactEvent3D> run(int steps) {
        std::vector<ContactEvent3D> all;
        for (int i = 0; i < steps; ++i) {
            physics->step(kStep);
            all.insert(all.end(), physics->contacts().begin(), physics->contacts().end());
            registry.flush_destroyed();
        }
        return all;
    }

    Transform& at(Entity e) { return registry.get<Transform>(e); }
    Vec3 position(Entity e) { return world_transform(registry, e).position; }
    RigidBody3D& rigid(Entity e) { return registry.get<RigidBody3D>(e); }
    Collider3D& collider(Entity e) { return registry.get<Collider3D>(e); }
    CharacterController3D& walker(Entity e) { return registry.get<CharacterController3D>(e); }

    // Makes the models available as assets "models/<name>".
    void open_models() {
        assets.register_type<ModelData>("model", [this](const AssetSource& source) -> Result<AssetFinish<ModelData>> {
            auto data = std::make_shared<ModelData>(models.at(source.full_path.stem().string()));
            return AssetFinish<ModelData>([data]() -> Result<std::shared_ptr<const ModelData>> {
                return std::shared_ptr<const ModelData>(data);
            });
        });
        static int count = 0;
        root = std::filesystem::absolute("physics3d_" + std::to_string(count++));
        std::filesystem::remove_all(root);
        std::string list;
        for (const auto& [name, data] : models) {
            REQUIRE(write_text(root / (name + ".txt"), "model").ok());
            list += (list.empty() ? "" : ",");
            list += R"({"id":"models/)" + name + R"(","type":"model","path":")" + name + R"(.txt"})";
        }
        REQUIRE(write_text(root / "assets.json", R"({"version":1,"assets":[)" + list + "]}").ok());
        REQUIRE(assets.open_manifest(root, "assets.json").ok());
        for (const auto& [name, data] : models)
            REQUIRE(assets.load_now<ModelData>(AssetId("models/" + name)));
        assets.wait_all();
    }
};

inline int count(const std::vector<ContactEvent3D>& events, ContactEvent3D::Kind kind) {
    int n = 0;
    for (const ContactEvent3D& e : events)
        n += e.kind == kind ? 1 : 0;
    return n;
}
constexpr auto kBegin = ContactEvent3D::Kind::Begin;
constexpr auto kEnd = ContactEvent3D::Kind::End;

// One node with one mesh of triangles.
inline ModelData model(const std::vector<Vec3>& points, const std::vector<std::uint32_t>& indices, Pose place = {}) {
    ModelData m;
    MeshPart part;
    for (const Vec3 p : points) {
        Vertex v;
        v.position = p;
        part.vertices.push_back(v);
        part.bounds.include(p);
    }
    part.indices = indices;
    part.lods.push_back({0, static_cast<std::uint32_t>(indices.size()), 0.0f});
    Mesh mesh;
    mesh.bounds = part.bounds;
    mesh.parts.push_back(std::move(part));
    m.meshes.push_back(std::move(mesh));
    ModelNode node;
    node.name = "node";
    node.local = place;
    node.mesh = 0;
    m.nodes.push_back(node);
    m.bounds = m.meshes.front().bounds;
    return m;
}

// A square grid in the plane y = height(x, z), that faces up.
template <class F> ModelData ground(int cells, float size, F&& height) {
    std::vector<Vec3> points;
    std::vector<std::uint32_t> indices;
    const auto n = static_cast<std::uint32_t>(cells + 1);
    for (int z = 0; z <= cells; ++z) {
        for (int x = 0; x <= cells; ++x) {
            const float px = (static_cast<float>(x) / static_cast<float>(cells) - 0.5f) * size;
            const float pz = (static_cast<float>(z) / static_cast<float>(cells) - 0.5f) * size;
            points.push_back({px, height(px, pz), pz});
        }
    }
    for (std::uint32_t z = 0; z + 1 < n; ++z) {
        for (std::uint32_t x = 0; x + 1 < n; ++x) {
            const std::uint32_t a = z * n + x, b = a + 1, c = a + n, d = c + 1;
            indices.insert(indices.end(), {a, c, b, b, c, d});
        }
    }
    return model(points, indices);
}

}  // namespace test

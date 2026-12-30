#pragma once
// A small world for the tests of motion.hpp: people from person.hpp, colliders to stand on, and what the runtime
// connects.
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../support/temp_dir.hpp"
#include "maze/animation3d/animation_system.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/physics3d/physics_world.hpp"
#include "person.hpp"

#include <doctest/doctest.h>

namespace person {

using namespace maze;

inline constexpr float kStep = 1.0f / 60.0f;
inline constexpr float kWalk = 1.0f, kWalkSeconds = 1.0f;  // metres per second, length of the cycle

inline void add_usual_animations(Writer& w) {
    w.animation("idle", 0, [](float) { return standing(); });
    w.animation("walk", kWalkSeconds, [](float t) { return walking(t / kWalkSeconds, kWalk, kWalkSeconds, 0); });
    // Both arms forward, as with a rifle.
    w.animation("rifle", 0, [](float) {
        Moment m = standing();
        const Quat up = Quat::from_euler({80, 0, 0});
        for (const char* name : {"upperarm_l", "upperarm_r"})
            m.turned[name] = Quat::from_euler({40, 0, 0});
        m.turned["lowerarm_r"] = up;
        m.turned["lowerarm_l"] = Quat::from_euler({80, -30, 0});
        return m;
    });
}

struct People {
    TempDir dir;
    JobSystem jobs;
    EventBus events;
    AssetManager assets{jobs, events};
    Registry registry;
    PhysicsWorld3D physics{registry, assets, jobs, {0, -9.81f, 0}};
    AssetId shown{"models/person"};
    Vec3 offset;
    AnimationSystem3D system{registry, assets, jobs, [this](const Registry& r, Entity e) {
                                 const Name* name = r.try_get<Name>(e);
                                 if (name && name->value == "thing") return AnimationSystem3D::ShownModel();
                                 return AnimationSystem3D::ShownModel(shown, offset);
                             }};

    explicit People(unsigned threads = 2) : jobs(threads) {
        register_model_assets(assets);
        Writer w;
        add_usual_animations(w);
        write(w, "person.glb");
        dir.write("assets.json", R"({"version": 1, "assets": [
            {"id": "models/person", "type": "model", "path": "person.glb"},
            {"id": "models/other", "type": "model", "path": "other.glb"},
            {"id": "models/tall", "type": "model", "path": "tall.glb"},
            {"id": "models/motions", "type": "model", "path": "motions.glb"}]})");
        REQUIRE(assets.open_manifest(dir.path(), "assets.json").ok());
        load("models/person");
        AnimationSurroundings around;
        around.ground = [this](Entity, Vec3 from, Vec3 to, const std::vector<std::string>& layers) {
            std::optional<GroundHit> ground;
            if (const auto hit = physics.raycast(from, to, {layers, {}, false}))
                ground = GroundHit{hit->point, hit->normal, moved(hit->entity)};
            return ground;
        };
        system.set_surroundings(around);
    }
    Vec3 moved(Entity e) const {
        const PreviousTransform* before = registry.try_get<PreviousTransform>(e);
        return before ? registry.get<Transform>(e).position - before->value.position : Vec3{};
    }
    void write(const GlbWriter& w, const char* name) const {
        const std::vector<std::byte> data = w.glb();
        std::ofstream(dir / name, std::ios::binary)
            .write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    void load(const char* id) {
        assets.preload(AssetId(id));
        assets.wait_all();
    }

    Entity box(Vec3 at, Vec3 size, Vec3 rotation = {}) {
        const Entity e = registry.create();
        registry.add(e, Transform{at, rotation, {1, 1, 1}});
        Collider3D collider;
        collider.size = size;
        registry.add(e, collider);
        return e;
    }
    // A large plate whose surface goes through 0, 0, 0.
    Entity floor(Vec3 rotation = {}) {
        const Vec3 normal = rotate(Quat::from_euler(rotation), {0, 1, 0});
        return box(normal * -0.5f, {100, 1, 100}, rotation);
    }
    Entity person(Vec3 at = {}, float yaw = 0, const std::string& animation = "idle") {
        const Entity e = registry.create();
        registry.add(e, Transform{at, {0, yaw, 0}, {1, 1, 1}});
        Animator animator;
        animator.animation = animation;
        registry.add(e, animator);
        return e;
    }
    static FootIK feet() {
        FootIK feet;
        feet.feet = {"foot_l", "foot_r"};
        feet.toes = {"ball_l", "ball_r"};
        return feet;
    }
    void step(int count = 1) {
        for (int i = 0; i < count; ++i) {
            store_previous_transforms(registry);
            physics.step(kStep);
            system.step(kStep);
            system.finish_step();
        }
    }
    Vec3 at(Entity e, const char* node) const {
        const std::optional<Pose> pose = system.node_world_pose(e, node);
        REQUIRE(pose);
        return pose->position;
    }
    Quat rotation(Entity e, const char* node) const { return system.node_world_pose(e, node)->rotation; }
    // Rotation from the rest pose, with the axes of the model.
    Quat turned(Entity e, const char* node) const { return rotation(e, node) * conjugate(axes(joint(node))); }
    // How high ankle and toes are above the ground below them, compared with the rest pose; along the normal.
    float above(Entity e, const char* node) const {
        const Vec3 p = at(e, node);
        const auto hit = physics.raycast(p + Vec3{0, 0.5f, 0}, p - Vec3{0, 1, 0});
        REQUIRE(hit);
        const float rest = joints()[static_cast<std::size_t>(joint(node))].at.y;
        return dot(p - hit->point, hit->normal) - rest;
    }
};

inline bool near(Vec3 a, Vec3 b, float limit = 1e-3f) { return length(a - b) <= limit; }

}  // namespace person

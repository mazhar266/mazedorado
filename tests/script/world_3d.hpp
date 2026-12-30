#pragma once
// World with a 3D scene: physics and animation of version 3, but no graphics card. Only with MAZE_ENABLE_3D.
#include "world.hpp"

#include <fstream>

#include "../support/glb_writer.hpp"
#include "maze/animation3d/animation_system.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/physics3d/physics_world.hpp"

namespace maze::test {

// Stands for MeshRenderer, which needs the renderer.
struct Model {
    AssetId model;
    bool operator==(const Model&) const = default;
};

class World3 : public World {
public:
    std::unique_ptr<PhysicsWorld3D> physics_3d;
    Json graphics = {{"shadow_distance", 60}};   // the real ones need the renderer
    std::unique_ptr<AnimationSystem3D> animations;

    explicit World3(ScriptConfig config = {}, const std::string& entities = "") : World(config) {
        register_physics3d_components(components);
        register_animation3d_components(components);
        components.add<Model>("Model").field("model", &Model::model, {.asset_type = "model"}).only_in(Dimension::Three);
        register_model_assets(assets);
        physics_3d = std::make_unique<PhysicsWorld3D>(registry, assets, jobs, Vec3{0.0f, -10.0f, 0.0f});
        animations = std::make_unique<AnimationSystem3D>(registry, assets, jobs, [](const Registry& r, Entity e) {
            const Model* m = r.try_get<Model>(e);
            return m != nullptr ? m->model : AssetId{};
        });
        scripts.reset();
        scripts = std::make_unique<ScriptSystem>(ScriptServices{*scenes, components, assets, input, *physics, *audio,
                                                                *saves, renderer, events, state, physics_3d.get(),
                                                                animations.get(), [this] { return graphics; },
                                                                [this](const Json& settings) -> Result<void> {
                                                                    if (settings.contains("glow"))
                                                                        return Error{"glow: unknown key"};
                                                                    graphics = settings;
                                                                    return {};
                                                                },
                                                                [](Vec3 p) -> std::optional<WaterPlace> {
                                                                    // A slope of water that ends at x = 10.
                                                                    if (p.x > 10) return std::nullopt;
                                                                    return WaterPlace{p.x * 0.5f, {-0.6f, 0.8f, 0},
                                                                                      {0, 0, 2}};
                                                                }},
                                                 config);
        load(entities);
    }
    ~World3() { scripts.reset(); }

    void load(const std::string& entities, const char* dimension = "3d") {
        const auto loaded = scenes->load_document(Json::parse(std::string(R"({"version": 2, "dimension": ")") +
                                                              dimension + R"(", "entities": [)" + entities + "]}"));
        REQUIRE_MESSAGE(loaded.ok(), (loaded.ok() ? "" : loaded.error()));
    }

    // models/body: hip with chest, and arm below the chest. "idle" is one pose, "walk" (1 s) moves the arm along x from 0
    // to 1 with the event "step" at 0.5, "wave" (0.5 s) moves it from 0 to 2.
    void add_model() {
        GlbWriter w;
        w.json["nodes"] = {{{"name", "hip"}, {"children", {1}}},
                           {{"name", "chest"}, {"children", {2}}},
                           {{"name", "arm"}, {"translation", {0, 1, 0}}}};
        const auto move = [&](const char* name, float seconds, float to) {
            const std::vector<float> times = seconds > 0 ? std::vector<float>{0, seconds} : std::vector<float>{0};
            std::vector<float> values{0, 1, 0};
            if (seconds > 0) values.insert(values.end(), {to, 1, 0});
            w.add("animations",
                  {{"name", name},
                   {"samplers", {{{"input", w.accessor("SCALAR", times)}, {"output", w.accessor("VEC3", values)}}}},
                   {"channels", {{{"sampler", 0}, {"target", {{"node", 2}, {"path", "translation"}}}}}}});
        };
        move("idle", 0, 0);
        move("walk", 1, 1);
        move("run", 0.5f, 1);
        move("wave", 0.5f, 2);
        move("jump", 0.5f, 1);
        const Bytes data = w.glb();
        std::ofstream(dir / "body.glb", std::ios::binary)
            .write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        const auto added = assets.add_entry({AssetId("models/body"), "model", "body.glb",
                                             Json::parse(R"({"events": {"walk": [{"time": 0.5, "name": "step"}]}})")});
        REQUIRE_MESSAGE(added.ok(), (added.ok() ? "" : added.error()));
        keep_ = assets.preload(AssetId("models/body"));
        assets.wait_all();
        REQUIRE(keep_->state == AssetState::Ready);
    }

    void step3(int count = 1) {  // in the order of docs/architecture.md
        const auto dt = static_cast<float>(state.step_seconds);
        for (int i = 0; i < count; ++i) {
            assets.update();
            if (scenes->update()) state.paused = false;
            input.begin_step();
            const bool paused = state.paused;
            if (!paused) {
                state.time += state.step_seconds;
                store_previous_transforms(registry);
            }
            scripts->update(dt);
            if (!paused && !state.paused) {
                registry.flush_destroyed();
                physics_3d->step(dt);
                scripts->dispatch_contacts_3d(physics_3d->contacts());
                animations->step(dt);
                scripts->dispatch_animations_3d(animations->events(), animations->finished());
            }
            scripts->late_update(dt);
            if (!paused && !state.paused) animations->finish_step();
            registry.flush_destroyed();
        }
    }

private:
    std::shared_ptr<const AssetSlot> keep_;
};

// A module for the tests in Lua.
inline const char* const kNear = R"(
    local function near(message, ...)
        local v = { ... }
        local n = #v // 2
        for i = 1, n do
            if not (math.abs(v[i] - v[i + n]) < 0.001) then
                error(message .. ": " .. table.concat(v, " "), 2)
            end
        end
    end
)";

}  // namespace maze::test

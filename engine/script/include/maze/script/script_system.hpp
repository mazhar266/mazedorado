#pragma once
// Lua 5.4 scripts. The Lua API is described in docs/lua-api.md. Main thread only.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/json.hpp"
#include "maze/core/math3d.hpp"
#include "maze/core/result.hpp"
#include "maze/ecs/entity.hpp"
#include "maze/render2d/animation.hpp"
#include "maze/render2d/renderer.hpp"

struct lua_State;

namespace maze {

class AnimationSystem3D;
class AssetManager;
class AudioSystem;
class ComponentRegistry;
class EventBus;
class Input;
class PhysicsWorld;
class PhysicsWorld3D;
class SaveStore;
class SceneManager;
struct AnimationEvent3D;
struct AnimationFinished3D;
struct ContactEvent;
struct ContactEvent3D;

struct Script {
    AssetId script;
    Json properties = Json::object();     // values that differ from the script's own `properties` table
    bool operator==(const Script&) const = default;
};

struct ScriptSource {
    std::string text;
};   // manifest type "script"

void register_script_components(ComponentRegistry& components);
void register_script_assets(AssetManager& assets);

// Shared with the runtime, which owns it. Scripts read all of it and may change the first group.
struct RuntimeState {
    bool paused = false;
    bool quit = false;
    bool show_colliders = false;
    bool fullscreen = false;              // the runtime changes the window after the step

    bool focused = true;                  // the window has the focus
    double time = 0.0;                    // seconds of steps since the scene started, without paused time
    double step_seconds = 1.0 / 60.0;
    double fps = 0.0;
    CameraView view;                      // of the last step; in 3D scenes, world and screen are the same here
    std::optional<View3D> view_3d;        // of the last step; empty in 2D scenes and without an active Camera3D
};

// The surface of water at a place, see World3D::water_at.
struct WaterPlace {
    float height = 0;  // y in the world
    Vec3 normal{0, 1, 0};
    Vec3 flow;  // metres per second
};

struct ScriptServices {
    SceneManager& scenes;
    const ComponentRegistry& components;
    AssetManager& assets;
    Input& input;
    PhysicsWorld& physics;
    AudioSystem& audio;
    SaveStore& saves;
    Renderer2D& renderer;
    EventBus& events;                     // the script system listens to AssetReloaded, SceneUnloading, SceneLoaded
    RuntimeState& state;
    PhysicsWorld3D* physics_3d = nullptr;  // both only in 3D projects
    AnimationSystem3D* animations_3d = nullptr;
    // World3D::graphics_settings and set_graphics_settings; empty in 2D projects.
    std::function<Json()> graphics_settings = {};
    std::function<Result<void>(const Json&)> set_graphics_settings = {};
    std::function<std::optional<WaterPlace>(Vec3)> water_at = {};
};

struct ScriptError {
    AssetId script;
    std::string entity;                   // name or "#index"; empty outside entity callbacks
    std::string message;                  // "scripts/player:12: attempt to ..." and the Lua call stack
};

struct ScriptConfig {
    double max_callback_seconds = 2.0;    // a callback that runs longer is stopped with an error
};

class ScriptSystem {
public:
    ScriptSystem(ScriptServices services, ScriptConfig config = {});
    ~ScriptSystem();
    ScriptSystem(const ScriptSystem&) = delete;
    ScriptSystem& operator=(const ScriptSystem&) = delete;

    // Runs the project's startup script once, before the first scene.
    Result<void> run_startup(AssetId script);

    // Called by the runtime in this order in each step, see docs/architecture.md. They respect state.paused.
    void update(float dt);                // new on_start calls, timers, on_update
    void dispatch_contacts(std::span<const ContactEvent> contacts);
    void dispatch_animations(std::span<const AnimationFinished> finished);
    // In 3D scenes instead of dispatch_contacts, and after dispatch_animations. Not in programs without 3D.
    void dispatch_contacts_3d(std::span<const ContactEvent3D> contacts);
    void dispatch_animations_3d(std::span<const AnimationEvent3D> events,
                                std::span<const AnimationFinished3D> finished);
    void late_update(float dt);

    // An error is logged and kept here. The entity's script stops until the file is reloaded; the game goes on.
    std::span<const ScriptError> errors() const;    // oldest first, at most 100
    std::uint64_t error_count() const;              // since construction
    void clear_errors();

    // Loads the file again. Instances keep their data and use the new functions. A file with an error changes
    // nothing. Called for AssetReloaded events.
    Result<void> reload(AssetId script);
    // Defaults from the script's `properties` table, for the editor. An empty object when it has none.
    Result<Json> script_properties(AssetId script);

    void reset();                         // new Lua state: forgets maze.state, modules, timers and handlers
    lua_State* state() const;             // for programs that add their own functions; replaced by reset()

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

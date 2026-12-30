#pragma once
// Owns all engine services and runs the frame. maze_player and the editor are thin programs around it.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "maze/core/json.hpp"
#include "maze/core/result.hpp"
#include "maze/render2d/renderer.hpp"
#include "maze/runtime/project.hpp"
#include "maze/runtime/systems3d.hpp"

union SDL_Event;

namespace maze {

class AssetManager;
class AudioSystem;
class ComponentRegistry;
class EventBus;
class Input;
class JobSystem;
class PhysicsWorld;
class Registry;
class SceneManager;
class ScriptSystem;
class Window;
struct RuntimeState;

enum class EngineMode {
    Edit,      // shows the scene; no scripts, physics or animation
    Play
};

struct EngineConfig {
    std::filesystem::path project_dir = {};
    EngineMode mode = EngineMode::Play;
    bool hot_reload = true;
    bool hidden_window = false;
    // Ignore real time: every frame is one step, and a step waits for all loading, so runs are repeatable. For tests.
    bool one_step_per_frame = false;
    // Draw only every n-th frame, or none with 0, for tests on computers without a fast graphics card. Everything else
    // happens as if all frames were drawn. A requested screenshot is always drawn.
    std::uint64_t draw_every = 1;
    std::uint64_t draw_from = UINT64_MAX;  // from this frame on, all are drawn; the first frame is 0
    unsigned worker_threads = 0;  // 0: as many as fit the machine
    AssetId start_scene = {};  // replaces the project's start scene when set
    std::optional<std::string> window_title = {};  // editor
    std::optional<Vec2> window_size = {};  // editor; does not change the virtual resolution
    std::optional<bool> fullscreen =
        {};  // instead of the project's setting. In edit mode the window never fills the screen
    // For a start in a visible window: when loading takes longer than so many seconds, a picture with a bar appears, and
    // the window answers the system. Nothing else happens before the first frame, as without it. Only 3D projects in
    // play mode; empty: never.
    std::optional<double> loading_picture = {};
    Json graphics = Json::object();  // wins over "graphics" of the project and over scripts; only for 3D projects
    Graphics3DFactory graphics_3d = {};  // for tests, instead of create_graphics_3d; used only by 3D projects
};

// Where a system added by a C++ program runs in a step.
enum class StepPhase { BeforeScripts, BeforePhysics, AfterPhysics };

class Engine {
public:
    // `setup` runs after the engine's own components and asset types are registered and before the project's
    // manifest and start scene are loaded: the place to register more of them.
    static Result<std::unique_ptr<Engine>> create(const EngineConfig& config,
                                                  const std::function<void(Engine&)>& setup = {});
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    bool frame();  // one whole frame. Returns false when the program should end
    void run();  // frame() until it returns false
    void quit();
    std::uint64_t frame_count() const;

    void add_system(StepPhase phase, std::string name, std::function<void(Registry&, float dt)> system);

    // Edit and play. play() keeps a copy of the scene and starts it from the beginning with a new Lua state;
    // stop() brings the copy back. Entity handles do not survive either call.
    EngineMode mode() const;
    Result<void> play();
    Result<void> stop();
    void set_paused(bool paused);
    void step_once();  // while paused: run one step in the next frame

    // Editor hooks.
    void set_event_hook(std::function<bool(const SDL_Event&)> hook);  // return true to hide it from the game
    void set_overlay(std::function<void()> overlay);  // draws after the scene, before present
    void set_scene_target(RenderTarget* target);  // nullptr: the window
    void set_view_override(std::optional<CameraView> view);  // instead of the scene's camera
    void set_view_override_3d(std::optional<View3D> view);  // the same for 3D scenes, made for the target's size

    // Saves the picture of the next frame as PNG.
    void request_screenshot(std::filesystem::path file);

    Project& project();
    Window& window();
    Input& input();
    Renderer2D& renderer();
    JobSystem& jobs();
    EventBus& events();
    AssetManager& assets();
    ComponentRegistry& components();
    SceneManager& scenes();
    Registry& registry();  // same as scenes().registry()
    PhysicsWorld& physics();
    World3D* world_3d();  // nullptr in 2D projects
    // For texts without a font, in 3D projects. nullptr in 2D projects: version 2.0 did not draw such texts.
    const Font* default_font() const;
    AudioSystem& audio();
    ScriptSystem& scripts();
    RuntimeState& state();

private:
    Engine();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

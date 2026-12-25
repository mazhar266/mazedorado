#pragma once
// Owns all engine services and runs the frame. maze_player and the editor are thin programs around it.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "maze/core/result.hpp"
#include "maze/render2d/renderer.hpp"
#include "maze/runtime/project.hpp"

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
    std::filesystem::path project_dir;
    EngineMode mode = EngineMode::Play;
    bool hot_reload = true;
    bool hidden_window = false;
    bool one_step_per_frame = false;                 // ignore real time: every frame is one step. For tests
    AssetId start_scene;                             // replaces the project's start scene when set
    std::optional<std::string> window_title;         // editor
    std::optional<Vec2> window_size;                 // editor; does not change the virtual resolution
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

    bool frame();                // one whole frame. Returns false when the program should end
    void run();                  // frame() until it returns false
    void quit();
    std::uint64_t frame_count() const;

    void add_system(StepPhase phase, std::string name, std::function<void(Registry&, float dt)> system);

    // Edit and play. play() keeps a copy of the scene and starts it from the beginning with a new Lua state;
    // stop() brings the copy back. Entity handles do not survive either call.
    EngineMode mode() const;
    Result<void> play();
    Result<void> stop();
    void set_paused(bool paused);
    void step_once();            // while paused: run one step in the next frame

    // Editor hooks.
    void set_event_hook(std::function<bool(const SDL_Event&)> hook);    // return true to hide it from the game
    void set_overlay(std::function<void()> overlay);                    // draws after the scene, before present
    void set_scene_target(RenderTarget* target);                        // nullptr: the window
    void set_view_override(std::optional<CameraView> view);             // instead of the scene's camera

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
    Registry& registry();        // same as scenes().registry()
    PhysicsWorld& physics();
    AudioSystem& audio();
    ScriptSystem& scripts();
    RuntimeState& state();

private:
    Engine();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

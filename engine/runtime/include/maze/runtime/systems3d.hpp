#pragma once
// What the engine needs from the 3D modules. The engine calls only these two classes, so it also builds without 3D
// (MAZE_ENABLE_3D=OFF), and tests can put in their own. The real ones are in src/systems3d.cpp.
//
// Only projects with "dimension": "3d" have them. SDL_Renderer and the 3D renderer cannot share a window, so the
// project decides once which of them draws everything; each scene decides whether the 3D world runs or Box2D.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "maze/core/json.hpp"
#include "maze/core/math3d.hpp"
#include "maze/core/result.hpp"
#include "maze/render2d/renderer.hpp"
#include "maze/script/script_system.hpp"

namespace maze {

class AnimationSystem3D;
class AssetManager;
class AudioSystem;
class ComponentRegistry;
class EventBus;
class JobSystem;
class PhysicsWorld3D;
class Registry;
class ScriptSystem;
class Window;
struct Project;

struct World3DServices {
    Registry& registry;   // the same object for the life of the engine
    AssetManager& assets;
    JobSystem& jobs;
    EventBus& events;
    const Project& project;
    Json graphics = Json::object();  // settings that win over the project's and those of scripts, see EngineConfig
    const AudioSystem* audio = nullptr;  // for faces that speak
};

struct Draw3D {
    std::optional<View3D> view;       // nothing: no camera, only the clear colour stays
    float alpha = 1.0f;               // FixedTimestep::alpha()
    bool show_colliders = false;
};

// Everything in a 3D scene that changes with the steps: physics, animation and the picture. Follows the registry; there
// is nothing in it while a 2D scene is loaded, and then no function but reset is called.
class World3D {
public:
    virtual ~World3D() = default;
    virtual void reset() = 0;  // back to the project's settings, such as gravity, before a game starts

    // In this order in each step, see docs/architecture.md. Not while the game is paused.
    virtual void step_physics(float dt) = 0;
    virtual void dispatch_contacts(ScriptSystem& scripts) = 0;
    virtual void step_animations(float dt) = 0;
    virtual void dispatch_animations(ScriptSystem& scripts) = 0;
    // After on_late_update: puts right what belongs to places in the world, such as feet, when a script has moved it.
    virtual void finish_step() {}
    // The component Water: its surface above or below this place, at the time of the last step.
    virtual std::optional<WaterPlace> water_at(Vec3) const { return std::nullopt; }

    virtual std::optional<View3D> camera_view(Vec2 viewport, float alpha) const = 0;
    // Draws into the current target of Graphics3D::renderer_2d, over the whole target. 2D drawing that follows lies on
    // top.
    virtual void draw(const Draw3D& draw) = 0;
    // Quality and other settings of the picture, with the keys of "graphics" in project.json. For scripts and menus; may
    // be called at any time and counts from the next frame on. set_ replaces all of them: a key that is missing has its
    // default again, so add keys to graphics_settings() to change only some. After an error nothing has changed.
    // They stay when the scene changes; reset() brings back those of the project.
    virtual Json graphics_settings() const { return Json::object(); }
    virtual Result<void> set_graphics_settings(const Json&) { return Error{"this world draws nothing"}; }
    // For ScriptServices.
    virtual PhysicsWorld3D* physics() { return nullptr; }
    virtual AnimationSystem3D* animations() { return nullptr; }
};

// The graphics card and the window's picture. Lives longer than all assets.
class Graphics3D {
public:
    virtual ~Graphics3D() = default;
    virtual Renderer2D& renderer_2d() = 0;  // draws 2D scenes, 2D elements in 3D scenes, and the editor
    virtual void register_components(ComponentRegistry& components) = 0;
    virtual void register_assets(AssetManager& assets) = 0;  // "model", "material", "image", ...
    virtual Result<std::unique_ptr<World3D>> create_world(const World3DServices& services) = 0;
    // At most so many frames per second make sense now; 0: showing the picture waits for the screen by itself. It does
    // not wait without vsync, or while the window is minimised, and the card would work for nothing.
    virtual double frame_limit() const { return 0.0; }
};

struct Graphics3DConfig {
    Window& window;
    JobSystem& jobs;
    RendererConfig renderer;
    bool hidden_window = false;  // draw without showing; must work without a display
};
// Fails with a message for the player of the game when the computer cannot run it. Must not crash.
using Graphics3DFactory = std::function<Result<std::unique_ptr<Graphics3D>>(const Graphics3DConfig&)>;

// The engine's own. Always fails in a program that was built without 3D.
// It draws without a window when it is hidden, or when SDL has no real one (SDL_VIDEODRIVER=dummy). Environment
// variables for developers: MAZE_GPU_VALIDATION=1 checks every call, and each mistake counts as an error in the log;
// MAZE_GPU_BACKEND=vulkan or d3d12; MAZE_GPU_ADAPTER takes the card with this text in its name.
Result<std::unique_ptr<Graphics3D>> create_graphics_3d(const Graphics3DConfig& config);

// Says what is wrong with "graphics" of project.json. A program that was built without 3D accepts every object, because
// it does not run the project anyway.
Result<void> check_graphics_settings(const Json& settings);

// --- What a program can ask about Engine::renderer(), in 2D projects too.

// False once the graphics card stopped working, for example because its driver was replaced or crashed. The reason is in
// the log. Nothing can be drawn any more: the program should save what it can and end.
bool graphics_working(const Renderer2D& renderer);

struct GraphicsInfo {
    std::string adapter;  // the name of the card; empty in 2D projects, because SDL does not tell it
    std::string backend;  // "Vulkan", "Direct3D 12", or the name of SDL's renderer
    std::uint64_t video_memory = 0;  // bytes, 0: not known
    bool software = false;  // drawn by the processor
    int width = 0;  // of the picture, in pixels
    int height = 0;
};
GraphicsInfo graphics_info(const Renderer2D& renderer);

struct GraphicsPass {
    std::string name;
    int depth = 0;  // 0: "frame", everything together. A pass contains the following ones with a larger depth
    double gpu_ms = 0.0;
    double cpu_ms = 0.0;  // recording the commands
};
struct GraphicsTimings {
    std::uint64_t frame = 0;  // 0: nothing measured
    std::vector<GraphicsPass> passes;
};
// Measures each pass from the next frame on. False if that is not possible: in 2D projects, and with some drivers.
bool measure_graphics(Renderer2D& renderer, bool on);
// Of the newest frame that the card has finished. That is one or two frames behind.
GraphicsTimings graphics_timings(const Renderer2D& renderer);

}  // namespace maze

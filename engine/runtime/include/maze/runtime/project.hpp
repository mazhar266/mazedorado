#pragma once
// project.json: everything that makes a folder a game. The format is in docs/architecture.md.
#include <filesystem>
#include <string>

#include "maze/audio/audio.hpp"
#include "maze/core/asset_id.hpp"
#include "maze/core/json.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/physics2d/physics_world.hpp"
#include "maze/platform/input.hpp"
#include "maze/render2d/renderer.hpp"

namespace maze {

struct ProjectWindow {
    int width = 1280;                // virtual resolution: the size of the screen in screen units
    int height = 720;
    // Only in 3D projects can it be Expand: then the screen can have more units than that on one side.
    ScreenFit fit = ScreenFit::Bars;
    float scale = 1.0f;              // window size = virtual resolution * scale
    bool resizable = true;
    bool fullscreen = false;
    bool vsync = true;
};

struct Project {
    std::filesystem::path dir;       // where project.json is
    std::string name;                // window title
    std::string id;                  // a-z 0-9 _ -, names the preference folder; do not change after release
    std::string organization = "mazedorado";
    std::string icon;                // PNG for the window, relative to dir; only in version 2; empty: the engine's
    ProjectWindow window;
    Color clear_color{0, 0, 0, 255};
    double step_hz = 60.0;
    std::string asset_manifest = "assets.json";
    AssetId start_scene;
    AssetId startup_script;          // may be empty
    PhysicsConfig physics;
    // 3D: the project uses the 3D renderer and can have scenes of both kinds. 2D: only 2D scenes, as in version 2.
    Dimension dimension = Dimension::Two;
    Vec3 gravity_3d{0.0f, -9.81f, 0.0f};  // metres per second squared
    // "graphics", only in 3D projects: an object with the keys that parse_render_settings_3d knows. Checked by load.
    Json graphics_3d = Json::object();
    AudioConfig audio;
    InputMap input;

    static Result<Project> load(const std::filesystem::path& dir);
    Json to_json() const;
    Result<void> save() const;
};

}  // namespace maze

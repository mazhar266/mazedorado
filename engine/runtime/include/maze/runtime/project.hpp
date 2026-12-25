#pragma once
// project.json: everything that makes a folder a game. The format is in docs/architecture.md.
#include <filesystem>
#include <string>

#include "maze/audio/audio.hpp"
#include "maze/core/asset_id.hpp"
#include "maze/core/json.hpp"
#include "maze/physics2d/physics_world.hpp"
#include "maze/platform/input.hpp"

namespace maze {

struct ProjectWindow {
    int width = 1280;                // virtual resolution: the size of the screen in screen units
    int height = 720;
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
    ProjectWindow window;
    Color clear_color{0, 0, 0, 255};
    double step_hz = 60.0;
    std::string asset_manifest = "assets.json";
    AssetId start_scene;
    AssetId startup_script;          // may be empty
    PhysicsConfig physics;
    AudioConfig audio;
    InputMap input;

    static Result<Project> load(const std::filesystem::path& dir);
    Json to_json() const;
    Result<void> save() const;
};

}  // namespace maze

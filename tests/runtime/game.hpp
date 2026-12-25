#pragma once
// A small project on disk for the engine and player tests.
#include <SDL3/SDL_stdinc.h>
#include <doctest/doctest.h>

#include <string>
#include <string_view>

#include "../support/temp_dir.hpp"
#include "maze/core/log.hpp"
#include "maze/core/path.hpp"

struct Game {
    TempDir dir;

    Game() {
        SDL_setenv_unsafe("MAZE_PREF_DIR", maze::path_to_utf8(dir / "pref").c_str(), 1);
        project("");
        dir.write("assets.json", R"({"version": 1, "assets": [
            {"id": "scenes/main", "type": "scene", "path": "main.json"},
            {"id": "scenes/other", "type": "scene", "path": "other.json"},
            {"id": "scripts/player", "type": "script", "path": "player.lua"},
            {"id": "scripts/startup", "type": "script", "path": "startup.lua"}]})");
        dir.write("main.json", R"({"version": 1, "entities": [{"name": "player", "components": {
            "Transform": {"position": [100, 50]}, "Shape": {"size": [20, 20], "color": [255, 0, 0]},
            "RigidBody": {"gravity_scale": 0}, "Collider": {"size": [20, 20]}, "Script": {"script": "scripts/player"}}}]})");
        dir.write("other.json", R"({"version": 1, "entities": [{"name": "other"}]})");
        script("");
        dir.write("startup.lua", "maze.state.started = (maze.state.started or 0) + 1");
    }
    ~Game() {
        SDL_unsetenv_unsafe("MAZE_PREF_DIR");
        (void)maze::log::configure({});
    }

    // `more` is JSON text for further keys, starting with a comma.
    void project(std::string_view more) const {
        dir.write("project.json",
                  std::string(R"({"version": 1, "name": "Test", "id": "test", "start_scene": "scenes/main",
            "window": {"width": 200, "height": 100}, "input": {"actions": {"fire": ["key:space", "pad:south"]},
            "axes": {"move_x": {"negative": ["key:left"], "positive": ["key:right"], "analog": ["pad:left_x"]}}})") +
                      std::string(more) + "}");
    }
    // Moves with the axis; `update` is added to on_update.
    void script(std::string_view update) const {
        dir.write("player.lua", std::string(R"(local Player = {}
            function Player:on_update(dt)
                self.entity:set_velocity(maze.input.axis("move_x") * 60, 0)
                )") + std::string(update) +
                                    "\nend\nreturn Player\n");
    }
    static bool logged(std::string_view text) {
        for (const auto& m : maze::log::recent())
            if (m.text.find(text) != std::string::npos) return true;
        return false;
    }
};

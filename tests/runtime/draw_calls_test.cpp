// The 2D renderer joins neighbours with the same texture into one batch. Losing that costs speed on every graphics card
// without changing a picture. Counting is exact on every machine, unlike measuring time.
#include <doctest/doctest.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <string>

#include "../support/temp_dir.hpp"
#include "maze/core/path.hpp"
#include "maze/render2d/renderer.hpp"
#include "maze/runtime/engine.hpp"

using namespace maze;

TEST_CASE("the samples need few draw calls") {
    const TempDir dir;
    SDL_setenv_unsafe("MAZE_PREF_DIR", path_to_utf8(dir.path()).c_str(), 1);
    // Version 2.0 needed 8, 9, 22, 12 and 5. The limits leave some room for new things in the samples.
    struct Level {
        std::string game;
        std::string scene;
        int draw_calls;  // the limit for each of the first 60 frames
    };
    for (const Level& level : {Level{"platformer", "scenes/level1", 12}, Level{"beat-them-up", "scenes/street", 13},
                               Level{"tank", "scenes/level2", 30}, Level{"rpg", "scenes/village", 17},
                               Level{"shooter", "scenes/arena", 9}}) {
        CAPTURE(level.game);
        EngineConfig config;
        config.project_dir = path_from_utf8(std::string(MAZE_SAMPLES_DIR) + "/" + level.game);
        config.start_scene = AssetId(level.scene);
        config.hidden_window = true;
        config.one_step_per_frame = true;
        config.hot_reload = false;
        auto engine = Engine::create(config);
        REQUIRE_MESSAGE(engine.ok(), (engine.ok() ? std::string() : engine.error()));
        int draw_calls = 0;
        for (int i = 0; i < 60; ++i) {
            REQUIRE(engine.value()->frame());
            draw_calls = std::max(draw_calls, engine.value()->renderer().stats().draw_calls);
        }
        CHECK(draw_calls > 0);
        CHECK(draw_calls <= level.draw_calls);
    }
    SDL_unsetenv_unsafe("MAZE_PREF_DIR");
}

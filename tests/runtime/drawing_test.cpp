// --draw-every: a game of version 2 runs the same without drawing. The same for 3D is in tests/renderer2d_gpu.
#include "../support/replay_states.hpp"
#include "../support/temp_dir.hpp"
#include "game.hpp"
#include "maze/platform/files.hpp"

using namespace maze;

TEST_CASE("a game of version 2 runs the same with less drawing, and without") {
    const TempDir pref;
    SDL_setenv_unsafe("MAZE_PREF_DIR", path_to_utf8(pref.path()).c_str(), 1);
    const std::filesystem::path sample =
        (path_from_utf8(MAZE_TEST_DATA_DIR) / "../../../samples/shooter").lexically_normal();
    const auto text = read_text(sample / "smoke.json");
    REQUIRE(text.ok());
    const Json input = Json::parse(text.value());
    const ReplayStates drawn = replay_states(sample, input, 600, 1);
    CHECK(drawn.frames.front() != drawn.frames.back());
    CHECK(drawn.script_errors == 0);
    check_same_states(drawn, replay_states(sample, input, 600, 0));
    check_same_states(drawn, replay_states(sample, input, 600, 7));
    SDL_unsetenv_unsafe("MAZE_PREF_DIR");
}

TEST_CASE_FIXTURE(Game, "a screenshot is drawn when nothing else is") {
    const auto picture = [&](std::uint64_t draw_every, std::uint64_t draw_from = UINT64_MAX) {
        EngineConfig config;
        config.project_dir = dir.path();
        config.hidden_window = true;
        config.one_step_per_frame = true;
        config.draw_every = draw_every;
        config.draw_from = draw_from;
        auto engine = Engine::create(config);
        REQUIRE(engine.ok());
        for (int i = 0; i < 5; ++i)
            engine.value()->frame();
        engine.value()->request_screenshot(dir / "p.png");
        engine.value()->frame();
        return dir.read("p.png");
    };
    const std::string all = picture(1);
    CHECK(all.size() > 100);
    CHECK(picture(0) == all);
    CHECK(picture(0, 3) == all);
}

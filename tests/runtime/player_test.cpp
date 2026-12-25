#include "maze/runtime/player.hpp"

#include <filesystem>

#include "game.hpp"

using maze::run_player;

namespace {
struct Fixture : Game {
    int run(std::vector<std::string> options) const {
        options.insert(options.begin(), {dir.path().string(), "--hidden", "--log", "warn"});
        return run_player(options);
    }
    std::string path(std::string_view name) const { return (dir / name).string(); }
};
}  // namespace

TEST_CASE_FIXTURE(Fixture, "a normal run") {
    CHECK(run({"--frames", "10", "--fixed", "--no-hot-reload"}) == 0);
    CHECK(run({"--frames", "5", "--scene", "scenes/other", "--strict"}) == 0);
    CHECK(run_player({"--help"}) == 0);
    CHECK(std::filesystem::exists(dir / "pref/mazedorado/test/log.txt"));
}

TEST_CASE_FIXTURE(Fixture, "wrong command lines") {
    CHECK(run_player({}) == 2);
    CHECK(run_player({"--fixed"}) == 2);
    for (const std::vector<std::string>& bad : std::vector<std::vector<std::string>>{{"--frames"},
                                                                                     {"--frames", "0"},
                                                                                     {"--frames", "-1"},
                                                                                     {"--frames", "5x"},
                                                                                     {"--what"},
                                                                                     {"second-folder"},
                                                                                     {"--log", "loud"},
                                                                                     {"--screenshot", "a.png"},
                                                                                     {"--scene", "Bad ID"},
                                                                                     {"--input", "missing.json"}}) {
        CAPTURE(bad[0]);
        CHECK(run(bad) == 2);
    }
}

TEST_CASE_FIXTURE(Fixture, "projects that do not start") {
    CHECK(run_player({path("nothing"), "--log", "error"}) == 1);
    CHECK(run({"--scene", "scenes/none", "--frames", "1"}) == 1);
}

TEST_CASE_FIXTURE(Fixture, "script errors") {
    script("if maze.time.now() > 0.1 then error('broken') end");
    CHECK(run({"--frames", "30", "--fixed"}) == 0);
    CHECK(run({"--frames", "30", "--fixed", "--strict"}) == 3);
    CHECK(run({"--frames", "3", "--fixed", "--strict"}) == 0);
}

TEST_CASE_FIXTURE(Fixture, "input replay") {
    script(R"(
        if maze.input.pressed("fire") then self.fired = (self.fired or 0) + 1 end
        self.steps = (self.steps or 0) + 1
        if self.steps == 50 then
            local x = self.entity:position()
            local mx, my = maze.input.mouse_screen()
            assert(self.fired == 1, "fired")
            assert(math.abs(x - 120) < 0.1, "x is " .. x)
            assert(mx == 40 and my == 30, "mouse")
        end)");
    dir.write("input.json",
              R"([{"frame": 25, "binding": "key:right", "value": 0}, {"frame": 5, "binding": "key:right", "value": 1},
        {"frame": 7, "binding": "pad:south", "value": 1}, {"frame": 9, "mouse": [40, 30]}])");
    CHECK(run({"--frames", "60", "--fixed", "--strict", "--input", path("input.json")}) == 0);
    CHECK(run({"--frames", "60", "--fixed", "--strict"}) == 3);  // the asserts are reached

    for (const char* bad :
         {"{}", "[5]", R"([{"frame": -1, "mouse": [0, 0]}])", R"([{"frame": 1}])",
          R"([{"frame": 1, "binding": "key:zz", "value": 1}])", R"([{"frame": 1, "binding": "key:a"}])",
          R"([{"frame": 1, "mouse": [1]}])", R"([{"frame": 1, "mouse": [1, 2], "x": 1}])", "["}) {
        CAPTURE(bad);
        dir.write("input.json", bad);
        CHECK(run({"--frames", "1", "--input", path("input.json")}) == 2);
    }
}

TEST_CASE_FIXTURE(Fixture, "screenshot of the last frame") {
    CHECK(run({"--frames", "10", "--fixed", "--screenshot", path("shot.png")}) == 0);
    CHECK(dir.read("shot.png").starts_with("\x89PNG"));
}

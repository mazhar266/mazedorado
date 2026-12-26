// The options --benchmark and --window of maze_player. 3D projects are measured in tests/renderer2d_gpu.
#include "../../engine/runtime/src/benchmark.hpp"

#include "game.hpp"
#include "maze/platform/files.hpp"
#include "maze/runtime/player.hpp"

using namespace maze;

TEST_CASE("benchmark: statistics") {
    std::vector<double> values;
    for (int i = 100; i >= 1; --i)
        values.push_back(i);
    const Json j = benchmark_statistics(values);
    CHECK(j["average"] == 50.5);
    CHECK(j["median"] == 50.0);
    CHECK(j["p95"] == 95.0);
    CHECK(j["p99"] == 99.0);
    CHECK(j["max"] == 100.0);
    CHECK(benchmark_statistics({2.0})["median"] == 2.0);
}

TEST_CASE("benchmark: parts have the names of what is around them") {
    BenchmarkParts parts;
    for (const double time : {1.0, 3.0}) {
        parts.add("frame", 0, 10 * time);
        parts.add("2D", 1, time);
        parts.add("3D", 1, 5 * time);
        parts.add("sky", 2, time);
        parts.add("2D", 1, time);  // twice in a frame: the sum
        if (time > 2.0) parts.add("window", 1, 7.0);
        parts.end_frame();
    }
    const Json j = parts.to_json();
    REQUIRE(j.size() == 5);
    CHECK(j[0]["name"] == "frame");
    CHECK(j[1]["name"] == "frame/2D");
    CHECK(j[1]["average"] == 4.0);
    CHECK(j[3]["name"] == "frame/3D/sky");
    CHECK(j[4]["name"] == "frame/window");
    CHECK(j[4]["frames"] == 1);
    CHECK(j[4]["max"] == 7.0);
}

TEST_CASE_FIXTURE(Game, "benchmark: a 2D project") {
    const auto run = [&](std::vector<std::string> options) {
        options.insert(options.begin(), {path_to_utf8(dir.path()), "--hidden", "--log", "warn"});
        return run_player(options);
    };
    const std::string file = path_to_utf8(dir / "result.json");
    CHECK(run({"--benchmark", file, "--frames", "20", "--window", "400x300"}) == 0);
    const Result<std::string> text = read_text(dir / "result.json");
    REQUIRE(text.ok());
    const Result<Json> json = parse_json(text.value(), file);
    REQUIRE(json.ok());
    const Json& j = json.value();
    CHECK(j["frames"] == 10);
    CHECK(j["resolution"] == Json({400, 300}));
    CHECK(j["frame_ms"]["median"] > 0.0);
    CHECK(j["cpu_ms"].size() > 3);
    CHECK(j["gpu_timing"] == false);
    CHECK(j["gpu_ms"].empty());
    CHECK(j["project"] == "test");

    CHECK(run({"--benchmark", path_to_utf8(dir.path()), "--frames", "2"}) == 1);
    for (const char* size : {"400", "x300", "400x", "0x10", "-4x3", "400x300x2", "99999x10"}) {
        CAPTURE(size);
        CHECK(run({"--window", size}) == 2);
    }
    CHECK(run({"--benchmark"}) == 2);
}

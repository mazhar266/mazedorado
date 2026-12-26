#pragma once
// maze_player --benchmark: collects the times of every frame and writes them as JSON. The format is in
// docs/architecture.md.
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "maze/core/json.hpp"
#include "maze/core/result.hpp"

namespace maze {

class Engine;

// Times of one part of the frame, one value per frame in which it ran.
struct BenchmarkPart {
    std::string name;  // with everything around it: "frame/draw/draw 3D"
    std::vector<double> milliseconds;
};

class BenchmarkParts {
public:
    // Between two calls of end_frame: the parts of one frame in order. `depth` 0 has nothing around it.
    void add(const std::string& name, int depth, double milliseconds);
    void end_frame();
    Json to_json() const;

private:
    std::vector<BenchmarkPart> parts_;  // in the order in which they came up first
    std::vector<double> frame_;         // the sum in this frame, by index in parts_; negative: did not run
    std::vector<std::string> open_;
};

// average, median, p95, p99 and max. `values` must not be empty.
Json benchmark_statistics(std::vector<double> values);

class Benchmark {
public:
    // The first 60 of `frames`, but at most half of them, are not measured: things are loaded and created then.
    Benchmark(Engine& engine, std::uint64_t frames);
    void frame_done();  // after each Engine::frame()
    Result<void> write(const std::filesystem::path& file) const;

private:
    Engine& engine_;
    std::uint64_t skip_ = 0;
    std::uint64_t frames_ = 0;
    std::uint64_t last_gpu_frame_ = 0;
    bool gpu_ = false;
    std::vector<double> total_;
    BenchmarkParts cpu_parts_, gpu_parts_, recording_parts_;
};

}  // namespace maze

#include "benchmark.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <numeric>

#include "maze/core/log.hpp"
#include "maze/core/path.hpp"
#include "maze/core/profiler.hpp"
#include "maze/platform/files.hpp"
#include "maze/runtime/engine.hpp"
#include "maze/scene/scene_manager.hpp"

namespace maze {
namespace {

constexpr std::uint64_t kWarmUp = 60;

double rounded(double milliseconds) { return std::round(milliseconds * 10000.0) / 10000.0; }

}  // namespace

Json benchmark_statistics(std::vector<double> values) {
    std::sort(values.begin(), values.end());
    // The smallest value that is not less than this part of all values.
    const auto percentile = [&](double part) {
        const auto rank = static_cast<std::size_t>(std::ceil(part * static_cast<double>(values.size())));
        return rounded(values[std::clamp<std::size_t>(rank, 1, values.size()) - 1]);
    };
    const double sum = std::accumulate(values.begin(), values.end(), 0.0);
    return {{"average", rounded(sum / static_cast<double>(values.size()))},
            {"median", percentile(0.5)},
            {"p95", percentile(0.95)},
            {"p99", percentile(0.99)},
            {"max", rounded(values.back())}};
}

void BenchmarkParts::add(const std::string& name, int depth, double milliseconds) {
    open_.resize(std::min(open_.size(), static_cast<std::size_t>(std::max(depth, 0))));
    const std::string path = open_.empty() ? name : open_.back() + "/" + name;
    open_.push_back(path);
    const auto found = std::find_if(parts_.begin(), parts_.end(), [&](const auto& p) { return p.name == path; });
    const auto index = static_cast<std::size_t>(found - parts_.begin());
    if (found == parts_.end()) {
        parts_.push_back({path, {}});
        frame_.push_back(-1.0);
    }
    frame_[index] = std::max(frame_[index], 0.0) + milliseconds;
}

void BenchmarkParts::end_frame() {
    for (std::size_t i = 0; i < parts_.size(); ++i) {
        if (frame_[i] >= 0.0) parts_[i].milliseconds.push_back(frame_[i]);
        frame_[i] = -1.0;
    }
    open_.clear();
}

Json BenchmarkParts::to_json() const {
    Json out = Json::array();
    for (const BenchmarkPart& part : parts_) {
        if (part.milliseconds.empty()) continue;
        Json j = benchmark_statistics(part.milliseconds);
        j["name"] = part.name;
        j["frames"] = part.milliseconds.size();
        out.push_back(std::move(j));
    }
    return out;
}

Benchmark::Benchmark(Engine& engine, std::uint64_t frames) : engine_(engine), skip_(std::min(kWarmUp, frames / 2)) {
    Profiler::instance().set_enabled(true);
    gpu_ = measure_graphics(engine.renderer(), true);
}

void Benchmark::frame_done() {
    const bool measure = engine_.frame_count() > skip_;
    if (gpu_) {
        // These belong to an earlier frame, so the first ones after the warm-up are still from it.
        const GraphicsTimings timings = graphics_timings(engine_.renderer());
        if (timings.frame != 0 && timings.frame != last_gpu_frame_) {
            last_gpu_frame_ = timings.frame;
            if (measure) {
                for (const GraphicsPass& pass : timings.passes) {
                    gpu_parts_.add(pass.name, pass.depth, pass.gpu_ms);
                    recording_parts_.add(pass.name, pass.depth, pass.cpu_ms);
                }
                gpu_parts_.end_frame();
                recording_parts_.end_frame();
            }
        }
    }
    if (!measure) return;
    ++frames_;
    const ProfileFrame& frame = Profiler::instance().last_frame();
    total_.push_back(frame.milliseconds);
    for (const ProfileEntry& entry : frame.entries)
        cpu_parts_.add(entry.name, entry.depth, entry.milliseconds);
    cpu_parts_.end_frame();
}

Result<void> Benchmark::write(const std::filesystem::path& file) const {
    if (total_.empty()) return Error{"the game ended before a frame was measured"};
    const GraphicsInfo graphics = graphics_info(engine_.renderer());
    const Json frame = benchmark_statistics(total_);
    const double average = frame["average"];
#ifdef NDEBUG
    const char* build = "release";
#else
    const char* build = "debug";
#endif
    const Json out = {{"version", 1},
                      {"engine", MAZE_VERSION},
                      {"build", build},
                      {"project", engine_.project().id},
                      {"scene", engine_.scenes().current().str()},
                      {"system", SDL_GetPlatform()},
                      {"processor_threads", SDL_GetNumLogicalCPUCores()},
                      {"adapter", graphics.adapter},
                      {"backend", graphics.backend},
                      {"software", graphics.software},
                      {"video_memory_mb", graphics.video_memory / (1024 * 1024)},
                      {"resolution", {graphics.width, graphics.height}},
                      {"frames", frames_},
                      {"frames_per_second", average > 0.0 ? rounded(1000.0 / average) : 0.0},
                      {"frame_ms", frame},
                      {"cpu_ms", cpu_parts_.to_json()},
                      {"gpu_timing", gpu_},
                      {"gpu_ms", gpu_parts_.to_json()},
                      {"gpu_recording_ms", recording_parts_.to_json()}};
    if (Result<void> written = write_text(file, out.dump(2) + "\n"); !written) return written;
    if (!gpu_) {
        log::info("benchmark: there are no times of the graphics card, gpu_ms is empty: {}",
                  engine_.project().dimension == Dimension::Three ? "this card or its driver cannot measure them"
                                                                  : "they are only measured in 3D projects");
    }
    log::info("benchmark: {:.2f} ms per frame, {:.0f} frames per second; saved as {}", average,
              out["frames_per_second"].get<double>(), path_to_utf8(file));
    return {};
}

}  // namespace maze

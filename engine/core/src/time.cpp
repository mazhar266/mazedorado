#include "maze/core/time.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace maze {

Clock::Clock() : start_(std::chrono::steady_clock::now()) {}

double Clock::elapsed() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
}

double Clock::restart() {
    const auto now = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(now - std::exchange(start_, now)).count();
}

FixedTimestep::FixedTimestep(double hz, int max_steps)
    : step_(1.0 / (hz > 0.0 ? hz : 60.0)), max_steps_(std::max(max_steps, 1)) {}

int FixedTimestep::advance(double frame_seconds) {
    accumulator_ += std::max(frame_seconds, 0.0);
    // The small number is for rounding: ten frames of 0.1 steps are one step.
    const double steps = std::floor(accumulator_ / step_ + 1e-9);
    accumulator_ = std::max(accumulator_ - steps * step_, 0.0);
    return static_cast<int>(std::min(steps, static_cast<double>(max_steps_)));
}

float FixedTimestep::alpha() const { return std::clamp(static_cast<float>(accumulator_ / step_), 0.0f, 1.0f); }

void FixedTimestep::reset() { accumulator_ = 0.0; }

}  // namespace maze

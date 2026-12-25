#pragma once
#include <chrono>

namespace maze {

// Measures real time between calls.
class Clock {
public:
    Clock();
    double restart();         // seconds since the last restart (or construction)
    double elapsed() const;

private:
    std::chrono::steady_clock::time_point start_;
};

// Turns variable frame times into a whole number of fixed logic steps.
class FixedTimestep {
public:
    explicit FixedTimestep(double hz = 60.0, int max_steps = 5);

    // Adds frame time and returns how many steps to run now. Time beyond max_steps is dropped,
    // so a slow frame slows the game down instead of freezing it.
    int advance(double frame_seconds);

    double step() const { return step_; }       // seconds per logic step
    float alpha() const;                        // 0..1, position between the last two steps
    void reset();                               // forget left over time, for example after loading

private:
    double step_;
    double accumulator_ = 0.0;
    int max_steps_;
};

}  // namespace maze

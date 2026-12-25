#include <doctest/doctest.h>

#include <chrono>
#include <thread>

#include "maze/core/profiler.hpp"
#include "maze/core/time.hpp"

using namespace maze;

namespace {
// Distance moved in ten seconds at 100 units per second, drawn at `fps` frames per second.
double distance(double fps) {
    FixedTimestep timestep(60.0);
    double position = 0.0;
    const int frames = static_cast<int>(10.0 * fps + 0.5);
    for (int i = 0; i < frames; ++i)
        for (int s = timestep.advance(1.0 / fps); s > 0; --s)
            position += 100.0 * timestep.step();
    return position;
}
}  // namespace

TEST_CASE("movement does not depend on the frame rate") {
    const double expected = distance(60.0);
    CHECK(expected == doctest::Approx(1000.0));
    for (double fps : {13.0, 30.0, 59.0, 61.0, 144.0, 1000.0})
        CHECK(distance(fps) == doctest::Approx(expected).epsilon(0.002));
}

TEST_CASE("fixed steps") {
    FixedTimestep t(10.0, 5);
    CHECK(t.step() == doctest::Approx(0.1));
    CHECK(t.advance(0.05) == 0);
    CHECK(t.alpha() == doctest::Approx(0.5));
    CHECK(t.advance(0.05) == 1);
    CHECK(t.alpha() == doctest::Approx(0.0));
    CHECK(t.advance(0.25) == 2);
    CHECK(t.advance(100.0) == 5);  // the rest of the time is dropped
    CHECK(t.advance(0.0) == 0);
    CHECK(t.advance(-1.0) == 0);
    t.advance(0.09);
    t.reset();
    CHECK(t.alpha() == 0.0f);
}

TEST_CASE("clock") {
    Clock clock;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    CHECK(clock.elapsed() >= 0.005);
    CHECK(clock.restart() >= 0.005);
    CHECK(clock.elapsed() < 5.0);
}

TEST_CASE("profiler scopes are nested and added up") {
    Profiler& profiler = Profiler::instance();
    { MAZE_PROFILE_SCOPE("outside a frame"); }
    profiler.begin_frame();
    for (int i = 0; i < 3; ++i) {
        MAZE_PROFILE_SCOPE("outer");
        MAZE_PROFILE_SCOPE("inner");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    { MAZE_PROFILE_SCOPE("inner"); }
    std::thread([] { MAZE_PROFILE_SCOPE("other thread"); }).join();
    profiler.end_frame();

    const ProfileFrame& frame = profiler.last_frame();
    REQUIRE(frame.entries.size() == 3);
    CHECK(frame.entries[0].name == "outer");
    CHECK(frame.entries[0].depth == 0);
    CHECK(frame.entries[0].calls == 3);
    CHECK(frame.entries[0].milliseconds >= 3.0);
    CHECK(frame.entries[1].name == "inner");
    CHECK(frame.entries[1].depth == 1);
    CHECK(frame.entries[1].milliseconds <= frame.entries[0].milliseconds);
    CHECK(frame.entries[2].name == "inner");
    CHECK(frame.entries[2].depth == 0);
    CHECK(frame.milliseconds >= frame.entries[0].milliseconds);
    CHECK(profiler.average_fps() > 0.0);
}

TEST_CASE("profiler history is limited, and it can be switched off") {
    Profiler& profiler = Profiler::instance();
    for (int i = 0; i < 300; ++i) {
        profiler.begin_frame();
        profiler.end_frame();
    }
    CHECK(profiler.frame_history().size() == 240);
    const auto index = profiler.last_frame().index;
    profiler.set_enabled(false);
    profiler.begin_frame();
    { MAZE_PROFILE_SCOPE("off"); }
    profiler.end_frame();
    CHECK(profiler.last_frame().index == index);
    profiler.set_enabled(true);
}

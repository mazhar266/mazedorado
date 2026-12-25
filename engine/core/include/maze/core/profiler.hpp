#pragma once
// CPU profiler: named, nested scopes measured per frame.
// { MAZE_PROFILE_SCOPE("physics"); world.step(dt); }
#include <cstdint>
#include <string>
#include <vector>

namespace maze {

struct ProfileEntry {
    std::string name;
    int depth = 0;                  // nesting level, for display as a tree in list order
    int calls = 0;
    double milliseconds = 0.0;      // total over all calls in the frame
};

struct ProfileFrame {
    std::uint64_t index = 0;
    double milliseconds = 0.0;
    std::vector<ProfileEntry> entries;
};

// Scopes are recorded on the main thread only; scopes on other threads are ignored.
class Profiler {
public:
    static Profiler& instance();

    void set_enabled(bool enabled);         // on by default; when off, scopes cost one check
    bool enabled() const;
    void begin_frame();
    void end_frame();
    const ProfileFrame& last_frame() const;
    std::vector<float> frame_history() const;   // milliseconds of up to 240 frames, oldest first
    double average_fps() const;                 // over the history, 0 when empty

    // `name` must be a string literal. Use the macro instead of calling these.
    void begin_scope(const char* name);
    void end_scope();

private:
    Profiler();
    ~Profiler();
    struct Impl;
    Impl* impl_;
};

class ProfileScope {
public:
    explicit ProfileScope(const char* name) { Profiler::instance().begin_scope(name); }
    ~ProfileScope() { Profiler::instance().end_scope(); }
    ProfileScope(const ProfileScope&) = delete;
    ProfileScope& operator=(const ProfileScope&) = delete;
};

}  // namespace maze

#define MAZE_PROFILE_JOIN2(a, b) a##b
#define MAZE_PROFILE_JOIN(a, b) MAZE_PROFILE_JOIN2(a, b)
#define MAZE_PROFILE_SCOPE(name) ::maze::ProfileScope MAZE_PROFILE_JOIN(maze_profile_scope_, __LINE__)(name)

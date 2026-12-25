#include "maze/core/log.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <deque>
#include <fstream>
#include <mutex>

#include "maze/core/path.hpp"

namespace maze::log {
namespace {

using SteadyClock = std::chrono::steady_clock;

struct State {
    std::mutex mutex;
    Config config;
    std::ofstream file;
    std::uintmax_t file_bytes = 0;
    std::deque<Message> messages;
    std::uint64_t sequence = 0;
    SteadyClock::time_point start = SteadyClock::now();
};

std::atomic<Level> g_level{Level::Info};

// Never destroyed, so threads and destructors may log while the program ends.
State& state() {
    static State* s = new State;
    return *s;
}
[[maybe_unused]] const State& g_start_the_clock = state();

const char* level_name(Level level) {
    switch (level) {
    case Level::Trace: return "trace";
    case Level::Debug: return "debug";
    case Level::Info: return "info";
    case Level::Warn: return "warn";
    case Level::Error: return "error";
    case Level::Off: break;
    }
    return "off";
}

std::filesystem::path old_path(const std::filesystem::path& file) {
    std::filesystem::path old = file;
    old += ".old";
    return old;
}

void write_file(State& s, const std::string& line) {
    if (!s.file.is_open()) return;
    if (s.file_bytes > 0 && s.file_bytes + line.size() > s.config.max_file_bytes) {
        s.file.close();
        std::error_code error;
        std::filesystem::rename(s.config.file, old_path(s.config.file), error);
        s.file.open(s.config.file, std::ios::binary | std::ios::trunc);
        s.file_bytes = 0;
    }
    s.file.write(line.data(), static_cast<std::streamsize>(line.size()));
    s.file.flush();
    s.file_bytes += line.size();
}

}  // namespace

Result<void> configure(Config config) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.config = std::move(config);
    g_level = s.config.level;
    while (s.messages.size() > s.config.max_messages)
        s.messages.pop_front();
    if (s.file.is_open()) s.file.close();
    s.file.clear();
    if (s.config.file.empty()) return {};

    std::error_code error;
    if (s.config.file.has_parent_path()) std::filesystem::create_directories(s.config.file.parent_path(), error);
    s.file.open(s.config.file, std::ios::binary | std::ios::app);
    if (!s.file.is_open()) return Error{std::format("cannot write the log file {}", path_to_utf8(s.config.file))};
    const std::uintmax_t size = std::filesystem::file_size(s.config.file, error);
    s.file_bytes = error ? 0 : size;
    return {};
}

void set_level(Level level) { g_level = level; }
Level level() { return g_level.load(std::memory_order_relaxed); }

void write(Level level, std::string_view text) {
    if (level == Level::Off || !enabled(level)) return;
    State& s = state();
    std::lock_guard lock(s.mutex);
    Message message;
    message.sequence = ++s.sequence;
    message.level = level;
    message.seconds = std::chrono::duration<double>(SteadyClock::now() - s.start).count();
    message.text = text;

    const std::string line = std::format("{:9.3f} [{}] {}\n", message.seconds, level_name(level), text);
    if (s.config.console) std::fwrite(line.data(), 1, line.size(), stderr);
    write_file(s, line);

    if (s.config.max_messages == 0) return;
    if (s.messages.size() >= s.config.max_messages) s.messages.pop_front();
    s.messages.push_back(std::move(message));
}

std::vector<Message> recent(std::uint64_t after) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    std::vector<Message> result;
    for (const Message& message : s.messages)
        if (message.sequence > after) result.push_back(message);
    return result;
}

}  // namespace maze::log

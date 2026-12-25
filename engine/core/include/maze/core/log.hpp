#pragma once
// Logging with levels and a size limit. Thread safe.
// log::info("loaded {} assets", count);
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "maze/core/result.hpp"

namespace maze::log {

enum class Level { Trace, Debug, Info, Warn, Error, Off };

struct Message {
    std::uint64_t sequence = 0;   // grows by one per message, starts at 1
    Level level = Level::Info;
    double seconds = 0.0;         // since program start
    std::string text;
};

struct Config {
    Level level = Level::Info;
    bool console = true;                      // stderr
    std::filesystem::path file = {};          // empty: no log file
    std::size_t max_file_bytes = 4u << 20;    // then renamed to <file>.old, replacing the last one
    std::size_t max_messages = 2000;          // kept in memory for recent()
};

// May be called again at any time. Logging works with the defaults before the first call.
Result<void> configure(Config config);
void set_level(Level level);
Level level();
inline bool enabled(Level l) { return l >= level(); }

void write(Level level, std::string_view text);
// Copies the messages in memory that are newer than `after`. For the editor console and tests.
std::vector<Message> recent(std::uint64_t after = 0);

template <class... A> void trace(std::format_string<A...> f, A&&... a) {
    if (enabled(Level::Trace)) write(Level::Trace, std::format(f, std::forward<A>(a)...));
}
template <class... A> void debug(std::format_string<A...> f, A&&... a) {
    if (enabled(Level::Debug)) write(Level::Debug, std::format(f, std::forward<A>(a)...));
}
template <class... A> void info(std::format_string<A...> f, A&&... a) {
    if (enabled(Level::Info)) write(Level::Info, std::format(f, std::forward<A>(a)...));
}
template <class... A> void warn(std::format_string<A...> f, A&&... a) {
    if (enabled(Level::Warn)) write(Level::Warn, std::format(f, std::forward<A>(a)...));
}
template <class... A> void error(std::format_string<A...> f, A&&... a) {
    if (enabled(Level::Error)) write(Level::Error, std::format(f, std::forward<A>(a)...));
}

}  // namespace maze::log

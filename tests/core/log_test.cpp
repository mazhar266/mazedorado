#include <doctest/doctest.h>

#include <filesystem>
#include <thread>
#include <vector>

#include "../support/temp_dir.hpp"
#include "maze/core/log.hpp"

using namespace maze;

namespace {
// Back to the defaults, without console output, at the end of a test.
struct RestoreLog {
    ~RestoreLog() { (void)log::configure({}); }
};
std::uint64_t last_sequence() {
    const auto all = log::recent();
    return all.empty() ? 0 : all.back().sequence;
}
}  // namespace

TEST_CASE("levels filter messages") {
    RestoreLog restore;
    REQUIRE(log::configure({.level = log::Level::Warn, .console = false}).ok());
    const auto before = last_sequence();
    log::info("hidden {}", 1);
    log::warn("shown {}", 2);
    log::error("shown {}", 3);
    log::write(log::Level::Debug, "hidden");
    const auto messages = log::recent(before);
    REQUIRE(messages.size() == 2);
    CHECK(messages[0].text == "shown 2");
    CHECK(messages[0].level == log::Level::Warn);
    CHECK(messages[1].sequence == messages[0].sequence + 1);
    log::set_level(log::Level::Off);
    log::error("hidden");
    CHECK(log::recent(before).size() == 2);
}

TEST_CASE("memory use is limited") {
    RestoreLog restore;
    REQUIRE(log::configure({.console = false, .max_messages = 10}).ok());
    for (int i = 0; i < 100; ++i)
        log::info("{}", i);
    const auto messages = log::recent();
    REQUIRE(messages.size() == 10);
    CHECK(messages.front().text == "90");
    CHECK(messages.back().text == "99");
}

TEST_CASE("the log file has a size limit") {
    RestoreLog restore;
    TempDir dir;
    const auto file = dir / "logs/log.txt";
    REQUIRE(log::configure({.console = false, .file = file, .max_file_bytes = 1000}).ok());
    for (int i = 0; i < 200; ++i)
        log::info("message number {}", i);
    REQUIRE(log::configure({.console = false}).ok());  // closes the file

    CHECK(std::filesystem::file_size(file) <= 1000);
    CHECK(std::filesystem::file_size(dir / "logs/log.txt.old") <= 1000);
    CHECK(dir.read("logs/log.txt").find("[info] message number 199\n") != std::string::npos);
    CHECK(std::distance(std::filesystem::directory_iterator(dir / "logs"), {}) == 2);

    // Goes on in the same file, and counts what is already there.
    REQUIRE(log::configure({.console = false, .file = file, .max_file_bytes = 1000}).ok());
    log::info("next run");
    const std::string text = dir.read("logs/log.txt");
    CHECK(text.find("next run") != std::string::npos);
    CHECK(text.size() <= 1000);
}

TEST_CASE("a log file that cannot be written is reported") {
    RestoreLog restore;
    TempDir dir;
    CHECK_FALSE(log::configure({.console = false, .file = dir.path()}).ok());
    log::info("still works");
}

TEST_CASE("many threads can log") {
    RestoreLog restore;
    REQUIRE(log::configure({.console = false, .max_messages = 10000}).ok());
    const auto before = last_sequence();
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t)
        threads.emplace_back([] {
            for (int i = 0; i < 500; ++i)
                log::info("{}", i);
        });
    for (auto& t : threads)
        t.join();
    CHECK(log::recent(before).size() == 2000);
}

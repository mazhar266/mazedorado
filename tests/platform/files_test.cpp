#include <doctest/doctest.h>

#include <atomic>
#include <filesystem>
#include <system_error>
#include <thread>
#include <vector>

#include <SDL3/SDL_stdinc.h>

#include "../support/temp_dir.hpp"
#include "maze/core/path.hpp"
#include "maze/platform/files.hpp"
#include "maze/platform/save_store.hpp"

using namespace maze;
namespace fs = std::filesystem;

TEST_CASE("files are written completely and read back") {
    TempDir dir;
    const std::string text("line\r\n\0end", 10);
    REQUIRE(write_text(dir / "a/b/file.txt", text).ok());
    CHECK(read_text(dir / "a/b/file.txt").value() == text);
    CHECK(read_bytes(dir / "a/b/file.txt").value().size() == 10);
    REQUIRE(write_text(dir / "a/b/file.txt", "").ok());
    CHECK(read_text(dir / "a/b/file.txt").value().empty());
    // No temporary file is left.
    CHECK(std::distance(fs::directory_iterator(dir / "a/b"), {}) == 1);
}

TEST_CASE("file errors name the file") {
    TempDir dir;
    CHECK(read_text(dir / "missing.txt").error().find("missing.txt") != std::string::npos);
    CHECK_FALSE(read_bytes(dir.path()).ok());
    dir.write("file", "x");
    CHECK_FALSE(write_text(dir / "file/below.txt", "x").ok());
    fs::create_directories(dir / "folder/full");
    CHECK_FALSE(write_text(dir / "folder", "x").ok());
    CHECK(std::distance(fs::directory_iterator(dir.path()), {}) == 2);
}

TEST_CASE("many threads write the same file") {
    TempDir dir;
    std::vector<std::thread> threads;
    std::atomic<int> failed{0};
    for (int t = 0; t < 4; ++t)
        threads.emplace_back([&, t] {
            for (int i = 0; i < 50; ++i)
                if (!write_text(dir / "file", std::string(5000, static_cast<char>('a' + t)))) ++failed;
        });
    for (auto& t : threads)
        t.join();
#ifndef _WIN32  // Windows can refuse to replace a file at the moment another thread does it
    CHECK(failed == 0);
#endif
    const std::string text = read_text(dir / "file").value();
    CHECK(text == std::string(5000, text.at(0)));
}

TEST_CASE("join_inside keeps paths in their folder") {
    TempDir dir;
    dir.write("game/images/a.png", "x");
    dir.write("game-data/secret", "x");
    const fs::path root = dir / "game";
    CHECK(join_inside(root, "images/a.png").value() == root / "images/a.png");
    CHECK(join_inside(root, "not/there/yet.png").ok());
    CHECK(join_inside(root, "images/../images/a.png").ok());
    CHECK(join_inside(root, "..file").ok());
    for (const char* bad : {"", "..", "../game-data/secret", "images/../../game-data/secret", "/etc/passwd",
                            "..\\secret", "images\\a.png", "not/../../there"}) {
        CAPTURE(bad);
        CHECK_FALSE(join_inside(root, bad).ok());
    }

    std::error_code error;
    fs::create_directory_symlink(dir / "game-data", root / "link", error);
    if (!error) CHECK_FALSE(join_inside(root, "link/secret").ok());
    fs::create_directory_symlink(root / "images", root / "inner", error);
    if (!error) CHECK(join_inside(root, "inner/a.png").ok());
}

TEST_CASE("join_inside with a relative root") {
    CHECK(join_inside(".", "a/b").ok());
    CHECK(join_inside("some-game/", "a/b").ok());
    CHECK_FALSE(join_inside(".", "../b").ok());
}

TEST_CASE("folders of the program") {
    CHECK(fs::is_directory(executable_dir()));
    TempDir dir;
    const std::string pref = path_to_utf8(dir.path());
    SDL_setenv_unsafe("MAZE_PREF_DIR", pref.c_str(), 1);
    const Result<fs::path> result = preference_dir("org", "my-game");
    REQUIRE(result.ok());
    CHECK(result.value() == dir / "org/my-game");
    CHECK(fs::is_directory(result.value()));
    for (const char* bad : {"", "..", "a/b", "a\\b", "c:"})
        CHECK_FALSE(preference_dir("org", bad).ok());
    SDL_unsetenv_unsafe("MAZE_PREF_DIR");
}

TEST_CASE("save slots") {
    TempDir dir;
    SaveStore store(dir / "saves");
    CHECK(store.list().empty());
    CHECK_FALSE(fs::exists(dir / "saves"));
    CHECK_FALSE(store.read("slot1").value().has_value());
    REQUIRE(store.write("slot1", "{\"a\":1}").ok());
    REQUIRE(store.write("Auto_save-2", "{}").ok());
    CHECK(store.exists("slot1"));
    CHECK(store.read("slot1").value() == "{\"a\":1}");
    CHECK(fs::is_regular_file(dir / "saves/slot1.json"));
    dir.write("saves/notes.txt", "x");
    dir.write("saves/not a slot.json", "x");
    CHECK(store.list() == std::vector<std::string>{"Auto_save-2", "slot1"});
    REQUIRE(store.remove("slot1").ok());
    REQUIRE(store.remove("slot1").ok());
    CHECK_FALSE(store.exists("slot1"));
}

TEST_CASE("slot names cannot leave the folder") {
    TempDir dir;
    dir.write("secret.json", "x");
    SaveStore store(dir / "saves");
    REQUIRE(store.write("ok", "{}").ok());
    CHECK(SaveStore::is_valid_slot(std::string(64, 'a')));
    for (const std::string& bad : {std::string(), std::string("../secret"), std::string("/etc/x"), std::string("a.b"),
                                   std::string("a b"), std::string("a\\b"), std::string("a\0b", 3),
                                   std::string(65, 'a'), std::string("\xC3\xA4"), std::string("c:x")}) {
        CAPTURE(bad);
        CHECK_FALSE(SaveStore::is_valid_slot(bad));
        CHECK_FALSE(store.write(bad, "x").ok());
        CHECK_FALSE(store.read(bad).ok());
        CHECK_FALSE(store.remove(bad).ok());
        CHECK_FALSE(store.exists(bad));
    }
    CHECK(dir.read("secret.json") == "x");
}

TEST_CASE("Windows device names are not slot names on any system") {
    TempDir dir;
    SaveStore store(dir / "saves");
    for (const char* bad : {"CON", "con", "Prn", "AUX", "nul", "COM1", "com9", "LPT1", "lpt9"}) {
        CAPTURE(bad);
        CHECK_FALSE(SaveStore::is_valid_slot(bad));
        CHECK_FALSE(store.write(bad, "{}").ok());
        CHECK_FALSE(store.read(bad).ok());
    }
    CHECK_FALSE(std::filesystem::exists(dir / "saves"));
    for (const char* good : {"CON1", "console", "COM", "COM0", "COM10", "LPT", "nul_", "auxiliary"}) {
        CAPTURE(good);
        CHECK(store.write(good, "{}").ok());
        CHECK(store.exists(good));
    }
}

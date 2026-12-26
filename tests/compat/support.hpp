#pragma once
// Helpers for the compatibility tests. The data in tests/compat and the files in tests/compat/expected were made
// with version 2.0. They describe what games rely on: a difference is a mistake in the engine, not in the files.
#include <doctest/doctest.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "../support/temp_dir.hpp"
#include "maze/core/json.hpp"
#include "maze/core/path.hpp"
#include "maze/runtime/engine.hpp"

namespace compat {

#define REQUIRE_OK(expression)                                                                                         \
    do {                                                                                                               \
        const auto& maze_result = (expression);                                                                        \
        INFO((maze_result.ok() ? std::string() : maze_result.error()));                                                \
        REQUIRE(maze_result.ok());                                                                                     \
    } while (false)

std::filesystem::path data_dir();     // tests/compat
std::filesystem::path samples_dir();
std::vector<std::filesystem::path> sample_projects();  // the folders of the five games of version 2.0

maze::Json read_json(const std::filesystem::path& file);

// Compares with tests/compat/expected/<name>.json and lists every difference. With MAZE_COMPAT_RECORD=<folder> the
// file is written there instead: only for new test data, and only with the code of version 2.0.
bool recording();
void check_expected(const std::string& name, const maze::Json& actual);
// One line per difference: "/entities/0/name: ...". Integers and floats with the same value are the same.
std::vector<std::string> differences(const maze::Json& expected, const maze::Json& actual);
std::string joined(const std::vector<std::string>& lines);

// Everything a scene or prefab names must exist in version 2.0, or version 2 could not read the file any more.
// `components` is expected/components.json. Returns one line per problem.
std::vector<std::string> not_in_version_1(const maze::Json& scene_or_prefab, const maze::Json& components);

// The project in edit mode with a hidden window.
std::unique_ptr<maze::Engine> open_project(const std::filesystem::path& dir);

// Saved games and logs go to an empty folder.
class PrefDir {
public:
    PrefDir();
    ~PrefDir();

private:
    TempDir dir_;
};

}  // namespace compat

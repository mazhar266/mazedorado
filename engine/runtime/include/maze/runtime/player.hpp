#pragma once
// The maze_player program as a function, so that tests can run it too.
#include <filesystem>
#include <string>
#include <vector>

namespace maze {

// `arguments` without the program name. The options and exit codes are in docs/architecture.md.
int run_player(const std::vector<std::string>& arguments);

// What runs when no project folder is given: the folder of the program if it has a project.json, else `game` in it.
// Empty if there is neither.
std::filesystem::path game_beside(const std::filesystem::path& program_dir);

}  // namespace maze

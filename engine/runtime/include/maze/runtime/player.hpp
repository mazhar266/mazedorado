#pragma once
// The maze_player program as a function, so that tests can run it too.
#include <string>
#include <vector>

namespace maze {

// `arguments` without the program name. The options and exit codes are in docs/architecture.md.
int run_player(const std::vector<std::string>& arguments);

}  // namespace maze

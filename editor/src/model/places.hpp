#pragma once
// Where the things that come with the editor are: beside the program in a package, or further up in the source tree.
#include <filesystem>
#include <string>
#include <vector>

#include "maze/ecs/component_registry.hpp"

namespace maze::editor {

inline constexpr const char* kDocsUrl = "https://github.com/mazhar266/mazedorado/tree/HEAD/docs";

// Looks in `start` and the folders above it. Empty when there is none.
std::filesystem::path find_samples(const std::filesystem::path& start);  // the folder `samples` with projects in it
std::filesystem::path find_docs(const std::filesystem::path& start);  // the folder `docs` with editor.md

struct ProjectEntry {
    std::filesystem::path dir;
    std::string name;  // of the game, or of the folder if project.json cannot be read
    Dimension dimension = Dimension::Two;
    bool exists = true;  // there is a project.json
};
ProjectEntry describe_project(const std::filesystem::path& dir);
std::vector<ProjectEntry> projects_in(const std::filesystem::path& folder);  // by name

}  // namespace maze::editor

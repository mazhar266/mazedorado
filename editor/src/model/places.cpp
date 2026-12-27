#include "model/places.hpp"

#include <algorithm>
#include <system_error>

#include "maze/core/json.hpp"
#include "maze/core/path.hpp"
#include "maze/platform/files.hpp"
#include "maze/scene/scene.hpp"
#include "model/project_files.hpp"

namespace fs = std::filesystem;

namespace maze::editor {

namespace {

template <class F> fs::path look_upwards(const fs::path& start, const char* name, F&& accepted) {
    std::error_code error;
    fs::path folder = fs::absolute(start, error).lexically_normal();
    for (int level = 0; level < 6; ++level) {  // <source>/build/<preset>/bin is three levels down
        if (const fs::path found = folder / name; accepted(found)) return found;
        const fs::path above = folder.parent_path();
        if (above == folder) break;
        folder = above;
    }
    return {};
}

}  // namespace

fs::path find_samples(const fs::path& start) {
    return look_upwards(start, "samples", [](const fs::path& folder) { return is_project(folder / "platformer"); });
}

fs::path find_docs(const fs::path& start) {
    return look_upwards(start, "docs", [](const fs::path& folder) {
        std::error_code error;
        return fs::is_regular_file(folder / "editor.md", error);
    });
}

ProjectEntry describe_project(const fs::path& dir) {
    ProjectEntry entry;
    entry.dir = dir;
    entry.exists = is_project(dir);
    entry.name = path_to_utf8(dir.has_filename() ? dir.filename() : dir.parent_path().filename());
    if (!entry.exists) return entry;
    const Result<std::string> text = read_text(dir / "project.json");
    const Result<Json> json = text ? parse_json(text.value(), "project.json") : Result<Json>(Error{text.error()});
    if (!json || !json.value().is_object()) return entry;
    const auto string = [&](const char* key) {
        const auto it = json.value().find(key);
        return it != json.value().end() && it->is_string() ? it->get<std::string>() : std::string();
    };
    if (const std::string name = string("name"); !name.empty()) entry.name = name;
    if (string("dimension") == to_string(Dimension::Three)) entry.dimension = Dimension::Three;
    return entry;
}

std::vector<ProjectEntry> projects_in(const fs::path& folder) {
    std::vector<ProjectEntry> found;
    std::error_code error;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
        if (is_project(it->path())) found.push_back(describe_project(it->path()));
    // 3D first: that is what most people want to see.
    std::sort(found.begin(), found.end(), [](const ProjectEntry& a, const ProjectEntry& b) {
        return a.dimension != b.dimension ? a.dimension == Dimension::Three : a.name < b.name;
    });
    return found;
}

}  // namespace maze::editor

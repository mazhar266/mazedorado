#include "support.hpp"

#include <SDL3/SDL_stdinc.h>

#include <algorithm>

#include "maze/platform/files.hpp"

using namespace maze;
namespace fs = std::filesystem;

namespace compat {
namespace {

void compare(const Json& expected, const Json& actual, const std::string& place, std::vector<std::string>& out) {
    if (expected == actual) return;
    const std::string where = place.empty() ? "/" : place;
    if (expected.is_object() && actual.is_object()) {
        for (const auto& [key, value] : expected.items()) {
            if (const auto it = actual.find(key); it != actual.end())
                compare(value, *it, place + "/" + key, out);
            else
                out.push_back(place + "/" + key + ": is missing, expected " + value.dump());
        }
        for (const auto& [key, value] : actual.items())
            if (!expected.contains(key)) out.push_back(place + "/" + key + ": is new, " + value.dump());
    } else if (expected.is_array() && actual.is_array() && expected.size() == actual.size()) {
        for (std::size_t i = 0; i < expected.size(); ++i)
            compare(expected[i], actual[i], place + "/" + std::to_string(i), out);
    } else {
        out.push_back(where + ": expected " + expected.dump() + ", got " + actual.dump());
    }
}

void check_entity(const Json& entity, const Json& components, const std::string& place, bool prefab,
                  std::vector<std::string>& out) {
    for (const auto& [key, value] : entity.items())
        if (key != "name" && key != "tags" && key != "components" && key != (prefab ? "version" : "prefab"))
            out.push_back(place + "/" + key + ": unknown key");
    const auto list = entity.find("components");
    if (list == entity.end()) return;
    for (const auto& [name, fields] : list->items()) {
        const auto known = components.find(name);
        if (known == components.end()) {
            out.push_back(place + "/" + name + ": unknown component");
            continue;
        }
        if (fields.is_null()) continue;
        for (const auto& [field, value] : fields.items()) {
            const auto it = known->find(field);
            if (it == known->end())
                out.push_back(place + "/" + name + "/" + field + ": unknown field");
            else if (it->contains("values") &&
                     std::find(it->at("values").begin(), it->at("values").end(), value) == it->at("values").end())
                out.push_back(place + "/" + name + "/" + field + ": unknown value " + value.dump());
        }
    }
}

}  // namespace

fs::path data_dir() { return path_from_utf8(MAZE_COMPAT_DIR); }
fs::path samples_dir() { return path_from_utf8(MAZE_SAMPLES_DIR); }

std::vector<fs::path> sample_projects() {
    // By name, so that a game of version 2.0 can neither disappear nor become a version 2 file without notice. Newer
    // samples are not part of the promise.
    std::vector<fs::path> result;
    for (const char* name : {"beat-them-up", "platformer", "rpg", "shooter", "tank"}) {
        result.push_back(samples_dir() / name);
        CAPTURE(name);
        REQUIRE(read_json(result.back() / "project.json").value("version", 0) == 1);
    }
    return result;
}

Json read_json(const fs::path& file) {
    Result<std::string> text = read_text(file);
    REQUIRE_OK(text);
    Result<Json> json = parse_json(text.value(), path_to_utf8(file));
    REQUIRE_OK(json);
    return std::move(json).value();
}

bool recording() {
    const char* dir = SDL_getenv("MAZE_COMPAT_RECORD");
    return dir && *dir;
}

void check_expected(const std::string& name, const Json& actual) {
    const fs::path file = path_from_utf8(name + ".json");
    if (recording()) {
        REQUIRE_OK(write_text(path_from_utf8(SDL_getenv("MAZE_COMPAT_RECORD")) / file, format_json(actual)));
        return;
    }
    const std::vector<std::string> found = differences(read_json(data_dir() / "expected" / file), actual);
    CHECK_MESSAGE(found.empty(), name << " is not as in version 2.0:" << joined(found));
}

std::vector<std::string> differences(const Json& expected, const Json& actual) {
    std::vector<std::string> out;
    compare(expected, actual, "", out);
    return out;
}

std::string joined(const std::vector<std::string>& lines) {
    std::string text;
    for (std::size_t i = 0; i < lines.size() && i < 20; ++i)
        text += "\n  " + lines[i];
    if (lines.size() > 20) text += "\n  and " + std::to_string(lines.size() - 20) + " more";
    return text;
}

std::vector<std::string> not_in_version_1(const Json& document, const Json& components) {
    std::vector<std::string> out;
    if (document.value("version", Json()) != 1) out.push_back("/version: expected 1");
    const auto entities = document.find("entities");
    if (entities == document.end()) {
        check_entity(document, components, "", true, out);
        return out;
    }
    for (const auto& [key, value] : document.items())
        if (key != "version" && key != "preload" && key != "entities") out.push_back("/" + key + ": unknown key");
    for (std::size_t i = 0; i < entities->size(); ++i)
        check_entity((*entities)[i], components, "/entities/" + std::to_string(i), false, out);
    return out;
}

std::unique_ptr<Engine> open_project(const fs::path& dir) {
    EngineConfig config;
    config.project_dir = dir;
    config.mode = EngineMode::Edit;
    config.hot_reload = false;
    config.hidden_window = true;
    config.one_step_per_frame = true;
    Result<std::unique_ptr<Engine>> engine = Engine::create(config);
    REQUIRE_OK(engine);
    return std::move(engine).value();
}

PrefDir::PrefDir() { SDL_setenv_unsafe("MAZE_PREF_DIR", path_to_utf8(dir_.path()).c_str(), 1); }
PrefDir::~PrefDir() { SDL_unsetenv_unsafe("MAZE_PREF_DIR"); }

}  // namespace compat

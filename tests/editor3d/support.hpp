#pragma once
// For tests of the editor with 3D scenes. They draw with the graphics card of the computer, or with a software driver.
#include <doctest/doctest.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "../support/glb_writer.hpp"
#include "maze/core/json.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/platform/files.hpp"
#include "maze/render2d/renderer.hpp"
#include "model/project_files.hpp"
#include "model/session.hpp"
#include "ui/app.hpp"

namespace maze::editor {

#define REQUIRE_OK(expression)                                                                                         \
    do {                                                                                                               \
        const auto& maze_result = (expression);                                                                        \
        INFO((maze_result.ok() ? "" : maze_result.error()));                                                           \
        REQUIRE(maze_result.ok());                                                                                     \
    } while (false)

// False when this computer cannot draw in 3D: then the test must return. The build servers ask for a failure instead.
bool has_card();

class TempDir {
public:
    explicit TempDir(const std::string& name);
    ~TempDir();
    const std::filesystem::path& path() const { return path_; }
    std::filesystem::path write(const std::string& file, const std::string& text) const;

private:
    std::filesystem::path path_;
};

Json read_json(const std::filesystem::path& file);
// A figure with the materials "shirt" and "skin", the node "arm", and the animation "wave" of one second.
void write_robot(const std::filesystem::path& file);
// The folder "game" with a new 3D project.
std::filesystem::path new_game(const TempDir& dir);
std::unique_ptr<EditorSession> open_session(const std::filesystem::path& game);
const EntityTemplate& kind(const std::string& label);

// Runs the editor with scripted input. `project` may be empty: the start screen. Errors in the log are failures; the
// graphics card's own checks are written there too. Software drivers are slow, so most frames are not drawn.
int run_app(const std::filesystem::path& project, const TempDir& dir, const std::string& steps, int draw_every = 25);
int run_player(std::vector<std::string> arguments);

struct Errors {  // in the log, since the object was made
    std::uint64_t start;
    Errors();
    std::string text() const;
};

}  // namespace maze::editor

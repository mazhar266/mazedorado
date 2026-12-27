#pragma once
// Drives the editor without a person: mouse, keyboard, menu commands and checks from a JSON file.
// The steps are listed in docs/editor.md.
#include <cstddef>
#include <filesystem>
#include <string>

#include "maze/core/json.hpp"
#include "maze/core/math.hpp"

namespace maze::editor {

class EditorSession;
class EditorUi;

class ScriptedInput {
public:
    static Result<ScriptedInput> load(const std::filesystem::path& file);
    explicit ScriptedInput(Json steps) : steps_(std::move(steps)) {}

    // Once per frame, between the start of the ImGui frame and drawing. An error names the step.
    // On the start screen both pointers are null; only steps that need no project work there.
    Result<void> run_step(EditorSession* session, EditorUi* ui);
    // Sets the mouse position and the length of the frame. Before ImGui starts the frame.
    void before_frame() const;
    bool finished() const { return next_ >= steps_.size() && wait_ == 0; }

private:
    Result<void> run(const Json& step, EditorSession* session, EditorUi* ui);
    Result<void> run_in_project(const Json& step, EditorSession& session, EditorUi& ui);
    Result<void> run_command(const std::string& name, const Json& step, EditorSession& session, EditorUi& ui);
    Result<void> check(const Json& expected, EditorSession& session, const EditorUi& ui);

    Json steps_;
    std::size_t next_ = 0;
    std::size_t part_ = 0;  // some steps take several frames
    int wait_ = 0;
    Vec2 mouse_{-1000.0f, -1000.0f};
};

}  // namespace maze::editor

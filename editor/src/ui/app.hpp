#pragma once
// The editor program: the start screen, the open project and the main loop.
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/json.hpp"
#include "maze/core/result.hpp"
#include "maze/render2d/renderer.hpp"
#include "model/places.hpp"
#include "model/project_files.hpp"
#include "ui/file_browser.hpp"

union SDL_Event;

namespace maze {
class Input;
class Window;
}  // namespace maze

namespace maze::editor {

class EditorSession;
class EditorUi;
class ImGuiLayer;
class ScriptedInput;

struct AppOptions {
    std::filesystem::path project;     // empty: start screen
    std::vector<std::filesystem::path> fonts;  // more fonts for the panels
    AssetId scene;
    std::optional<std::uint64_t> frames;   // stop after this many
    std::filesystem::path screenshot;      // of the last frame
    std::filesystem::path settings;        // folder for settings; empty: the user's, or none with a script
    std::filesystem::path script;          // scripted input, see docs/editor.md
    std::uint64_t draw_every = 1;          // draw only some frames, for tests; 0: only screenshots
    bool hidden = false;
    int width = 1440;
    int height = 860;
};

// Program arguments without the program name. The error is the text to print.
Result<AppOptions> parse_options(const std::vector<std::string>& arguments);
std::string usage();

class App {
public:
    explicit App(AppOptions options);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    // Returns the exit code: 0 normal end, 1 the project could not be opened, 3 a scripted step failed,
    // 4 the graphics card stopped working.
    int run();

private:
    bool open_project(const std::filesystem::path& dir, AssetId scene);  // the start screen shows the error
    void close_project();
    bool open_start_screen();
    void close_start_screen();
    void draw_start_screen();
    void draw_project_list(const std::vector<ProjectEntry>& projects, bool recent);
    void find_projects();  // for the lists of the start screen
    void run_script_step();
    bool project_frame();  // false: the program ends
    bool graphics_lost();
    bool start_frame();
    bool scripted() const { return options_.frames.has_value() || script_ != nullptr; }
    std::filesystem::path settings_dir() const;
    std::vector<std::filesystem::path> fonts() const;
    void load_recent();
    void save_recent() const;
    void remember(const std::filesystem::path& dir);

    AppOptions options_;
    std::unique_ptr<ScriptedInput> script_;
    std::uint64_t frame_ = 0;
    int exit_code_ = 0;

    // Open project. Destroyed in the opposite order.
    std::unique_ptr<EditorSession> session_;
    std::unique_ptr<EditorUi> ui_;

    // Start screen
    std::unique_ptr<Input> input_;
    std::unique_ptr<Window> window_;
    std::unique_ptr<Renderer2D> renderer_;
    bool quit_ = false;
    std::string error_;
    std::vector<std::string> recent_;
    std::vector<ProjectEntry> recent_projects_;
    std::vector<ProjectEntry> samples_;
    std::string show_tab_;
    FileBrowser browser_;
    NewProject new_project_;
    std::filesystem::path open_next_;

    std::unique_ptr<ImGuiLayer> imgui_;  // on top of the session or the start screen
};

}  // namespace maze::editor

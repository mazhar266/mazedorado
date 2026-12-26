#pragma once
// Dear ImGui on top of the engine's window and renderer.
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

union SDL_Event;

namespace maze {
class Renderer2D;
class Window;
}  // namespace maze

namespace maze::editor {

// `text` with the key names of this system: on a Mac, Cmd instead of Ctrl. Dear ImGui swaps the keys themselves.
std::string shortcut_label(std::string text);

class ImGuiGpu;

class ImGuiLayer {
public:
    // `layout_file`: where window positions are stored; empty: nowhere. `fonts`: more fonts, for letters that the
    // fonts of the program do not have. `with_gpu`: the renderer is that of a 3D project.
    ImGuiLayer(Window& window, Renderer2D& renderer, const std::filesystem::path& layout_file,
               const std::vector<std::filesystem::path>& fonts, bool with_gpu = false);
    ~ImGuiLayer();
    ImGuiLayer(const ImGuiLayer&) = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;

    void handle_event(const SDL_Event& event);
    // Before building the user interface. `input` may add input after that of the system.
    void begin_frame(const std::function<void()>& input = {});
    void end_frame();  // after building it
    void render();     // inside the engine's overlay function

private:
    Window* window_;
    Renderer2D* renderer_;
    std::unique_ptr<ImGuiGpu> gpu_;  // in 3D projects
    std::string layout_file_;
    float scale_ = 0.0f;
};

}  // namespace maze::editor

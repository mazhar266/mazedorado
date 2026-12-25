#pragma once
// Dear ImGui on top of the engine's window and renderer.
#include <filesystem>
#include <functional>
#include <string>

union SDL_Event;

namespace maze {
class Renderer2D;
class Window;
}  // namespace maze

namespace maze::editor {

class ImGuiLayer {
public:
    // `layout_file`: where window positions are stored; empty: nowhere.
    ImGuiLayer(Window& window, Renderer2D& renderer, const std::filesystem::path& layout_file);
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
    std::string layout_file_;
    float scale_ = 0.0f;
};

}  // namespace maze::editor

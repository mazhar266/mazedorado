#pragma once
// The program window. Owns SDL video. Main thread only.
#include <functional>
#include <memory>
#include <string>

#include "maze/core/math.hpp"
#include "maze/core/result.hpp"

struct SDL_Window;
union SDL_Event;

namespace maze {

struct WindowConfig {
    std::string title = "Mazedorado";
    int width = 1280;            // initial window size in window coordinates
    int height = 720;
    bool resizable = true;
    bool fullscreen = false;
    bool hidden = false;
};

class Input;

class Window {
public:
    static Result<std::unique_ptr<Window>> create(const WindowConfig& config);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Reads all waiting system events, passes them to `input`, and returns false once the user asked to close.
    // Then captures or frees the pointer as `input` says.
    // `raw_hook` (may be empty) sees each event first; if it returns true the event has no effect.
    bool poll_events(Input& input, const std::function<bool(const SDL_Event&)>& raw_hook = {});

    Vec2 size() const;           // window coordinates, the same space as mouse events
    Vec2 pixel_size() const;     // real pixels
    void set_title(const std::string& title);
    void set_fullscreen(bool fullscreen);
    bool fullscreen() const;

    SDL_Window* native() const;  // for the renderer and the editor only

private:
    Window();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

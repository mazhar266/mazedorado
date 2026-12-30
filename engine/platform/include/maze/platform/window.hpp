#pragma once
// The program window. Owns SDL video. Main thread only.
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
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
    std::string app_id = {};  // for the desktop, such as "company.game": groups windows and finds an icon on Linux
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
    // Also switches full screen, see set_fullscreen_keys.
    bool poll_events(Input& input, const std::function<bool(const SDL_Event&)>& raw_hook = {});
    // While the program has no time for events: answers the system, so that it does not take the program for dead, and
    // keeps all events for the next poll_events. Also returns false once the user asked to close.
    bool keep_alive();

    Vec2 size() const;  // window coordinates, the same space as mouse events
    Vec2 pixel_size() const;  // real pixels
    void set_title(const std::string& title);
    // For the title bar and the task bar, 4 bytes per pixel: red, green, blue, alpha. A new window has the icon of the
    // engine. Not every system can show one.
    void set_icon(std::span<const std::uint8_t> pixels, int width, int height);
    // Fills the screen where the window is, without changing the resolution of the screen. Leaving gives the window its
    // old size and place. False if it is not possible here.
    bool set_fullscreen(bool fullscreen);
    bool fullscreen() const;
    // Alt+Enter and F11 switch full screen (off by default). A key that the input map uses belongs to the game: then F11,
    // or Enter together with that Alt key, does nothing here. The game does not see the Enter of an Alt+Enter.
    void set_fullscreen_keys(bool on);
    // True until the window loses the focus, so it is also true while a window is hidden or not yet shown.
    bool focused() const;

    SDL_Window* native() const;  // for the renderer and the editor only

private:
    Window();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

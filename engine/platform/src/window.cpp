#include "maze/platform/window.hpp"

#include <SDL3/SDL.h>

#include "maze/core/log.hpp"
#include "maze/platform/input.hpp"

namespace maze {

struct Window::Impl {
    SDL_Window* window = nullptr;
    bool video = false;
    bool gamepad = false;
    bool relative_mouse = false;  // what was asked for last
};

Window::Window() : impl_(std::make_unique<Impl>()) {}

Window::~Window() {
    if (impl_->window) SDL_DestroyWindow(impl_->window);
    if (impl_->gamepad) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    if (impl_->video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

Result<std::unique_ptr<Window>> Window::create(const WindowConfig& config) {
    std::unique_ptr<Window> self(new Window);
    Impl& impl = *self->impl_;
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return Error{std::string("cannot start video: ") + SDL_GetError()};
    impl.video = true;
    impl.gamepad = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    if (!impl.gamepad) log::warn("gamepads do not work: {}", SDL_GetError());

    SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (config.resizable) flags |= SDL_WINDOW_RESIZABLE;
    if (config.fullscreen) flags |= SDL_WINDOW_FULLSCREEN;
    if (config.hidden) flags |= SDL_WINDOW_HIDDEN;
    impl.window = SDL_CreateWindow(config.title.c_str(), config.width, config.height, flags);
    if (!impl.window) return Error{std::string("cannot create the window: ") + SDL_GetError()};
    return self;
}

bool Window::poll_events(Input& input, const std::function<bool(const SDL_Event&)>& raw_hook) {
    bool open = true;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (raw_hook && raw_hook(event)) continue;
        if (event.type == SDL_EVENT_QUIT) open = false;
        if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(impl_->window))
            open = false;
        input.handle_event(event);
    }
    if (input.mouse_captured() != impl_->relative_mouse) {
        impl_->relative_mouse = !impl_->relative_mouse;
        // SDL itself lets go of the pointer while another window has the focus.
        if (!SDL_SetWindowRelativeMouseMode(impl_->window, impl_->relative_mouse))
            log::debug("the mouse cannot be captured here: {}", SDL_GetError());
    }
    return open;
}

Vec2 Window::size() const {
    int w = 0, h = 0;
    SDL_GetWindowSize(impl_->window, &w, &h);
    return {static_cast<float>(w), static_cast<float>(h)};
}

Vec2 Window::pixel_size() const {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(impl_->window, &w, &h);
    return {static_cast<float>(w), static_cast<float>(h)};
}

void Window::set_title(const std::string& title) { SDL_SetWindowTitle(impl_->window, title.c_str()); }

void Window::set_fullscreen(bool fullscreen) {
    if (!SDL_SetWindowFullscreen(impl_->window, fullscreen))
        log::warn("cannot change full screen mode: {}", SDL_GetError());
}

bool Window::fullscreen() const { return (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_FULLSCREEN) != 0; }

SDL_Window* Window::native() const { return impl_->window; }

}  // namespace maze

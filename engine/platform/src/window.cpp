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
    bool fullscreen_keys = false;
    bool focused = true;
};

namespace {

// The icon of the engine: a letter M inside the walls of a maze, with a way in and something to find.
constexpr int kIconSide = 16;
constexpr const char* kIcon[kIconSide] = {
    " bbbbbbbbbbbbbb ",  //
    "bbbbbbbbbbbbbbbb",  //
    "bbggggggggggggbb",  //
    "bbgbbbbbbbbbbgbb",  //
    "bbgbgbbbbbbgbgbb",  //
    "bbgbggbbbbggbgbb",  //
    "bbgbgbgbbgbgbgbb",  //
    "bbgbgbbggbbgbgbb",  //
    "bbgbgbbbbbbgbgbb",  //
    "bbgbgbbwwbbgbgbb",  //
    "bbgbgbbwwbbgbgbb",  //
    "bbgbgbbbbbbgbgbb",  //
    "bbgbbbbbbbbbbgbb",  //
    "bbgggggbbgggggbb",  //
    "bbbbbbbbbbbbbbbb",  //
    " bbbbbbbbbbbbbb ",
};

using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

Surface draw_icon(int scale) {
    const int side = kIconSide * scale;
    Surface surface(SDL_CreateSurface(side, side, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    if (!surface) return surface;
    for (int y = 0; y < kIconSide; ++y) {
        for (int x = 0; x < kIconSide; ++x) {
            const SDL_Rect cell{x * scale, y * scale, scale, scale};
            Uint32 color = 0;
            switch (kIcon[y][x]) {
            case 'b': color = SDL_MapSurfaceRGBA(surface.get(), 27, 34, 56, 255); break;
            case 'g': color = SDL_MapSurfaceRGBA(surface.get(), 236, 178, 62, 255); break;
            case 'w': color = SDL_MapSurfaceRGBA(surface.get(), 255, 244, 214, 255); break;
            default: break;
            }
            SDL_FillSurfaceRect(surface.get(), &cell, color);
        }
    }
    return surface;
}

void show_icon(SDL_Window* window, SDL_Surface* icon) {
    if (!icon || !SDL_SetWindowIcon(window, icon)) log::debug("this system shows no window icon: {}", SDL_GetError());
}

void set_engine_icon(SDL_Window* window) {
    const Surface icon = draw_icon(2);
    for (const int scale : {1, 3, 4, 8, 16}) {
        const Surface other = draw_icon(scale);
        if (icon && other) SDL_AddSurfaceAlternateImage(icon.get(), other.get());
    }
    show_icon(window, icon.get());
}

bool is_fullscreen_key(const SDL_KeyboardEvent& key, const Input& input) {
    if (key.scancode == SDL_SCANCODE_F11) return !input.uses("key:f11");
    if (key.scancode != SDL_SCANCODE_RETURN && key.scancode != SDL_SCANCODE_KP_ENTER) return false;
    return ((key.mod & SDL_KMOD_LALT) != 0 && !input.uses("key:left_alt")) ||
           ((key.mod & SDL_KMOD_RALT) != 0 && !input.uses("key:right_alt"));
}

}  // namespace

Window::Window() : impl_(std::make_unique<Impl>()) {}

Window::~Window() {
    if (impl_->window) SDL_DestroyWindow(impl_->window);
    if (impl_->gamepad) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    if (impl_->video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

Result<std::unique_ptr<Window>> Window::create(const WindowConfig& config) {
    std::unique_ptr<Window> self(new Window);
    Impl& impl = *self->impl_;
    if (!config.app_id.empty()) SDL_SetAppMetadata(config.title.c_str(), nullptr, config.app_id.c_str());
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
    set_engine_icon(impl.window);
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
        if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) impl_->focused = false;
        if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) impl_->focused = true;
        if (event.type == SDL_EVENT_KEY_DOWN && impl_->fullscreen_keys && is_fullscreen_key(event.key, input)) {
            if (!event.key.repeat) set_fullscreen(!fullscreen());
            continue;
        }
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

bool Window::keep_alive() {
    SDL_PumpEvents();
    return !SDL_HasEvent(SDL_EVENT_QUIT) && !SDL_HasEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED);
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

void Window::set_icon(std::span<const std::uint8_t> pixels, int width, int height) {
    if (width <= 0 || height <= 0 || pixels.size() != static_cast<std::size_t>(width) * height * 4u) {
        log::warn("the window icon is not a picture with 4 bytes per pixel");
        return;
    }
    // SDL copies the pixels.
    const Surface icon(SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32,
                                             const_cast<std::uint8_t*>(pixels.data()), width * 4),
                       SDL_DestroySurface);
    show_icon(impl_->window, icon.get());
}

bool Window::set_fullscreen(bool fullscreen) {
    if (!SDL_SetWindowFullscreen(impl_->window, fullscreen)) {
        log::warn("cannot change full screen mode: {}", SDL_GetError());
        return false;
    }
    // Some systems need a moment; the caller should see the new size. Gives up after a short time.
    SDL_SyncWindow(impl_->window);
    return true;
}

void Window::set_fullscreen_keys(bool on) { impl_->fullscreen_keys = on; }
bool Window::focused() const { return impl_->focused; }

bool Window::fullscreen() const { return (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_FULLSCREEN) != 0; }

SDL_Window* Window::native() const { return impl_->window; }

}  // namespace maze

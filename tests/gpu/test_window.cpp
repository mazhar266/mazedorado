// CTest runs these with SDL's "dummy" driver, and again inside of Xvfb if it is installed (test gpu_window).
#include <cstring>

#include <SDL3/SDL.h>

#include "maze/core/log.hpp"
#include "maze/platform/input.hpp"
#include "maze/platform/window.hpp"
#include "support.hpp"

using namespace maze;
using namespace maze::gpu;
using namespace maze::gpu::test;

TEST_CASE("window: a swap chain follows the size of the window") {
    Device* d = device();
    if (!d) return;
    Result<std::unique_ptr<Window>> window = Window::create({.title = "test", .width = 320, .height = 200});
    REQUIRE(window);
    SDL_Window* native = window.value()->native();
    Result<std::unique_ptr<SwapChain>> created = d->create_swap_chain(*window.value(), {});
    if (std::strcmp(SDL_GetCurrentVideoDriver(), "dummy") == 0) {
        REQUIRE_FALSE(created);
        CHECK(created.error().find("dummy") != std::string::npos);
        expect_no_messages(*d);
        return;
    }
    REQUIRE_MESSAGE(created, created.error());
    std::unique_ptr<SwapChain> screen = std::move(created).value();
    CHECK(format_info(screen->format()).block_bytes == 4);
    CHECK(format_info(screen->srgb_format()).srgb);

    Input input;
    int drawn = 0;
    const auto frames = [&](int count, bool load_srgb) {
        for (int i = 0; i < count; ++i) {
            window.value()->poll_events(input);
            CommandList& commands = d->begin_frame();
            if (const Texture target = screen->acquire()) {
                ++drawn;
                CHECK(screen->acquire() == target);
                commands.transition(target, State::ColorTarget);
                commands.begin_rendering(
                    {.colors = {
                         {.view = {.texture = target, .format = load_srgb ? screen->srgb_format() : screen->format()},
                          .clear = {0.2f, 0.4f, 0.6f, 1.0f}}}});
                commands.end_rendering();
            }
            must(d->end_frame());
        }
    };
    frames(5, false);
    CHECK(drawn == 5);
    CHECK(screen->width() == 320);
    CHECK(screen->height() == 200);

    SDL_SetWindowSize(native, 500, 300);
    SDL_SyncWindow(native);
    frames(5, true);
    CHECK(drawn == 10);
    CHECK(screen->width() == 500);
    CHECK(screen->height() == 300);

    screen->set_vsync(false);
    frames(3, false);
    CHECK(drawn == 13);

    // Frames without a picture: nobody asked for one.
    d->begin_frame();
    must(d->end_frame());

    // A second window at the same time.
    Result<std::unique_ptr<Window>> other = Window::create({.title = "other", .width = 100, .height = 100});
    REQUIRE(other);
    {
        std::unique_ptr<SwapChain> second = must(d->create_swap_chain(*other.value(), {}));
        for (int i = 0; i < 4; ++i) {
            CommandList& commands = d->begin_frame();
            for (SwapChain* chain : {screen.get(), second.get()}) {
                const Texture target = chain->acquire();
                REQUIRE(static_cast<bool>(target));
                commands.transition(target, State::ColorTarget);
                commands.begin_rendering({.colors = {{.view = {target}}}});
                commands.end_rendering();
            }
            must(d->end_frame());
        }
    }
    frames(2, false);
    screen.reset();
    expect_no_messages(*d);
}

TEST_CASE("window: nothing to draw on while minimised") {
    Device* d = device();
    if (!d) return;
    Result<std::unique_ptr<Window>> window = Window::create({.width = 200, .height = 200});
    REQUIRE(window);
    if (std::strcmp(SDL_GetCurrentVideoDriver(), "dummy") == 0) return;
    const std::unique_ptr<SwapChain> screen = must(d->create_swap_chain(*window.value(), {}));
    SDL_Window* native = window.value()->native();
    SDL_MinimizeWindow(native);
    SDL_SyncWindow(native);
    Input input;
    window.value()->poll_events(input);
    const bool minimised = (SDL_GetWindowFlags(native) & SDL_WINDOW_MINIMIZED) != 0;
    if (!minimised) MESSAGE("this system has no window manager that can minimise");
    for (int i = 0; i < 4; ++i) {
        CommandList& commands = d->begin_frame();
        const Texture target = screen->acquire();
        CHECK(static_cast<bool>(target) == !minimised);
        CHECK(screen->showing() == !minimised);
        // Not drawing on an acquired picture is allowed.
        if (target && i % 2 == 0) commands.transition(target, State::ColorTarget);
        must(d->end_frame());
    }
    expect_no_messages(*d);
}

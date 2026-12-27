// The window in full screen, with the video driver "dummy". tests/runtime has the rest.
#include "maze/platform/window.hpp"

#include <SDL3/SDL.h>
#include <doctest/doctest.h>

#include "maze/platform/input.hpp"

using namespace maze;

namespace {

struct Fixture {
    std::unique_ptr<Window> window;
    Input input;

    Fixture() {
        Result<std::unique_ptr<Window>> made = Window::create({.width = 320, .height = 200});
        REQUIRE_MESSAGE(made.ok(), (made.ok() ? "" : made.error()));
        window = std::move(made).value();
        window->poll_events(input);
    }
    void map(const std::string& actions) {
        Result<InputMap> parsed = InputMap::from_json(Json::parse(R"({"actions": )" + actions + "}"));
        REQUIRE(parsed.ok());
        REQUIRE(input.set_map(parsed.value()).ok());
    }
    void press(SDL_Scancode code, SDL_Keymod mod = SDL_KMOD_NONE, bool repeat = false) {
        SDL_Event event = {};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.scancode = code;
        event.key.mod = mod;
        event.key.down = true;
        event.key.repeat = repeat;
        SDL_PushEvent(&event);
        event.type = SDL_EVENT_KEY_UP;
        event.key.down = false;
        event.key.repeat = false;
        SDL_PushEvent(&event);
        window->poll_events(input);
        input.begin_step();
    }
    void send(SDL_EventType type) {
        SDL_Event event = {};
        event.type = type;
        event.window.windowID = SDL_GetWindowID(window->native());
        SDL_PushEvent(&event);
        window->poll_events(input);
    }
};

}  // namespace

TEST_CASE_FIXTURE(Fixture, "full screen and back") {
    CHECK_FALSE(window->fullscreen());
    CHECK(window->set_fullscreen(true));
    CHECK(window->fullscreen());
    const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
    REQUIRE(desktop);
    CHECK(window->size() == Vec2{static_cast<float>(desktop->w), static_cast<float>(desktop->h)});
    CHECK(SDL_GetWindowFullscreenMode(window->native()) == nullptr);  // no other resolution
    CHECK(window->set_fullscreen(false));
    CHECK_FALSE(window->fullscreen());
    CHECK(window->size() == Vec2{320, 200});
}

TEST_CASE_FIXTURE(Fixture, "keys for full screen") {
    press(SDL_SCANCODE_F11);
    CHECK_FALSE(window->fullscreen());  // off until somebody wants them
    window->set_fullscreen_keys(true);
    press(SDL_SCANCODE_F11);
    CHECK(window->fullscreen());
    press(SDL_SCANCODE_F11, SDL_KMOD_NONE, true);  // held down
    CHECK(window->fullscreen());
    press(SDL_SCANCODE_RETURN, SDL_KMOD_LALT);
    CHECK_FALSE(window->fullscreen());
    press(SDL_SCANCODE_KP_ENTER, SDL_KMOD_RALT);
    CHECK(window->fullscreen());
    press(SDL_SCANCODE_RETURN);
    CHECK(window->fullscreen());
}

TEST_CASE_FIXTURE(Fixture, "keys of the game stay with the game") {
    window->set_fullscreen_keys(true);
    map(R"({"menu": ["key:return"]})");
    press(SDL_SCANCODE_RETURN, SDL_KMOD_LALT);
    CHECK(window->fullscreen());
    CHECK_FALSE(input.pressed("menu"));  // it was not meant for the game
    press(SDL_SCANCODE_RETURN);
    CHECK(input.pressed("menu"));

    map(R"({"menu": ["key:return"], "use": ["key:left_alt"], "map": ["key:f11"]})");
    press(SDL_SCANCODE_RETURN, SDL_KMOD_LALT);
    CHECK(window->fullscreen());
    CHECK(input.pressed("menu"));
    press(SDL_SCANCODE_F11);
    CHECK(window->fullscreen());
    CHECK(input.pressed("map"));
    press(SDL_SCANCODE_RETURN, SDL_KMOD_RALT);  // the other Alt key is free
    CHECK_FALSE(window->fullscreen());
}

TEST_CASE_FIXTURE(Fixture, "full screen keeps the mouse captured") {
    window->set_fullscreen_keys(true);
    input.capture_mouse(true);
    window->poll_events(input);
    press(SDL_SCANCODE_F11);
    CHECK(window->fullscreen());
    CHECK(input.mouse_captured());
    CHECK(SDL_GetWindowRelativeMouseMode(window->native()));
}

TEST_CASE_FIXTURE(Fixture, "the focus") {
    CHECK(window->focused());
    send(SDL_EVENT_WINDOW_FOCUS_LOST);
    CHECK_FALSE(window->focused());
    send(SDL_EVENT_WINDOW_FOCUS_GAINED);
    CHECK(window->focused());
}

TEST_CASE("which bindings a map uses") {
    Input input;
    REQUIRE(
        input
            .set_map(
                {{{"fire", {"key:Space", "pad:south"}}}, {{"x", {"key:left"}, {"key:right"}, {"pad:left_x"}}}, 0.2f})
            .ok());
    for (const char* used : {"key:space", "pad:south", "key:left", "key:right", "pad:left_x"})
        CHECK(input.uses(used));
    for (const char* free : {"key:f11", "pad:east", "pad:left_y", "mouse:left", "key:nothing", ""})
        CHECK_FALSE(input.uses(free));
}

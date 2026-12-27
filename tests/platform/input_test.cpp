#include <doctest/doctest.h>

#include <SDL3/SDL.h>

#include "maze/core/log.hpp"
#include "maze/platform/input.hpp"
#include "maze/platform/window.hpp"

using namespace maze;

namespace {

InputMap game_map() {
    const Result<InputMap> map = InputMap::from_json(Json::parse(R"({
        "dead_zone": 0.2,
        "actions": {"fire": ["key:space", "mouse:left", "pad:south", "pad:right_trigger"], "quit": ["key:left_shift"]},
        "axes": {"move_x": {"negative": ["key:left", "pad:dpad_left"], "positive": ["key:right"], "analog": ["pad:left_x"]}}
    })"));
    REQUIRE_MESSAGE(map.ok(), (map.ok() ? "" : map.error()));
    return map.value();
}

struct Fixture {
    Input input;
    Fixture() { REQUIRE(input.set_map(game_map()).ok()); }
    void sim(const char* binding, float value) { REQUIRE(input.simulate(binding, value).ok()); }
    // down, pressed and released of "fire" in the next step, as three letters
    std::string step() {
        input.begin_step();
        return std::string(input.down("fire") ? "d" : "-") + (input.pressed("fire") ? "p" : "-") +
               (input.released("fire") ? "r" : "-");
    }
};

SDL_Event key(SDL_Scancode code, bool down, bool repeat = false) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = code;
    e.key.down = down;
    e.key.repeat = repeat;
    return e;
}

}  // namespace

TEST_CASE_FIXTURE(Fixture, "a press is seen by exactly one step") {
    CHECK(step() == "---");
    sim("key:space", 1);
    CHECK_FALSE(input.down("fire"));  // not before the step
    CHECK(step() == "dp-");
    CHECK(step() == "d--");
    sim("key:space", 0);
    CHECK(step() == "--r");
    CHECK(step() == "---");
}

TEST_CASE_FIXTURE(Fixture, "nothing is lost between two steps") {
    sim("key:space", 1);
    sim("key:space", 0);
    CHECK(step() == "dp-");  // a tap lasts one step
    CHECK(step() == "--r");
    CHECK(step() == "---");

    sim("key:space", 1);
    CHECK(step() == "dp-");
    sim("key:space", 0);
    sim("key:space", 1);
    CHECK(step() == "dpr");  // released and pressed again
    CHECK(step() == "d--");
}

TEST_CASE_FIXTURE(Fixture, "an action is down while any of its bindings is") {
    sim("key:space", 1);
    CHECK(step() == "dp-");
    sim("pad:south", 1);
    CHECK(step() == "d--");
    sim("key:space", 0);
    CHECK(step() == "d--");
    sim("pad:south", 0);
    CHECK(step() == "--r");
    sim("pad:right_trigger", 0.4f);
    CHECK(step() == "---");
    sim("pad:right_trigger", 0.6f);
    CHECK(step() == "dp-");
    sim("mouse:left", 1);
    sim("pad:right_trigger", 0);
    CHECK(step() == "d--");
}

TEST_CASE_FIXTURE(Fixture, "axes join keys and sticks") {
    const auto axis = [&] {
        input.begin_step();
        return input.axis("move_x");
    };
    CHECK(axis() == 0);
    sim("key:left", 1);
    CHECK(axis() == -1);
    sim("key:right", 1);
    CHECK(axis() == 0);
    sim("key:left", 0);
    sim("pad:left_x", 1);
    CHECK(axis() == 1);  // not 2
    sim("key:right", 0);
    sim("pad:left_x", 0.19f);
    CHECK(axis() == 0);  // dead zone
    sim("pad:left_x", 0.6f);
    CHECK(axis() == doctest::Approx(0.5));
    sim("pad:left_x", -1);
    CHECK(axis() == -1);
    sim("pad:left_x", 0);
    sim("key:right", 1);
    sim("key:right", 0);
    CHECK(axis() == 1);  // a tap moves for one step
    CHECK(axis() == 0);
}

TEST_CASE_FIXTURE(Fixture, "keyboard, mouse and focus events") {
    input.handle_event(key(SDL_SCANCODE_SPACE, true));
    CHECK(step() == "dp-");
    input.handle_event(key(SDL_SCANCODE_SPACE, true, true));
    CHECK(step() == "d--");
    SDL_Event focus{};
    focus.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    input.handle_event(focus);
    CHECK(step() == "--r");

    input.set_mouse_mapping({10, 20}, {0.5f, 0.25f});
    SDL_Event motion{};
    motion.type = SDL_EVENT_MOUSE_MOTION;
    motion.motion.x = 110;
    motion.motion.y = 100;
    input.handle_event(motion);
    CHECK(input.mouse() == Vec2{50, 20});
    input.simulate_mouse({7, 8});
    CHECK(input.mouse() == Vec2{7, 8});

    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.y = 1;
    input.handle_event(wheel);
    input.handle_event(wheel);
    CHECK(input.wheel() == 0);
    input.begin_step();
    CHECK(input.wheel() == 2);
    input.begin_step();
    CHECK(input.wheel() == 0);
}

TEST_CASE("a real gamepad device") {
    REQUIRE(SDL_InitSubSystem(SDL_INIT_GAMEPAD));
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    REQUIRE(id != 0);
    {
        Fixture f;
        const auto pump = [&] {
            SDL_UpdateGamepads();
            SDL_Event e;
            while (SDL_PollEvent(&e))
                f.input.handle_event(e);
        };
        pump();
        REQUIRE(f.input.gamepad_connected());
        SDL_Joystick* joystick = SDL_OpenJoystick(id);
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, true);
        SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, -32768);
        pump();
        CHECK(f.step() == "dp-");
        CHECK(f.input.axis("move_x") == -1);
        SDL_CloseJoystick(joystick);
        SDL_DetachVirtualJoystick(id);
        pump();
        CHECK_FALSE(f.input.gamepad_connected());
        CHECK(f.step() == "--r");  // unplugging releases the buttons
        CHECK(f.input.axis("move_x") == 0);
    }
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

TEST_CASE("input maps are checked") {
    const auto error = [](const char* json) {
        const Result<InputMap> r = InputMap::from_json(Json::parse(json));
        return r ? std::string() : r.error();
    };
    CHECK(error("{}").empty());
    CHECK(error(R"({"actions": {"fire": ["key:spaec"]}})")
              .starts_with("input.actions.fire: unknown binding \"key:spaec\""));
    CHECK(error(R"({"axes": {"x": {"analog": ["key:a"]}}})").starts_with("input.axes.x: \"analog\""));
    CHECK(error(R"({"axes": {"x": {"up": []}}})").starts_with("input.axes.x: unknown key \"up\""));
    for (const char* bad :
         {"[]", R"({"action": {}})", R"({"dead_zone": 1})", R"({"dead_zone": "x"})", R"({"actions": {"a": "key:a"}})",
          R"({"actions": {"a": ["pad:nothing"]}})", R"({"actions": {"a": ["mouse:4"]}})",
          R"({"actions": {"a": ["space"]}})", R"({"actions": {"a": ["key:"]}})", R"({"axes": {"x": []}})"}) {
        CAPTURE(bad);
        CHECK_FALSE(error(bad).empty());
    }
    const Json j = game_map().to_json();
    CHECK(InputMap::from_json(j).value().to_json() == j);

    Input input;
    InputMap twice;
    twice.actions = {{"a", {"key:a"}}, {"a", {"key:b"}}};
    CHECK_FALSE(input.set_map(twice).ok());
    CHECK_FALSE(input.simulate("key:unknown", 1).ok());
}

TEST_CASE_FIXTURE(Fixture, "unknown names warn once") {
    REQUIRE(log::configure({.console = false}).ok());
    const auto count = [] { return log::recent().size(); };
    const auto before = count();
    for (int i = 0; i < 3; ++i) {
        CHECK_FALSE(input.down("jump"));
        CHECK_FALSE(input.pressed("jump"));
        CHECK(input.axis("jump") == 0);
    }
    CHECK(count() == before + 2);  // one for the action, one for the axis
    REQUIRE(log::configure({}).ok());
}

TEST_CASE("window") {
    Result<std::unique_ptr<Window>> created =
        Window::create({.title = "Test", .width = 200, .height = 100, .hidden = true});
    REQUIRE(created.ok());
    Window& window = *created.value();
    CHECK(window.size() == Vec2{200, 100});
    CHECK(window.pixel_size().x > 0);
    CHECK_FALSE(window.fullscreen());
    Input input;
    REQUIRE(input.set_map(game_map()).ok());
    CHECK(window.poll_events(input));

    SDL_Event press = key(SDL_SCANCODE_SPACE, true);
    SDL_PushEvent(&press);
    CHECK(window.poll_events(input, [](const SDL_Event& e) { return e.type == SDL_EVENT_KEY_DOWN; }));
    input.begin_step();
    CHECK_FALSE(input.down("fire"));  // the hook took it
    SDL_PushEvent(&press);
    CHECK(window.poll_events(input));
    input.begin_step();
    CHECK(input.down("fire"));

    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
    CHECK_FALSE(window.poll_events(input));
}

TEST_CASE_FIXTURE(Fixture, "movement of the mouse") {
    const auto move = [&](float x, float y, float dx, float dy) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.x = x;
        e.motion.y = y;
        e.motion.xrel = dx;
        e.motion.yrel = dy;
        input.handle_event(e);
    };
    input.set_mouse_mapping({}, {2, 2});
    move(10, 20, 3, -1);
    move(14, 21, 4, 1);
    CHECK(input.mouse_motion() == Vec2{});  // not before the step
    step();
    CHECK(input.mouse_motion() == Vec2{7, 0});  // all of it, not scaled
    CHECK(input.mouse() == Vec2{28, 42});
    step();
    CHECK(input.mouse_motion() == Vec2{});

    // Captured: the pointer stands still.
    input.capture_mouse(true);
    CHECK(input.mouse_captured());
    move(500, 500, 100, 50);
    SDL_Event click{};
    click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.button = SDL_BUTTON_LEFT;
    click.button.down = true;
    click.button.x = 500;
    input.handle_event(click);
    CHECK(step() == "dp-");
    CHECK(input.mouse() == Vec2{28, 42});
    CHECK(input.mouse_motion() == Vec2{100, 50});

    // The focus goes away: free again, and nothing is left over.
    move(0, 0, 5, 5);
    SDL_Event lost{};
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    input.handle_event(lost);
    CHECK_FALSE(input.mouse_captured());
    step();
    CHECK(input.mouse_motion() == Vec2{});
    move(1, 1, 0, 0);
    CHECK(input.mouse() == Vec2{2, 2});

    // As in a recorded input file.
    sim("mouse:motion_x", 25);
    sim("mouse:motion_x", 5);
    sim("mouse:motion_y", -10);
    step();
    CHECK(input.mouse_motion() == Vec2{30, -10});
    step();
    CHECK(input.mouse_motion() == Vec2{});
    CHECK_FALSE(input.simulate("mouse:motion", 1).ok());
    // They are no buttons or axes.
    CHECK_FALSE(InputMap::from_json(Json::parse(R"({"actions": {"a": ["mouse:motion_x"]}})")).ok());
    CHECK_FALSE(InputMap::from_json(Json::parse(R"({"axes": {"a": {"analog": ["mouse:motion_x"]}}})")).ok());
}

TEST_CASE("the window captures the mouse when the input says so") {
    Result<std::unique_ptr<Window>> created =
        Window::create({.title = "Test", .width = 200, .height = 100, .hidden = true});
    REQUIRE(created.ok());
    Window& window = *created.value();
    Input input;
    CHECK(window.poll_events(input));
    CHECK_FALSE(SDL_GetWindowRelativeMouseMode(window.native()));
    input.capture_mouse(true);
    CHECK(window.poll_events(input));
    CHECK(SDL_GetWindowRelativeMouseMode(window.native()));
    CHECK(window.poll_events(input));
    CHECK(input.mouse_captured());
    SDL_Event lost{};
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    SDL_PushEvent(&lost);
    CHECK(window.poll_events(input));
    CHECK_FALSE(input.mouse_captured());
    CHECK_FALSE(SDL_GetWindowRelativeMouseMode(window.native()));
}

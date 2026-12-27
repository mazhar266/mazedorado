#pragma once
// Input as named actions, mapped to keyboard, mouse and gamepad.
//
// A binding is text: "key:<name>", "mouse:<button>" or "pad:<name>".
//   key:   SDL scancode names, any case, '_' for a space: key:space key:a key:left key:left_shift key:return
//   mouse: left middle right
//   pad:   south east west north back start left_stick right_stick left_shoulder right_shoulder
//          dpad_up dpad_down dpad_left dpad_right
//   pad axes: left_x left_y right_x right_y (-1..1, down is positive), left_trigger right_trigger (0..1)
//
// Buttons and axes are read once per fixed step. begin_step() latches what happened since the previous step,
// so a press is seen by exactly one step, also when a frame runs no step or several.
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "maze/core/json.hpp"
#include "maze/core/math.hpp"
#include "maze/core/result.hpp"

union SDL_Event;

namespace maze {

struct ActionBinding {
    std::string name;
    std::vector<std::string> bindings;    // down when any of them is down; a pad axis counts above 0.5
};

struct AxisBinding {
    std::string name;
    std::vector<std::string> negative;    // each gives -1
    std::vector<std::string> positive;    // each gives +1
    std::vector<std::string> analog;      // pad axes, added after the dead zone; the sum is clamped to -1..1
};

struct InputMap {
    std::vector<ActionBinding> actions;
    std::vector<AxisBinding> axes;
    float dead_zone = 0.2f;

    // The "input" object of project.json, see docs/architecture.md. Unknown binding names are errors.
    static Result<InputMap> from_json(const Json& j);
    Json to_json() const;
};

class Input {
public:
    Input();
    ~Input();
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;

    Result<void> set_map(InputMap map);
    const InputMap& map() const;
    bool uses(std::string_view binding) const;   // does an action or axis of the map have this binding?

    void handle_event(const SDL_Event& event);   // also opens and closes gamepads
    void begin_step();
    void clear();                                // release everything, for example when focus is lost

    // Unknown names return false or 0 and log one warning per name.
    bool down(std::string_view action) const;
    bool pressed(std::string_view action) const;    // went down since the previous step
    bool released(std::string_view action) const;
    float axis(std::string_view axis) const;        // -1..1

    // Mouse in screen units (the project's virtual resolution).
    Vec2 mouse() const;
    float wheel() const;                            // steps scrolled since the previous step, up is positive
    // screen = (window - offset) * scale. Set by the runtime for letterboxing and by the editor for its panel.
    void set_mouse_mapping(Vec2 offset, Vec2 scale);

    // Movement of the mouse since the previous step, x to the right and y down, in counts of the mouse: about one per
    // pixel, whatever the size of the window. For cameras that turn with the mouse.
    Vec2 mouse_motion() const;
    // Captured: the pointer is hidden and cannot leave the window, mouse() stands still, and mouse_motion() has no
    // limit. Window::poll_events does it. clear() ends it, so it also ends when the window loses focus.
    void capture_mouse(bool captured);
    bool mouse_captured() const;

    bool gamepad_connected() const;  // all gamepads act as one player

    // Simulate a device for tests and input replays. value: 0 or 1 for buttons, -1..1 for axes. Two names work only
    // here: "mouse:motion_x" and "mouse:motion_y" move the mouse by `value`, in the units of mouse_motion().
    Result<void> simulate(std::string_view binding, float value);
    void simulate_mouse(Vec2 screen);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

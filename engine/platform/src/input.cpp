#include "maze/platform/input.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <bitset>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <utility>

#include "maze/core/log.hpp"

namespace maze {
namespace {

enum class Device { Key, Mouse, PadButton, PadAxis };

struct Binding {
    Device device = Device::Key;
    int code = 0;
};

template <class T> struct Named {
    std::string_view name;
    T code;
};

constexpr Named<int> kMouseButtons[] = {
    {"left", SDL_BUTTON_LEFT}, {"middle", SDL_BUTTON_MIDDLE}, {"right", SDL_BUTTON_RIGHT}};
constexpr Named<SDL_GamepadButton> kPadButtons[] = {{"south", SDL_GAMEPAD_BUTTON_SOUTH},
                                                    {"east", SDL_GAMEPAD_BUTTON_EAST},
                                                    {"west", SDL_GAMEPAD_BUTTON_WEST},
                                                    {"north", SDL_GAMEPAD_BUTTON_NORTH},
                                                    {"back", SDL_GAMEPAD_BUTTON_BACK},
                                                    {"start", SDL_GAMEPAD_BUTTON_START},
                                                    {"left_stick", SDL_GAMEPAD_BUTTON_LEFT_STICK},
                                                    {"right_stick", SDL_GAMEPAD_BUTTON_RIGHT_STICK},
                                                    {"left_shoulder", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
                                                    {"right_shoulder", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
                                                    {"dpad_up", SDL_GAMEPAD_BUTTON_DPAD_UP},
                                                    {"dpad_down", SDL_GAMEPAD_BUTTON_DPAD_DOWN},
                                                    {"dpad_left", SDL_GAMEPAD_BUTTON_DPAD_LEFT},
                                                    {"dpad_right", SDL_GAMEPAD_BUTTON_DPAD_RIGHT}};
constexpr Named<SDL_GamepadAxis> kPadAxes[] = {{"left_x", SDL_GAMEPAD_AXIS_LEFTX},
                                               {"left_y", SDL_GAMEPAD_AXIS_LEFTY},
                                               {"right_x", SDL_GAMEPAD_AXIS_RIGHTX},
                                               {"right_y", SDL_GAMEPAD_AXIS_RIGHTY},
                                               {"left_trigger", SDL_GAMEPAD_AXIS_LEFT_TRIGGER},
                                               {"right_trigger", SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}};

template <class T, std::size_t N> std::optional<int> find_code(const Named<T> (&table)[N], std::string_view name) {
    for (const auto& entry : table)
        if (entry.name == name) return static_cast<int>(entry.code);
    return std::nullopt;
}

Result<Binding> parse_binding(std::string_view text) {
    const std::size_t colon = text.find(':');
    const std::string_view device = text.substr(0, colon);
    const std::string_view name = colon == std::string_view::npos ? std::string_view() : text.substr(colon + 1);
    if (device == "key" && !name.empty()) {
        std::string key(name);
        std::replace(key.begin(), key.end(), '_', ' ');
        const SDL_Scancode code = SDL_GetScancodeFromName(key.c_str());
        if (code != SDL_SCANCODE_UNKNOWN) return Binding{Device::Key, static_cast<int>(code)};
    } else if (device == "mouse") {
        if (auto code = find_code(kMouseButtons, name)) return Binding{Device::Mouse, *code};
    } else if (device == "pad") {
        if (auto code = find_code(kPadButtons, name)) return Binding{Device::PadButton, *code};
        if (auto code = find_code(kPadAxes, name)) return Binding{Device::PadAxis, *code};
    }
    return Error{std::format("unknown binding \"{}\" (examples: key:space, mouse:left, pad:south, pad:left_x)", text)};
}

Result<std::vector<Binding>> parse_bindings(const std::vector<std::string>& texts, std::string_view owner,
                                            bool analog = false) {
    std::vector<Binding> result;
    for (const std::string& text : texts) {
        Result<Binding> binding = parse_binding(text);
        if (!binding) return Error{std::format("{}: {}", owner, binding.error())};
        if (analog && binding.value().device != Device::PadAxis)
            return Error{std::format("{}: \"analog\" takes only gamepad axes, not \"{}\"", owner, text)};
        result.push_back(binding.value());
    }
    return result;
}

Result<std::vector<std::string>> string_list(const Json& j, std::string_view where) {
    if (!j.is_array() || !std::all_of(j.begin(), j.end(), [](const Json& s) { return s.is_string(); }))
        return Error{std::format("{}: expected a list of binding names", where)};
    return j.get<std::vector<std::string>>();
}

// What one physical or simulated gamepad reports.
struct Pad {
    SDL_Gamepad* handle = nullptr;
    std::bitset<SDL_GAMEPAD_BUTTON_COUNT> buttons;
    std::array<float, SDL_GAMEPAD_AXIS_COUNT> axes{};
};

struct ActionState {
    std::string name;
    std::vector<Binding> bindings;
    bool raw = false;             // right now
    bool press_waiting = false;   // went down since the last step
    bool release_waiting = false; // went up since the last step
    bool down = false;            // as seen by the current step
    bool pressed = false;
    bool released = false;
};

struct AxisState {
    std::string name;
    std::vector<Binding> negative, positive, analog;
    float value = 0.0f;
};

}  // namespace

struct Input::Impl {
    InputMap map;
    std::vector<ActionState> actions;
    std::vector<AxisState> axes;

    std::bitset<SDL_SCANCODE_COUNT> keys, keys_tapped;       // tapped: went down since the last step
    std::bitset<8> mouse_buttons, mouse_tapped;
    std::bitset<SDL_GAMEPAD_BUTTON_COUNT> pad_tapped;
    std::map<SDL_JoystickID, Pad> pads;                      // 0 is the simulated gamepad

    Vec2 mouse_window;
    std::optional<Vec2> mouse_simulated;
    Vec2 mouse_offset;
    Vec2 mouse_scale{1.0f, 1.0f};
    float wheel_waiting = 0.0f;
    float wheel = 0.0f;
    Vec2 motion_waiting;
    Vec2 motion;
    bool captured = false;
    mutable std::set<std::string, std::less<>> warned;

    float pad_axis(int code) const {
        float strongest = 0.0f;
        for (const auto& [id, pad] : pads) {
            const float value = pad.axes[static_cast<std::size_t>(code)];
            if (std::abs(value) > std::abs(strongest)) strongest = value;
        }
        return strongest;
    }

    bool is_down(const Binding& b) const {
        const auto code = static_cast<std::size_t>(b.code);
        switch (b.device) {
        case Device::Key: return keys[code];
        case Device::Mouse: return mouse_buttons[code];
        case Device::PadButton:
            return std::any_of(pads.begin(), pads.end(), [&](const auto& p) { return p.second.buttons[code]; });
        case Device::PadAxis: return pad_axis(b.code) > 0.5f;
        }
        return false;
    }

    bool was_tapped(const Binding& b) const {
        const auto code = static_cast<std::size_t>(b.code);
        switch (b.device) {
        case Device::Key: return keys_tapped[code];
        case Device::Mouse: return mouse_tapped[code];
        case Device::PadButton: return pad_tapped[code];
        case Device::PadAxis: return false;
        }
        return false;
    }

    bool any_down(const std::vector<Binding>& bindings) const {
        return std::any_of(bindings.begin(), bindings.end(), [&](const Binding& b) { return is_down(b); });
    }

    // After every change of a device, so no press or release is lost between two steps.
    void update_actions() {
        for (ActionState& action : actions) {
            const bool raw = any_down(action.bindings);
            if (raw && !action.raw) action.press_waiting = true;
            if (!raw && action.raw) action.release_waiting = true;
            action.raw = raw;
        }
    }

    void set_key(int code, bool down) {
        if (code <= 0 || code >= SDL_SCANCODE_COUNT) return;
        const auto i = static_cast<std::size_t>(code);
        if (down && !keys[i]) keys_tapped[i] = true;
        keys[i] = down;
        update_actions();
    }
    void set_mouse_button(int code, bool down) {
        if (code <= 0 || code >= 8) return;
        const auto i = static_cast<std::size_t>(code);
        if (down && !mouse_buttons[i]) mouse_tapped[i] = true;
        mouse_buttons[i] = down;
        update_actions();
    }
    void set_pad_button(SDL_JoystickID pad, int code, bool down) {
        if (code < 0 || code >= SDL_GAMEPAD_BUTTON_COUNT) return;
        const auto i = static_cast<std::size_t>(code);
        Pad& p = pads[pad];
        if (down && !p.buttons[i]) pad_tapped[i] = true;
        p.buttons[i] = down;
        update_actions();
    }
    void set_pad_axis(SDL_JoystickID pad, int code, float value) {
        if (code < 0 || code >= SDL_GAMEPAD_AXIS_COUNT) return;
        pads[pad].axes[static_cast<std::size_t>(code)] = std::clamp(value, -1.0f, 1.0f);
        update_actions();
    }

    float axis_value(const AxisState& axis) const {
        const auto active = [&](const Binding& b) { return is_down(b) || was_tapped(b); };
        float value = 0.0f;
        if (std::any_of(axis.negative.begin(), axis.negative.end(), active)) value -= 1.0f;
        if (std::any_of(axis.positive.begin(), axis.positive.end(), active)) value += 1.0f;
        for (const Binding& b : axis.analog) {
            const float raw = pad_axis(b.code);
            // Starts at 0 at the edge of the dead zone, so there is no jump.
            const float strength = std::max(std::abs(raw) - map.dead_zone, 0.0f) / (1.0f - map.dead_zone);
            value += std::copysign(strength, raw);
        }
        return std::clamp(value, -1.0f, 1.0f);
    }

    template <class T> const T* find(const std::vector<T>& list, std::string_view name, const char* kind) const {
        for (const T& entry : list)
            if (entry.name == name) return &entry;
        const std::string key = std::format("{} {}", kind, name);
        if (warned.insert(key).second) log::warn("unknown input {} \"{}\"", kind, name);
        return nullptr;
    }
};

Result<InputMap> InputMap::from_json(const Json& j) {
    InputMap map;
    if (!j.is_object()) return Error{"input: expected an object"};
    for (const auto& [key, value] : j.items()) {
        if (key == "dead_zone") {
            if (!value.is_number() || value.get<float>() < 0.0f || value.get<float>() >= 1.0f)
                return Error{"input.dead_zone: expected a number from 0 to less than 1"};
            map.dead_zone = value.get<float>();
        } else if (key == "actions") {
            if (!value.is_object()) return Error{"input.actions: expected an object"};
            for (const auto& [name, bindings] : value.items()) {
                Result<std::vector<std::string>> list = string_list(bindings, "input.actions." + name);
                if (!list) return Error{list.error()};
                map.actions.push_back({name, std::move(list).value()});
            }
        } else if (key == "axes") {
            if (!value.is_object()) return Error{"input.axes: expected an object"};
            for (const auto& [name, parts] : value.items()) {
                const std::string where = "input.axes." + name;
                if (!parts.is_object()) return Error{where + ": expected an object"};
                AxisBinding axis{name, {}, {}, {}};
                for (const auto& [part, bindings] : parts.items()) {
                    std::vector<std::string>* target = part == "negative"   ? &axis.negative
                                                       : part == "positive" ? &axis.positive
                                                       : part == "analog"   ? &axis.analog
                                                                            : nullptr;
                    if (!target)
                        return Error{
                            std::format("{}: unknown key \"{}\" (allowed: negative, positive, analog)", where, part)};
                    Result<std::vector<std::string>> list = string_list(bindings, where + "." + part);
                    if (!list) return Error{list.error()};
                    *target = std::move(list).value();
                }
                map.axes.push_back(std::move(axis));
            }
        } else {
            return Error{std::format("input: unknown key \"{}\" (allowed: dead_zone, actions, axes)", key)};
        }
    }
    // set_map checks the binding names.
    Input check;
    if (Result<void> valid = check.set_map(map); !valid) return Error{valid.error()};
    return map;
}

Json InputMap::to_json() const {
    Json j = {{"dead_zone", shortest_double(dead_zone)}, {"actions", Json::object()}, {"axes", Json::object()}};
    for (const ActionBinding& action : actions)
        j["actions"][action.name] = action.bindings;
    for (const AxisBinding& axis : axes) {
        Json& a = j["axes"][axis.name] = Json::object();
        if (!axis.negative.empty()) a["negative"] = axis.negative;
        if (!axis.positive.empty()) a["positive"] = axis.positive;
        if (!axis.analog.empty()) a["analog"] = axis.analog;
    }
    return j;
}

Input::Input() : impl_(std::make_unique<Impl>()) {}

Input::~Input() {
    for (auto& [id, pad] : impl_->pads) {
        if (!pad.handle) continue;
        SDL_CloseGamepad(pad.handle);
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    }
}

Result<void> Input::set_map(InputMap map) {
    std::vector<ActionState> actions;
    std::vector<AxisState> axes;
    if (!(map.dead_zone >= 0.0f && map.dead_zone < 1.0f))
        return Error{"input.dead_zone: must be from 0 to less than 1"};
    for (const ActionBinding& action : map.actions) {
        const std::string where = "input.actions." + action.name;
        for (const ActionState& other : actions)
            if (other.name == action.name) return Error{where + ": defined twice"};
        Result<std::vector<Binding>> bindings = parse_bindings(action.bindings, where);
        if (!bindings) return Error{bindings.error()};
        ActionState state;
        state.name = action.name;
        state.bindings = std::move(bindings).value();
        state.raw = impl_->any_down(state.bindings);
        state.down = state.raw;
        actions.push_back(std::move(state));
    }
    for (const AxisBinding& axis : map.axes) {
        const std::string where = "input.axes." + axis.name;
        for (const AxisState& other : axes)
            if (other.name == axis.name) return Error{where + ": defined twice"};
        Result<std::vector<Binding>> negative = parse_bindings(axis.negative, where);
        if (!negative) return Error{negative.error()};
        Result<std::vector<Binding>> positive = parse_bindings(axis.positive, where);
        if (!positive) return Error{positive.error()};
        Result<std::vector<Binding>> analog = parse_bindings(axis.analog, where, true);
        if (!analog) return Error{analog.error()};
        axes.push_back(
            {axis.name, std::move(negative).value(), std::move(positive).value(), std::move(analog).value()});
    }
    impl_->map = std::move(map);
    impl_->actions = std::move(actions);
    impl_->axes = std::move(axes);
    impl_->warned.clear();
    return {};
}

const InputMap& Input::map() const { return impl_->map; }

bool Input::uses(std::string_view binding) const {
    const Result<Binding> wanted = parse_binding(binding);
    if (!wanted) return false;
    const auto has = [&](const std::vector<Binding>& bindings) {
        return std::any_of(bindings.begin(), bindings.end(), [&](const Binding& b) {
            return b.device == wanted.value().device && b.code == wanted.value().code;
        });
    };
    return std::any_of(impl_->actions.begin(), impl_->actions.end(),
                       [&](const ActionState& action) { return has(action.bindings); }) ||
           std::any_of(impl_->axes.begin(), impl_->axes.end(), [&](const AxisState& axis) {
               return has(axis.negative) || has(axis.positive) || has(axis.analog);
           });
}

void Input::handle_event(const SDL_Event& event) {
    Impl& in = *impl_;
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (!event.key.repeat) in.set_key(event.key.scancode, event.key.down);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (!in.captured) {
            in.mouse_window = {event.button.x, event.button.y};
            in.mouse_simulated.reset();
        }
        in.set_mouse_button(event.button.button, event.button.down);
        break;
    case SDL_EVENT_MOUSE_MOTION:
        in.motion_waiting += {event.motion.xrel, event.motion.yrel};
        if (!in.captured) {
            in.mouse_window = {event.motion.x, event.motion.y};
            in.mouse_simulated.reset();
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        in.wheel_waiting += event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y;
        break;
    case SDL_EVENT_GAMEPAD_ADDED: {
        if (auto known = in.pads.find(event.gdevice.which); known != in.pads.end() && known->second.handle) break;
            // Own reference, so closing the gamepad works even if the window is gone first.
        if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) break;
        SDL_Gamepad* handle = SDL_OpenGamepad(event.gdevice.which);
        if (!handle) {
            log::warn("cannot open a gamepad: {}", SDL_GetError());
            SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
            break;
        }
        in.pads[event.gdevice.which].handle = handle;
        const char* name = SDL_GetGamepadName(handle);
        log::info("gamepad connected: {}", name ? name : "unknown");
        break;
    }
    case SDL_EVENT_GAMEPAD_REMOVED: {
        auto pad = in.pads.find(event.gdevice.which);
        if (pad == in.pads.end()) break;
        if (pad->second.handle) {
            SDL_CloseGamepad(pad->second.handle);
            SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
            log::info("gamepad disconnected");
        }
        in.pads.erase(pad);
        in.update_actions();  // releases what was held on it
        break;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        in.set_pad_button(event.gbutton.which, event.gbutton.button, event.gbutton.down);
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        in.set_pad_axis(event.gaxis.which, event.gaxis.axis, static_cast<float>(event.gaxis.value) / 32767.0f);
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST: clear(); break;
    default: break;
    }
}

void Input::begin_step() {
    Impl& in = *impl_;
    for (ActionState& action : in.actions) {
        action.pressed = action.press_waiting;
        action.down = action.raw || action.press_waiting;
        // A tap that began and ended between two steps is held for one step and released in the next.
        const bool tap = action.press_waiting && !action.raw;
        action.released = action.release_waiting && !tap;
        action.release_waiting = tap;
        action.press_waiting = false;
    }
    for (AxisState& axis : in.axes)
        axis.value = in.axis_value(axis);
    in.keys_tapped.reset();
    in.mouse_tapped.reset();
    in.pad_tapped.reset();
    in.wheel = std::exchange(in.wheel_waiting, 0.0f);
    in.motion = std::exchange(in.motion_waiting, Vec2{});
}

void Input::clear() {
    Impl& in = *impl_;
    in.keys.reset();
    in.mouse_buttons.reset();
    in.keys_tapped.reset();
    in.mouse_tapped.reset();
    in.pad_tapped.reset();
    for (auto& [id, pad] : in.pads) {
        pad.buttons.reset();
        pad.axes.fill(0.0f);
    }
    in.wheel_waiting = 0.0f;
    in.motion_waiting = {};
    in.captured = false;
    in.update_actions();
}

bool Input::down(std::string_view action) const {
    const ActionState* a = impl_->find(impl_->actions, action, "action");
    return a && a->down;
}
bool Input::pressed(std::string_view action) const {
    const ActionState* a = impl_->find(impl_->actions, action, "action");
    return a && a->pressed;
}
bool Input::released(std::string_view action) const {
    const ActionState* a = impl_->find(impl_->actions, action, "action");
    return a && a->released;
}
float Input::axis(std::string_view axis) const {
    const AxisState* a = impl_->find(impl_->axes, axis, "axis");
    return a ? a->value : 0.0f;
}

Vec2 Input::mouse() const {
    if (impl_->mouse_simulated) return *impl_->mouse_simulated;
    return (impl_->mouse_window - impl_->mouse_offset) * impl_->mouse_scale;
}
float Input::wheel() const { return impl_->wheel; }

Vec2 Input::mouse_motion() const { return impl_->motion; }
void Input::capture_mouse(bool captured) { impl_->captured = captured; }
bool Input::mouse_captured() const { return impl_->captured; }

void Input::set_mouse_mapping(Vec2 offset, Vec2 scale) {
    impl_->mouse_offset = offset;
    impl_->mouse_scale = scale;
}

bool Input::gamepad_connected() const {
    return std::any_of(impl_->pads.begin(), impl_->pads.end(),
                       [](const auto& p) { return p.second.handle != nullptr; });
}

Result<void> Input::simulate(std::string_view binding, float value) {
    if (binding == "mouse:motion_x" || binding == "mouse:motion_y") {
        (binding.ends_with('x') ? impl_->motion_waiting.x : impl_->motion_waiting.y) += value;
        return {};
    }
    Result<Binding> parsed = parse_binding(binding);
    if (!parsed) return Error{parsed.error()};
    const Binding b = parsed.value();
    const bool down = value > 0.5f;
    switch (b.device) {
    case Device::Key: impl_->set_key(b.code, down); break;
    case Device::Mouse: impl_->set_mouse_button(b.code, down); break;
    case Device::PadButton: impl_->set_pad_button(0, b.code, down); break;
    case Device::PadAxis: impl_->set_pad_axis(0, b.code, value); break;
    }
    return {};
}

void Input::simulate_mouse(Vec2 screen) { impl_->mouse_simulated = screen; }

}  // namespace maze

#include "ui/scripted_input.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_video.h>
#include <imgui.h>

#include <algorithm>
#include <functional>
#include <map>

#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/platform/files.hpp"
#include "maze/platform/window.hpp"
#include "model/project_files.hpp"
#include "model/session.hpp"
#include "three/imgui_gpu.hpp"
#include "ui/editor_ui.hpp"

namespace maze::editor {

namespace {

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return text;
}

Result<ImGuiKey> find_key(const std::string& name) {
    // "ctrl" is the key for shortcuts, which is Cmd on a Mac. Dear ImGui expects the key that is really pressed.
    if (name == "ctrl" && ImGui::GetIO().ConfigMacOSXBehaviors) return ImGuiMod_Super;
    static const std::map<std::string, ImGuiKey> modifiers = {
        {"ctrl", ImGuiMod_Ctrl}, {"shift", ImGuiMod_Shift}, {"alt", ImGuiMod_Alt}};
    if (const auto it = modifiers.find(name); it != modifiers.end()) return it->second;
    for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_NamedKey_END; ++key)
        if (lower(ImGui::GetKeyName(static_cast<ImGuiKey>(key))) == name) return static_cast<ImGuiKey>(key);
    return Error{"unknown key \"" + name + "\""};
}

Result<int> find_button(const std::string& name) {
    if (name == "left") return 0;
    if (name == "right") return 1;
    if (name == "middle") return 2;
    return Error{"unknown mouse button \"" + name + "\""};
}

Vec3 position_of(const Json& value) {
    if (value.size() == 3) return value.get<Vec3>();
    const Vec2 flat = value.get<Vec2>();
    return {flat.x, flat.y, 0.0f};
}

// Also finds the parts of prefab instances.
EntityKey find_entity(SceneDocument& document, const std::string& name, const Registry& registry) {
    for (const Entity e : registry.entities())
        if (const Name* found = registry.try_get<Name>(e); found && found->value == name) return document.key_of(e);
    return kNoEntity;
}

template <class T> Result<void> drop(const Result<T>& result) {
    if (!result) return Error{result.error()};
    return {};
}

}  // namespace

Result<ScriptedInput> ScriptedInput::load(const std::filesystem::path& file) {
    Result<std::string> text = read_text(file);
    if (!text) return Error{text.error()};
    Result<Json> json = parse_json(text.value(), path_to_utf8(file));
    if (!json) return Error{json.error()};
    if (!json.value().is_array()) return Error{path_to_utf8(file) + " must contain a list of steps"};
    return ScriptedInput(std::move(json).value());
}

void ScriptedInput::before_frame() const {
    ImGuiIO& io = ImGui::GetIO();
    // Same time in every run: on a slow machine two clicks would otherwise be too far apart for a double click.
    io.DeltaTime = 1.0f / 60.0f;
    io.AddMousePosEvent(mouse_.x, mouse_.y);
}

Result<void> ScriptedInput::run_step(EditorSession* session, EditorUi* ui) {
    if (wait_ > 0) {
        --wait_;
        return {};
    }
    if (next_ >= steps_.size()) return {};
    const std::size_t index = next_;
    Result<void> done;
    try {
        done = run(steps_[index], session, ui);
    } catch (const Json::exception& e) { done = Error{e.what()}; }
    if (!done) return Error{"step " + std::to_string(index + 1) + " " + steps_[index].dump() + ": " + done.error()};
    if (part_ == 0) ++next_;
    return {};
}

Result<void> ScriptedInput::run(const Json& step, EditorSession* session, EditorUi* ui) {
    ImGuiIO& io = ImGui::GetIO();
    if (!step.is_object() || step.empty()) return Error{"a step must be an object"};
    if (step.contains("wait")) {
        wait_ = std::max(0, step.at("wait").get<int>() - 1);
        return {};
    }
    if (step.contains("mouse")) {
        mouse_ = step.at("mouse").get<Vec2>();
        return {};
    }
    if (step.contains("wheel")) {
        io.AddMouseWheelEvent(0.0f, step.at("wheel").get<float>());
        return {};
    }
    for (const char* kind : {"down", "up", "click"}) {
        if (!step.contains(kind)) continue;
        Result<int> button = find_button(step.at(kind).get<std::string>());
        if (!button) return Error{button.error()};
        const bool click = std::string_view(kind) == "click";
        io.AddMouseButtonEvent(button.value(), std::string_view(kind) == "down" || (click && part_ == 0));
        part_ = click && part_ == 0 ? 1 : 0;  // released in the next frame
        return {};
    }
    if (step.contains("key")) {
        const std::string text = lower(step.at("key").get<std::string>());
        const bool down = part_ == 0;
        for (std::size_t start = 0; start <= text.size();) {
            const std::size_t end = std::min(text.find('+', start), text.size());
            Result<ImGuiKey> key = find_key(text.substr(start, end - start));
            if (!key) return Error{key.error()};
            io.AddKeyEvent(key.value(), down);
            start = end + 1;
        }
        part_ = down ? 1 : 0;
        return {};
    }
    if (step.contains("text")) {
        io.AddInputCharactersUTF8(step.at("text").get<std::string>().c_str());
        return {};
    }
    if (!session) return Error{"this step needs an open project"};
    return run_in_project(step, *session, *ui);
}

Result<void> ScriptedInput::run_in_project(const Json& step, EditorSession& session, EditorUi& ui) {
    const auto move_to = [&](const std::optional<Vec2>& place) -> Result<void> {
        if (!place) return Error{"this place cannot be seen"};
        mouse_ = *place;
        return {};
    };
    if (step.contains("mouse_world") && step.at("mouse_world").size() == 3)
        return move_to(ui.world_to_window(step.at("mouse_world").get<Vec3>()));
    if (step.contains("mouse_handle")) return move_to(ui.gizmo_to_window(step.at("mouse_handle").get<std::string>()));
    if (step.contains("mouse_axis")) return move_to(ui.axis_button_to_window(step.at("mouse_axis").get<std::string>()));
    if (step.contains("mouse_row")) {
        // "offset": 0 is the middle of the row, -8 its upper and 8 its lower edge.
        std::optional<Vec2> place = ui.entity_row(
            find_entity(session.document(), step.at("mouse_row").get<std::string>(), session.engine().registry()));
        if (place) *place += step.value("offset", Vec2{});
        return move_to(place);
    }
    if (step.contains("mouse_asset")) return move_to(ui.asset_row(step.at("mouse_asset").get<std::string>()));
    if (step.contains("mouse_world")) {
        mouse_ = ui.panel_to_window(ui.camera().to_panel(step.at("mouse_world").get<Vec2>()));
        return {};
    }
    if (step.contains("game_key")) {
        // A real system event, which reaches the running game too.
        SDL_Event event{};
        const bool down = step.value("pressed", true);
        event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.down = down;
        event.key.windowID = SDL_GetWindowID(session.engine().window().native());
        event.key.scancode = SDL_GetScancodeFromName(step.at("game_key").get<std::string>().c_str());
        if (event.key.scancode == SDL_SCANCODE_UNKNOWN) return Error{"unknown key"};
        event.key.key = SDL_GetKeyFromScancode(event.key.scancode, SDL_KMOD_NONE, false);
        SDL_PushEvent(&event);
        return {};
    }
    if (step.contains("game_click")) {
        // A real click at the place of the mouse, which the editor and the running game see.
        Result<int> button = find_button(step.at("game_click").get<std::string>());
        if (!button) return Error{button.error()};
        SDL_Event event{};
        event.type = part_ == 0 ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.windowID = SDL_GetWindowID(session.engine().window().native());
        event.button.down = part_ == 0;
        event.button.button = static_cast<Uint8>(button.value() == 0   ? SDL_BUTTON_LEFT
                                                 : button.value() == 1 ? SDL_BUTTON_RIGHT
                                                                       : SDL_BUTTON_MIDDLE);
        event.button.x = mouse_.x;
        event.button.y = mouse_.y;
        SDL_PushEvent(&event);
        part_ = part_ == 0 ? 1 : 0;
        return {};
    }
    if (step.contains("ime_text")) {
        // What the system sends for a finished word of an input method.
        SDL_Event event{};
        event.type = SDL_EVENT_TEXT_INPUT;
        event.text.windowID = SDL_GetWindowID(session.engine().window().native());
        event.text.text = step.at("ime_text").get_ref<const std::string&>().c_str();  // steps_ keeps it
        SDL_PushEvent(&event);
        return {};
    }
    if (step.contains("close_window")) {
        SDL_Event event{};
        event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
        event.window.windowID = SDL_GetWindowID(session.engine().window().native());
        SDL_PushEvent(&event);
        return {};
    }
    if (step.contains("screenshot")) {
        session.engine().request_screenshot(path_from_utf8(step.at("screenshot").get<std::string>()));
        return {};
    }
    if (step.contains("expect")) return check(step.at("expect"), session, ui);
    if (step.contains("command")) return run_command(step.at("command").get<std::string>(), step, session, ui);
    return Error{"unknown step"};
}

Result<void> ScriptedInput::run_command(const std::string& name, const Json& step, EditorSession& session,
                                        EditorUi& ui) {
    SceneDocument& document = session.document();
    const auto text = [&](const char* key) { return step.at(key).get<std::string>(); };
    const auto asset = [&](const char* key) { return step.at(key).get<AssetId>(); };
    for (const char* needs_selection : {"delete", "duplicate", "save_prefab", "add_component", "set"})
        if (name == needs_selection && document.selection().empty()) return Error{"no entity is selected"};
    if (name == "play") return session.play();
    if (name == "stop") return session.stop();
    if (name == "pause") return session.set_paused(true), Result<void>{};
    if (name == "resume") return session.set_paused(false), Result<void>{};
    if (name == "step") return session.step(), Result<void>{};
    if (name == "undo") return document.undo();
    if (name == "redo") return document.redo();
    if (name == "save") return session.save();
    if (name == "save_as") return session.save_as(text("name"));
    if (name == "new_scene") {
        const std::string kind = step.value("dimension", "");
        return kind.empty() ? session.new_scene() : session.new_scene(kind == "3d" ? Dimension::Three : Dimension::Two);
    }
    if (name == "new_material") return drop(session.create_material(text("name")));
    if (name == "set_material") return session.set_material(document.primary(), asset("asset"));
    if (name == "select_asset") return ui.select_asset(asset("asset")), Result<void>{};
    if (name == "gizmo") {
        const std::string mode = step.value("mode", "move");
        if (mode != "move" && mode != "turn" && mode != "scale") return Error{"unknown mode"};
        ui.set_gizmo(mode == "move"   ? GizmoMode::Move
                     : mode == "turn" ? GizmoMode::Rotate
                                      : GizmoMode::Scale,
                     step.value("local", false));
        return {};
    }
    if (name == "lose_graphics") {
        if (!session.project_is_3d()) return Error{"only in 3D projects"};
        return lose_graphics(session.engine().renderer()), Result<void>{};
    }
    if (name == "unlink_prefab") return session.unlink_prefab(document.primary());
    if (name == "apply_prefab") return session.apply_to_prefab(document.primary());
    if (name == "open_scene") return session.open_scene(asset("scene"));
    if (name == "delete") return document.remove(document.selection());
    if (name == "duplicate")
        return document.duplicate(document.selection(), step.contains("offset") ? position_of(step.at("offset"))
                                                        : session.is_3d()       ? Vec3{}
                                                                                : Vec3{16.0f, 16.0f, 0.0f});
    if (name == "import") return drop(session.import_file(path_from_utf8(text("file"))));
    if (name == "new_script") return drop(session.create_script(text("name")));
    if (name == "save_prefab") return drop(session.save_as_prefab(document.primary(), text("name")));
    if (name == "place") return drop(session.place_asset(asset("asset"), position_of(step.at("position"))));
    if (name == "create") {
        EntityKey parent = kNoEntity;
        if (step.contains("parent")) {
            parent = find_entity(document, text("parent"), session.engine().registry());
            if (parent == kNoEntity) return Error{"there is no such parent"};
        }
        for (const EntityTemplate& entity : entity_templates(document.dimension()))
            if (entity.label == text("entity"))
                return drop(session.create_from_template(entity, position_of(step.at("position")), parent));
        return Error{"unknown kind of entity"};
    }
    if (name == "add_component") return document.add_component(document.selection(), text("component"));
    if (name == "set")
        return document.set_field(document.selection(), text("component"), text("field"), step.at("value"));
    if (name == "select") {
        const EntityKey key = find_entity(document, text("name"), session.engine().registry());
        if (key == kNoEntity) return Error{"there is no such entity"};
        document.select(key);
        return {};
    }
    if (name == "view" && session.is_3d()) {
        ui.camera_3d().place(step.at("position").get<Vec3>(), step.at("target").get<Vec3>());
        return {};
    }
    if (name == "view") {
        ui.camera().look_at(step.at("center").get<Vec2>());
        if (step.contains("zoom")) ui.camera().set_zoom(step.at("zoom").get<float>());
        return {};
    }
    if (name == "show") return ui.show_panel(text("panel")), Result<void>{};
    if (name == "project_settings") return ui.open_project_settings(), Result<void>{};
    return Error{"unknown command"};
}

Result<void> ScriptedInput::check(const Json& expected, EditorSession& session, const EditorUi& ui) {
    SceneDocument& document = session.document();
    const auto compare = [](const std::string& what, const Json& found, const Json& wanted) -> Result<void> {
        if (found == wanted) return {};
        return Error{what + " is " + found.dump() + ", not " + wanted.dump()};
    };
    for (const auto& [what, wanted] : expected.items()) {
        Result<void> same;
        if (what == "entities")
            same = compare(what, session.engine().registry().size(), wanted);
        else if (what == "playing")
            same = compare(what, session.playing(), wanted);
        else if (what == "paused")
            same = compare(what, session.paused(), wanted);
        else if (what == "dirty")
            same = compare(what, document.dirty(), wanted);
        else if (what == "scene")
            same = compare(what, session.scene_title(), wanted);
        else if (what == "mouse_captured")
            same = compare(what, ui.game_has_mouse(), wanted);
        else if (what == "parents") {
            // {"name": "name of the parent"}, or null
            const Registry& registry = session.engine().registry();
            for (const auto& [name, parent] : wanted.items()) {
                const Entity e = find_by_name(registry, name);
                if (!registry.valid(e)) return Error{"there is no entity " + name};
                const Name* found =
                    registry.valid(registry.parent(e)) ? registry.try_get<Name>(registry.parent(e)) : nullptr;
                same = compare("the parent of " + name, found ? Json(found->value) : Json(), parent);
                if (!same) return same;
            }
        } else if (what == "selection") {
            Json names = Json::array();
            for (const EntityKey key : document.selection())
                names.push_back(document.name(key));
            same = compare(what, names, wanted);
        } else if (what == "positions") {
            // {"name": [x, y]}, also in play mode; within one unit
            const Registry& registry = session.engine().registry();
            for (const auto& [name, position] : wanted.items()) {
                const Transform* transform = registry.try_get<Transform>(find_by_name(registry, name));
                if (!transform) return Error{"there is no entity " + name + " with a position"};
                if (position.size() == 3) {  // metres in the world
                    const Vec3 place = world_transform(registry, find_by_name(registry, name)).position;
                    if (length(place - position.get<Vec3>()) > 0.02f)
                        return Error{name + " is at " + Json(place).dump() + ", not " + position.dump()};
                    continue;
                }
                if (length(transform->position.xy() - position.get<Vec2>()) > 1.0f)
                    return Error{name + " is at " + Json(transform->position).dump() + ", not " + position.dump()};
            }
        } else if (what == "fields") {
            // {"name": {"Component": {"field": value}}}
            const Registry& registry = session.engine().registry();
            for (const auto& [name, components] : wanted.items()) {
                const Entity e = find_by_name(registry, name);
                for (const auto& [component, fields] : components.items()) {
                    const ComponentInfo* info = session.engine().components().find(component);
                    const void* data = info && registry.valid(e) ? info->const_data(registry, e) : nullptr;
                    if (!data) return Error{name + " has no " + component};
                    for (const auto& [field, value] : fields.items()) {
                        const FieldInfo* found = info->find_field(field);
                        if (!found) return Error{component + " has no field " + field};
                        same = compare(name + "." + component + "." + field, found->get(data), value);
                        if (!same) return same;
                    }
                }
            }
        } else {
            return Error{"unknown check \"" + what + "\""};
        }
        if (!same) return same;
    }
    return {};
}

}  // namespace maze::editor

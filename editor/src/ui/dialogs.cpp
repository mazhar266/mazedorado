// Dialogs. One at a time; they are modal.
#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <span>

#include "maze/assets/asset_manager.hpp"
#include "maze/runtime/systems3d.hpp"
#include "maze/runtime/version.hpp"
#include "ui/editor_ui.hpp"
#include "ui/imgui_layer.hpp"

namespace maze::editor {

namespace {

const char* dialog_title(int dialog) {
    static constexpr const char* kTitles[] = {"",
                                              "Open project",
                                              "New project",
                                              "Open scene",
                                              "Save scene as",
                                              "Import files",
                                              "New script",
                                              "Save as prefab",
                                              "Unsaved changes",
                                              "Remove asset",
                                              "Project settings",
                                              "Keyboard and mouse",
                                              "New material",
                                              "About Mazedorado"};
    return kTitles[dialog];
}

std::string join(const std::vector<std::string>& list) {
    std::string text;
    for (const std::string& item : list)
        text += (text.empty() ? "" : ", ") + item;
    return text;
}

std::vector<std::string> split(std::string_view text) {
    std::vector<std::string> parts;
    std::string part;
    for (const char c : text) {
        if (c == ',' || c == ' ') {
            if (!part.empty()) parts.push_back(std::move(part));
            part.clear();
        } else {
            part += c;
        }
    }
    if (!part.empty()) parts.push_back(std::move(part));
    return parts;
}

}  // namespace

void choose_dimension(NewProject& project) {
    if (!built_with_3d()) return;
    ImGui::SameLine(0.0f, ImGui::GetFontSize() * 1.5f);  // beside the name
    const bool was_3d = project.dimension == Dimension::Three;
    int kind = was_3d ? 1 : 0;
    ImGui::RadioButton("2D", &kind, 0);
    ImGui::SetItemTooltip("Sprites, tilemaps and 2D physics. Runs on every computer.");
    ImGui::SameLine();
    ImGui::RadioButton("3D", &kind, 1);
    ImGui::SetItemTooltip("Models, light and 3D physics. Menus and other scenes can still be 2D.");
    const bool is_3d = kind == 1;
    if (is_3d == was_3d) return;
    project.dimension = is_3d ? Dimension::Three : Dimension::Two;
    // Another good size, unless the user has chosen one.
    const NewProject standard;
    if (is_3d && project.width == standard.width && project.height == standard.height) {
        project.width = 1280;
        project.height = 720;
    } else if (!is_3d && project.width == 1280 && project.height == 720) {
        project.width = standard.width;
        project.height = standard.height;
    }
}

void EditorUi::open_dialog(Dialog dialog) {
    dialog_ = dialog;
    dialog_opened_ = false;
    dialog_frames_ = 0;
    dialog_error_.clear();
    dialog_text_.clear();
    const std::filesystem::path project = session_->engine().project().dir;
    std::error_code error;
    const std::filesystem::path beside = std::filesystem::absolute(project, error).lexically_normal().parent_path();
    switch (dialog) {
    case Dialog::OpenProject: browser_.open(FileBrowser::Mode::Folder, beside); break;
    case Dialog::NewProject:
        browser_.open(FileBrowser::Mode::Folder, beside);
        new_project_ = {};
        new_project_.dimension = session_->engine().project().dimension;
        if (new_project_.dimension == Dimension::Three) new_project_.width = 1280, new_project_.height = 720;
        break;
    case Dialog::Import:
        browser_.open(FileBrowser::Mode::Files, home_dir(), session_->engine().project().dimension);
        break;
    case Dialog::SaveSceneAs: dialog_text_ = session_->scene_has_file() ? "" : "level"; break;
    case Dialog::NewScript: dialog_text_ = "script"; break;
    case Dialog::NewMaterial: dialog_text_ = "material"; break;
    case Dialog::SavePrefab: dialog_text_ = doc().name(dialog_entity_); break;
    default: break;
    }
}

void EditorUi::open_project_settings() {
    settings_ = session_->engine().project();
    open_dialog(Dialog::ProjectSettings);
}

void EditorUi::close_dialog() {
    dialog_ = Dialog::None;
    after_save_as_ = nullptr;
    ImGui::CloseCurrentPopup();
}

bool EditorUi::dialog_buttons(const char* accept, bool enabled, bool enter_accepts) {
    if (!dialog_error_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, {1.0f, 0.55f, 0.5f, 1.0f});
        ImGui::TextWrapped("%s", dialog_error_.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();
    ImGui::BeginDisabled(!enabled);
    const ImVec2 size{ImGui::GetFontSize() * 8.0f, 0.0f};
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    const bool keys = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows | ImGuiFocusedFlags_NoPopupHierarchy);
    const bool enter =
        enter_accepts && keys && enabled && !browser_.used_enter() && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
    const bool accepted = ImGui::Button(accept, size) || enter;
    ImGui::PopStyleColor();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel", size) || (keys && !escape_used_ && ImGui::IsKeyPressed(ImGuiKey_Escape, false)))
        close_dialog();
    return accepted;
}

void EditorUi::draw_dialogs() {
    if (dialog_ == Dialog::None) return;
    const char* title = dialog_title(static_cast<int>(dialog_));
    if (!dialog_opened_) {
        ImGui::OpenPopup(title);
        dialog_opened_ = true;
    }
    const float unit = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                            ++dialog_frames_ < 4 ? ImGuiCond_Always : ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::SetNextWindowSizeConstraints({unit * 26.0f, 0.0f}, {unit * 60.0f, unit * 44.0f});
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const float width = unit * 34.0f;
    const auto name_input = [&](const char* label) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(unit * 22.0f);
        ImGui::InputText(label, &dialog_text_);
    };
    // Closes on success and shows the error in the dialog otherwise.
    const auto finish = [&](const Result<void>& result) {
        if (result)
            close_dialog();
        else
            dialog_error_ = result.error();
        return result.ok();
    };
    const auto dropped = [](const auto& result) -> Result<void> {
        if (!result) return Error{result.error()};
        return {};
    };

    switch (dialog_) {
    case Dialog::None: break;
    case Dialog::OpenProject: {
        ImGui::TextUnformatted("Open the folder that contains project.json.");
        ImGui::Dummy({width, 0.0f});
        browser_.draw(unit * 18.0f);
        const bool ready = is_project(browser_.folder());
        if (dialog_buttons("Open", ready) || (browser_.activated() && ready)) {
            const std::filesystem::path folder = browser_.folder();
            close_dialog();
            action([this, folder]() -> Result<void> {
                if_saved([this, folder] { request_ = {Request::Kind::OpenProject, folder, {}}; });
                return {};
            });
        }
        break;
    }
    case Dialog::NewProject: {
        ImGui::InputText("Name", &new_project_.name);
        choose_dimension(new_project_);
        int size[2] = {new_project_.width, new_project_.height};
        if (ImGui::InputInt2("Screen size", size)) {
            new_project_.width = size[0];
            new_project_.height = size[1];
        }
        ImGui::TextUnformatted("A new folder is made in:");
        ImGui::Dummy({width, 0.0f});
        browser_.draw(unit * 13.0f);
        new_project_.dir = browser_.folder() / path_from_utf8(project_slug(new_project_.name));
        ImGui::TextDisabled("%s", new_project_.name.empty() ? "" : path_to_utf8(new_project_.dir).c_str());
        if (dialog_buttons("Create", !new_project_.name.empty(), false) && finish(create_project(new_project_)))
            action([this]() -> Result<void> {
                if_saved([this] { request_ = {Request::Kind::OpenProject, new_project_.dir, {}}; });
                return {};
            });
        break;
    }
    case Dialog::OpenScene: {
        bool twice = false;
        if (ImGui::BeginChild("##scenes", {width * 0.8f, unit * 14.0f}, ImGuiChildFlags_Borders)) {
            for (const AssetInfo& info : session_->engine().assets().entries("scene")) {
                if (ImGui::Selectable(info.id.str().c_str(), info.id == dialog_asset_,
                                      ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_NoAutoClosePopups)) {
                    dialog_asset_ = info.id;
                    twice = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
                }
            }
        }
        ImGui::EndChild();
        const AssetInfo* info = session_->engine().assets().info(dialog_asset_);
        const bool ready = info && info->type == "scene";
        if (dialog_buttons("Open", ready) || twice) {
            const AssetInfo chosen = *info;
            close_dialog();
            open_asset(chosen);
        }
        break;
    }
    case Dialog::SaveSceneAs:
        name_input("Name");
        if (dialog_text_.empty())
            ImGui::TextDisabled("Type a name for the new scene.");
        else
            ImGui::TextDisabled("Saved as scenes/%s", make_slug(dialog_text_).c_str());
        if (dialog_buttons("Save", !dialog_text_.empty())) {
            const std::function<void()> then = after_save_as_;
            if (finish(session_->save_as(dialog_text_))) {
                notify("Saved " + session_->scene_title());
                if (then) then();
            }
        }
        break;
    case Dialog::Import: {
        ImGui::TextUnformatted(
            shortcut_label("The files are copied into the project. Hold Ctrl to select several.").c_str());
        ImGui::Dummy({width, 0.0f});
        browser_.draw(unit * 18.0f);
        if (dialog_buttons("Import", !browser_.selected().empty()) || browser_.activated()) {
            std::string problems;
            std::size_t count = 0;
            for (const std::filesystem::path& file : browser_.selected()) {
                Result<AssetId> id = session_->import_file(file);
                if (id) {
                    selected_asset_ = scroll_asset_ = id.value();
                    ++count;
                } else {
                    problems += (problems.empty() ? "" : "\n") + id.error();
                }
            }
            if (count > 0) notify("Imported " + std::to_string(count) + (count == 1 ? " file" : " files"));
            if (problems.empty())
                close_dialog();
            else
                dialog_error_ = problems;
        }
        break;
    }
    case Dialog::NewScript:
        name_input("Name");
        ImGui::TextDisabled("Written to scripts/%s.lua", make_slug(dialog_text_).c_str());
        if (dialog_buttons("Create", !dialog_text_.empty())) {
            Result<AssetId> id = session_->create_script(dialog_text_);
            if (finish(dropped(id))) {
                selected_asset_ = scroll_asset_ = id.value();
                notify("Created " + id.value().str() + ". Double click it to edit it.");
            }
        }
        break;
    case Dialog::NewMaterial:
        name_input("Name");
        ImGui::TextDisabled("Written to materials/%s.json", make_slug(dialog_text_).c_str());
        if (dialog_buttons("Create", !dialog_text_.empty())) {
            Result<AssetId> id = session_->create_material(dialog_text_);
            if (finish(dropped(id))) {
                selected_asset_ = scroll_asset_ = id.value();
                focus_panel_ = "Assets";
                notify("Created " + id.value().str() + ". Drag it onto an entity.");
            }
        }
        break;
    case Dialog::SavePrefab:
        if (doc().entity(dialog_entity_) &&
            !session_->engine().registry().children(doc().entity(dialog_entity_)).empty())
            ImGui::TextWrapped("The entity and everything below it become an instance of the new prefab.");
        else
            ImGui::TextWrapped("The entity becomes an instance of the new prefab.");
        name_input("Name");
        if (dialog_buttons("Save", !dialog_text_.empty())) {
            Result<AssetId> id = session_->save_as_prefab(dialog_entity_, dialog_text_);
            if (finish(dropped(id))) {
                selected_asset_ = scroll_asset_ = id.value();
                notify("Saved " + id.value().str());
            }
        }
        break;
    case Dialog::Unsaved: {
        ImGui::Text("Save the changes to %s?", session_->scene_title().c_str());
        ImGui::Spacing();
        const ImVec2 size{unit * 8.0f, 0.0f};
        const std::function<void()> next = after_unsaved_;
        if (ImGui::Button("Save", size) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
            close_dialog();
            save(next);
        }
        ImGui::SameLine();
        if (ImGui::Button("Do not save", size)) {
            close_dialog();
            next();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", size) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) close_dialog();
        break;
    }
    case Dialog::RemoveAsset:
        ImGui::PushTextWrapPos(width);
        ImGui::TextWrapped("Remove %s from the project? The file stays on the disk. Other scenes, prefabs and scripts "
                           "that use it will report an error.",
                           dialog_asset_.str().c_str());
        ImGui::PopTextWrapPos();
        if (dialog_buttons("Remove")) finish(session_->remove_asset(dialog_asset_));
        break;
    case Dialog::ProjectSettings: draw_project_settings(); break;
    case Dialog::Shortcuts: {
        static constexpr const char* kKeys[][2] = {
            {"Click, Ctrl+click", "select, add to the selection"},
            {"Drag an entity", "move it; hold Alt to switch snapping"},
            {"Drag on empty space, Shift+drag", "select everything in a rectangle"},
            {"Right or middle button, drag", "move the view"},
            {"Mouse wheel", "zoom"},
            {"Right click", "menu"},
            {"Arrow keys", "move the selection by one grid step; with Shift by 1"},
            {"F", "look at the selection"},
            {"G", "show or hide the grid"},
            {"F2", "rename"},
            {"Del", "delete"},
            {"Ctrl+D, Ctrl+C, Ctrl+X, Ctrl+V", "duplicate, copy, cut, paste"},
            {"Ctrl+Z, Ctrl+Y", "undo, redo"},
            {"Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S", "new, open, save, save as"},
            {"F5, F6, F10", "play or stop, pause, one step"},
        };
        static constexpr const char* kKeys3D[][2] = {
            {"Click, Ctrl+click", "select, add to the selection"},
            {"Drag on empty space", "select everything in a rectangle"},
            {"Right button, drag", "look around"},
            {"Right button with W A S D, Q E", "fly; with Shift faster, the wheel changes the speed"},
            {"Middle button, drag", "move the view"},
            {"Alt+drag", "turn around the middle"},
            {"Mouse wheel", "closer, further away"},
            {"Right click", "menu"},
            {"W, E, R", "handles to move, turn, scale; Alt switches snapping"},
            {"X", "axes of the world or of the entity"},
            {"Arrow keys, Page up, Page down", "move the selection by one step"},
            {"F", "look at the selection"},
            {"G", "show or hide the grid"},
            {"F2", "rename"},
            {"Del", "delete"},
            {"Ctrl+D, Ctrl+C, Ctrl+X, Ctrl+V", "duplicate, copy, cut, paste"},
            {"Ctrl+Z, Ctrl+Y", "undo, redo"},
            {"Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S", "new, open, save, save as"},
            {"F5, F6, F10", "play or stop, pause, one step"},
            {"Esc while playing", "take the mouse back from the game"},
        };
        const auto keys =
            session_->is_3d() ? std::span<const char* const[2]>(kKeys3D) : std::span<const char* const[2]>(kKeys);
        if (ImGui::BeginTable("##keys", 2)) {
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, unit * 22.0f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, unit * 32.0f);
            for (const auto& row : keys) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(shortcut_label(row[0]).c_str());
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", row[1]);
            }
            ImGui::EndTable();
        }
        if (ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) close_dialog();
        break;
    }
    case Dialog::About: {
        const GraphicsInfo graphics = graphics_info(session_->engine().renderer());
        std::string card = graphics.adapter.empty() ? graphics.backend : graphics.adapter + ", " + graphics.backend;
        if (graphics.software) card += " (drawn by the processor, which is slow)";
        ImGui::TextUnformatted(engine_version_text().c_str());
        ImGui::Spacing();
        ImGui::PushTextWrapPos(width);
        ImGui::Text("Graphics: %s", card.c_str());
        ImGui::TextUnformatted("Free software with the MIT licence: you may also sell the games that you make with it. "
                               "The licences of the libraries in it are in the folder licenses of the package.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (ImGui::Button("Copy")) ImGui::SetClipboardText((engine_version_text() + "\nGraphics: " + card).c_str());
        ImGui::SetItemTooltip("Copies the version and the graphics card, for a report about a problem");
        ImGui::SameLine();
        if (ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) close_dialog();
        break;
    }
    }
    ImGui::EndPopup();
}

void EditorUi::draw_project_settings() {
    Project& p = *settings_;
    const float unit = ImGui::GetFontSize();
    ImGui::PushItemWidth(unit * 16.0f);
    if (section("Game", true)) {
        ImGui::InputText("Name", &p.name);
        if (ImGui::BeginCombo("Start scene", p.start_scene.str().c_str())) {
            for (const AssetInfo& info : session_->engine().assets().entries("scene"))
                if (ImGui::Selectable(info.id.str().c_str(), info.id == p.start_scene)) p.start_scene = info.id;
            ImGui::EndCombo();
        }
        if (ImGui::BeginCombo("Startup script", p.startup_script.empty() ? "(none)" : p.startup_script.str().c_str())) {
            if (ImGui::Selectable("(none)", p.startup_script.empty())) p.startup_script = {};
            for (const AssetInfo& info : session_->engine().assets().entries("script"))
                if (ImGui::Selectable(info.id.str().c_str(), info.id == p.startup_script)) p.startup_script = info.id;
            ImGui::EndCombo();
        }
    }
    if (section("Screen", true)) {
        int size[2] = {p.window.width, p.window.height};
        if (ImGui::InputInt2("Screen size", size)) {
            p.window.width = std::clamp(size[0], 1, 8192);
            p.window.height = std::clamp(size[1], 1, 8192);
        }
        ImGui::SetItemTooltip("What the game sees. The window can be larger.");
        ImGui::DragFloat("Window scale", &p.window.scale, 0.05f, 0.25f, 8.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        if (p.dimension == Dimension::Three) {
            constexpr const char* kFits[] = {"Black bars", "Fill the window"};
            int fit = p.window.fit == ScreenFit::Expand ? 1 : 0;
            if (ImGui::Combo("Other window shapes", &fit, kFits, 2))
                p.window.fit = fit == 1 ? ScreenFit::Expand : ScreenFit::Bars;
            ImGui::SetItemTooltip(
                "Fill the window: the screen gets more units on its longer side, so give things on the screen an\n"
                "anchor. The editor always plays with the screen size above.");
        }
        ImGui::Checkbox("Resizable", &p.window.resizable);
        ImGui::SameLine();
        ImGui::Checkbox("Full screen", &p.window.fullscreen);
        ImGui::SameLine();
        ImGui::Checkbox("Vertical sync", &p.window.vsync);
        float color[3] = {static_cast<float>(p.clear_color.r) / 255.0f, static_cast<float>(p.clear_color.g) / 255.0f,
                          static_cast<float>(p.clear_color.b) / 255.0f};
        if (ImGui::ColorEdit3("Background", color)) {
            const auto byte = [](float v) {
                return static_cast<std::uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
            };
            p.clear_color = {byte(color[0]), byte(color[1]), byte(color[2]), 255};
        }
    }
    if (p.dimension == Dimension::Three && section("3D picture", true)) {
        // Other keys of "graphics" stay as they are.
        const std::string quality = p.graphics_3d.value("quality", "high");
        if (ImGui::BeginCombo("Quality", quality.c_str())) {
            for (const char* choice : {"low", "medium", "high", "ultra"})
                if (ImGui::Selectable(choice, quality == choice)) p.graphics_3d["quality"] = choice;
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("Shadows, smooth edges and other effects. high needs a good graphics card,\n"
                              "ultra one of the fastest. The effects of a scene are in its Environment.");
    }
    if (section("Physics and sound", true)) {
        if (p.dimension == Dimension::Three) {
            float gravity_3d[3] = {p.gravity_3d.x, p.gravity_3d.y, p.gravity_3d.z};
            if (ImGui::DragFloat3("Gravity in 3D", gravity_3d, 0.1f, 0.0f, 0.0f, "%.5g"))
                p.gravity_3d = {gravity_3d[0], gravity_3d[1], gravity_3d[2]};
            ImGui::SetItemTooltip("Metres per second squared. On the earth: 0, -9.81, 0.");
        }
        float gravity[2] = {p.physics.gravity.x, p.physics.gravity.y};
        if (ImGui::DragFloat2(p.dimension == Dimension::Three ? "Gravity in 2D" : "Gravity", gravity, 5.0f, 0.0f, 0.0f,
                              "%.5g"))
            p.physics.gravity = {gravity[0], gravity[1]};
        ImGui::SetItemTooltip("World units per second squared. For a platformer, try 0 and 900.");
        ImGui::SliderFloat("Volume", &p.audio.master_volume, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    }
    if (section("Input", false)) {
        ImGui::TextDisabled("Bindings: key:space  mouse:left  pad:south, with commas between them");
        const auto bindings = [&](const char* id, const char* hint, std::vector<std::string>& list) {
            std::string text = ImGui::GetID(id) == input_id_ ? input_text_ : join(list);
            ImGui::SetNextItemWidth(-1.0f);
            if (ImGui::InputTextWithHint(id, hint, &text)) list = split(text);
            if (ImGui::IsItemActive()) {
                input_id_ = ImGui::GetID(id);
                input_text_ = text;
            } else if (input_id_ == ImGui::GetID(id)) {
                input_id_ = 0;
            }
        };
        std::optional<std::size_t> remove;
        if (ImGui::BeginTable("##actions", 3)) {
            ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, unit * 7.0f);
            ImGui::TableSetupColumn("Bindings", ImGuiTableColumnFlags_WidthFixed, unit * 26.0f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, unit * 2.0f);
            ImGui::TableHeadersRow();
            for (std::size_t i = 0; i < p.input.actions.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::InputText("##name", &p.input.actions[i].name);
                ImGui::TableNextColumn();
                bindings("##bindings", "key:space", p.input.actions[i].bindings);
                ImGui::TableNextColumn();
                if (ImGui::Button("x")) remove = i;
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (remove) p.input.actions.erase(p.input.actions.begin() + static_cast<std::ptrdiff_t>(*remove));
        if (ImGui::Button("+ Action")) p.input.actions.push_back({"action", {}});
        remove.reset();
        if (ImGui::BeginTable("##axes", 5)) {
            ImGui::TableSetupColumn("Axis", ImGuiTableColumnFlags_WidthFixed, unit * 7.0f);
            ImGui::TableSetupColumn("-1", ImGuiTableColumnFlags_WidthFixed, unit * 9.0f);
            ImGui::TableSetupColumn("+1", ImGuiTableColumnFlags_WidthFixed, unit * 9.0f);
            ImGui::TableSetupColumn("Stick", ImGuiTableColumnFlags_WidthFixed, unit * 7.0f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, unit * 2.0f);
            ImGui::TableHeadersRow();
            for (std::size_t i = 0; i < p.input.axes.size(); ++i) {
                AxisBinding& axis = p.input.axes[i];
                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::InputText("##name", &axis.name);
                ImGui::TableNextColumn();
                bindings("##negative", "key:left", axis.negative);
                ImGui::TableNextColumn();
                bindings("##positive", "key:right", axis.positive);
                ImGui::TableNextColumn();
                bindings("##analog", "pad:left_x", axis.analog);
                ImGui::TableNextColumn();
                if (ImGui::Button("x")) remove = i;
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (remove) p.input.axes.erase(p.input.axes.begin() + static_cast<std::ptrdiff_t>(*remove));
        if (ImGui::Button("+ Axis")) p.input.axes.push_back({"axis", {}, {}, {}});
    }
    ImGui::PopItemWidth();
    ImGui::Spacing();
    ImGui::TextDisabled("The project is opened again to use the new settings.");
    if (dialog_buttons("Save", true, false)) {
        const Result<InputMap> input = InputMap::from_json(p.input.to_json());
        if (!input) {
            dialog_error_ = input.error();
            return;
        }
        if (Result<void> saved = session_->save_project(p); !saved) {
            dialog_error_ = saved.error();
            return;
        }
        close_dialog();
        action([this]() -> Result<void> {
            if_saved([this] { request_ = {Request::Kind::OpenProject, session_->engine().project().dir, doc().id()}; });
            return {};
        });
    }
}

}  // namespace maze::editor

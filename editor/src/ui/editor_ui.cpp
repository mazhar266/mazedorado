#include "ui/editor_ui.hpp"
#include "ui/imgui_layer.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_misc.h>
#include <imgui.h>
#include <imgui_internal.h>  // DockBuilder

#include <algorithm>

#include "maze/assets/asset_manager.hpp"
#include "maze/platform/files.hpp"
#include "maze/platform/input.hpp"
#include "maze/platform/window.hpp"
#include "model/places.hpp"

namespace maze::editor {

bool section(const char* label, bool open_at_start, bool* keep) {
    ImGui::PushStyleColor(ImGuiCol_Header, ImGui::GetStyleColorVec4(ImGuiCol_Button));
    const bool open = ImGui::CollapsingHeader(label, keep, open_at_start ? ImGuiTreeNodeFlags_DefaultOpen : 0);
    ImGui::PopStyleColor();
    return open;
}

EditorUi::EditorUi(EditorSession& session, std::filesystem::path settings)
    : session_(&session), settings_dir_(std::move(settings)) {
    script_reloaded_ = session.engine().events().subscribe<AssetReloaded>([this](const AssetReloaded& event) {
        if (event.type == "script") script_defaults_.clear();
    });
    if (!session.project_is_3d()) return;
    queries_ = SceneQueries3D::create(session.engine().assets());
    previews_ = Previews3D::create(session.engine());
}

EditorUi::~EditorUi() {
    save_material();
    session_->engine().set_scene_target(nullptr);
}

// --- Queues ---

void EditorUi::edit(std::function<Result<void>()> change) { edits_.push_back(std::move(change)); }
void EditorUi::action(std::function<Result<void>()> command) { actions_.push_back(std::move(command)); }

void EditorUi::notify(std::string text, bool error) {
    if (error) log::warn("{}", text);
    std::erase_if(toasts_, [&](const Toast& toast) { return toast.text == text; });
    toasts_.push_back({std::move(text), error, ImGui::GetTime() + (error ? 9.0 : 3.0)});
    if (toasts_.size() > 4) toasts_.erase(toasts_.begin());
}

bool EditorUi::check(const Result<void>& result) {
    if (!result) notify(result.error(), true);
    return result.ok();
}

void EditorUi::if_saved(std::function<void()> next) {
    if (!doc().dirty()) return next();
    after_unsaved_ = std::move(next);
    open_dialog(Dialog::Unsaved);
}

void EditorUi::request_quit() {
    if (dialog_ == Dialog::Unsaved) return;
    action([this]() -> Result<void> {
        if (Result<void> stopped = session_->stop(); !stopped) return stopped;
        if_saved([this] { request_ = {Request::Kind::Quit, {}, {}}; });
        return {};
    });
}

void EditorUi::save(std::function<void()> then) {
    if (!session_->scene_has_file()) {
        after_save_as_ = std::move(then);
        open_dialog(Dialog::SaveSceneAs);
        return;
    }
    if (!check(session_->save())) return;
    notify("Saved " + session_->scene_title());
    if (then) then();
}

void EditorUi::open_outside(const std::string& url) {
    if (!SDL_OpenURL(url.c_str())) notify("No program could open " + url, true);
}

void EditorUi::toggle_play() {
    action([this]() -> Result<void> {
        if (session_->playing()) return session_->stop();
        drag_ = Drag::None;
        live_selection_ = kNullEntity;
        session_->engine().input().clear();
        Result<void> started = session_->play();
        recapture_mouse_ = false;
        if (started) focus_panel_ = "Scene";
        return started;
    });
}

// --- Events ---

bool EditorUi::handle_event(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED: request_quit(); return true;
    case SDL_EVENT_DROP_FILE:
        if (event.drop.data)
            action([this, file = path_from_utf8(event.drop.data)]() -> Result<void> {
                Result<AssetId> id = session_->import_file(file);
                if (!id) return Error{id.error()};
                selected_asset_ = scroll_asset_ = id.value();
                notify("Imported " + id.value().str());
                return {};
            });
        return true;
        // Releases always arrive, so that nothing stays pressed.
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        // In 3D the click that gives the game the keyboard is for the game too: most take the mouse with a click.
        if (session_->is_3d() && session_->playing() && !session_->paused() && game_hovered_ && dialog_ == Dialog::None)
            game_clicked_ = game_has_input_ = true;
        return !game_has_input_;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_TEXT_INPUT: return !game_has_input_;
    default: return false;
    }
}

// --- Frame ---

void EditorUi::draw() {
    used_textures_.clear();
    session_->show_animation_frames(true);  // for picking and outlines
    draw_menu_bar();
    handle_shortcuts();
    draw_dock_space();
    draw_entity_panel();
    draw_asset_panel();
    draw_log_panel();
    draw_profiler_panel();
    draw_scene_panel();
    session_->show_animation_frames(false);
    draw_inspector_panel();  // after the others: a click in them ends text input here
    draw_dialogs();
    draw_toasts();

    if (selected_asset_ != material_id_) save_material();  // its editor is not shown any more

    // Changes queued by a change run in the next frame.
    for (const auto& change : std::exchange(edits_, {}))
        check(change());
    for (const auto& command : std::exchange(actions_, {}))
        check(command());
    if (!ImGui::IsAnyItemActive() && drag_ != Drag::Move && drag_ != Drag::Gizmo) doc().end_merge();
    session_->show_animation_frames(true);  // for the picture; App switches it off after the frame

    const std::string title = (doc().dirty() ? "* " : "") + session_->scene_title() + " - " +
                              session_->engine().project().name + " - Mazedorado Editor";
    static std::string shown;
    if (title != shown) session_->engine().window().set_title(shown = title);
}

void EditorUi::render_previews() {
    if (previews_) previews_->render();
}

void EditorUi::ask_new_scene(Dimension dimension) {
    action([this, dimension]() -> Result<void> {
        if_saved([this, dimension] {
            check(session_->new_scene(dimension));
            frame_scene_ = true;
        });
        return {};
    });
}

void EditorUi::new_scene_menu(bool editing) {
    const std::string shortcut = shortcut_label("Ctrl+N");
    if (!session_->project_is_3d()) {
        if (ImGui::MenuItem("New scene", shortcut.c_str(), false, editing)) ask_new_scene(Dimension::Two);
        return;
    }
    const bool is_3d = session_->is_3d();
    if (ImGui::MenuItem("New 3D scene", is_3d ? shortcut.c_str() : nullptr, false, editing))
        ask_new_scene(Dimension::Three);
    if (ImGui::MenuItem("New 2D scene", is_3d ? nullptr : shortcut.c_str(), false, editing))
        ask_new_scene(Dimension::Two);
    ImGui::SetItemTooltip("For menus, title screens and 2D levels");
}

// The game hides the pointer when it asks for it. It gets it back only while it runs and has the keyboard, so that the
// editor can always be used.
void EditorUi::update_mouse_capture() {
    Input& input = session_->engine().input();
    const bool running = session_->playing() && !session_->paused();
    if (!session_->playing()) recapture_mouse_ = false;
    if (input.mouse_captured() && !(running && game_has_input_)) {
        recapture_mouse_ = game_has_input_ && session_->playing();  // paused
        input.capture_mouse(false);
    } else if (recapture_mouse_ && running && game_has_input_) {
        recapture_mouse_ = false;
        input.capture_mouse(true);
    }
    ImGuiIO& io = ImGui::GetIO();
    constexpr ImGuiConfigFlags kNoMouse = ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange;
    // A game may ask again in each step, so what counts is what is left of it here, before the window hears of it.
    game_has_mouse_ = input.mouse_captured();
    if (game_has_mouse_)
        io.ConfigFlags |= kNoMouse;
    else
        io.ConfigFlags &= ~kNoMouse;
}

Vec3 EditorUi::paste_offset() const {
    if (session_->is_3d()) return {snap_3d_.move, 0.0f, snap_3d_.move};
    return {grid_.size, grid_.size, 0.0f};
}

void EditorUi::draw_menu_bar() {
    if (!ImGui::BeginMainMenuBar()) return;
    const bool editing = !session_->playing();
    if (ImGui::BeginMenu("File")) {
        new_scene_menu(editing);
        if (ImGui::MenuItem("Open scene...", shortcut_label("Ctrl+O").c_str(), false, editing))
            open_dialog(Dialog::OpenScene);
        if (ImGui::MenuItem("Save scene", shortcut_label("Ctrl+S").c_str(), false, editing))
            action([this]() -> Result<void> {
                save();
                return {};
            });
        if (ImGui::MenuItem("Save scene as...", shortcut_label("Ctrl+Shift+S").c_str(), false, editing))
            open_dialog(Dialog::SaveSceneAs);
        ImGui::Separator();
        if (ImGui::MenuItem("New project...", nullptr, false, editing)) open_dialog(Dialog::NewProject);
        if (ImGui::MenuItem("Open project...", nullptr, false, editing)) open_dialog(Dialog::OpenProject);
        if (ImGui::MenuItem("Project settings...", nullptr, false, editing)) open_project_settings();
        if (ImGui::MenuItem("Close project", nullptr, false, editing))
            action([this]() -> Result<void> {
                if_saved([this] { request_ = {Request::Kind::CloseProject, {}, {}}; });
                return {};
            });
        ImGui::Separator();
        if (ImGui::MenuItem("Quit", shortcut_label("Ctrl+Q").c_str())) request_quit();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        const std::string undo = doc().can_undo() ? "Undo " + doc().undo_label() : "Undo";
        const std::string redo = doc().can_redo() ? "Redo " + doc().redo_label() : "Redo";
        const bool selected = editing && !doc().selection().empty();
        if (ImGui::MenuItem((undo + "###undo").c_str(), shortcut_label("Ctrl+Z").c_str(), false,
                            editing && doc().can_undo()))
            action([this] { return doc().undo(); });
        if (ImGui::MenuItem((redo + "###redo").c_str(), shortcut_label("Ctrl+Y").c_str(), false,
                            editing && doc().can_redo()))
            action([this] { return doc().redo(); });
        ImGui::Separator();
        if (ImGui::MenuItem("Copy", shortcut_label("Ctrl+C").c_str(), false, selected)) session_->copy_selection();
        if (ImGui::MenuItem("Paste", shortcut_label("Ctrl+V").c_str(), false, editing && session_->can_paste()))
            action([this] { return session_->paste(paste_offset()); });
        if (ImGui::MenuItem("Duplicate", shortcut_label("Ctrl+D").c_str(), false, selected))
            action([this] { return doc().duplicate(doc().selection(), paste_offset()); });
        if (ImGui::MenuItem("Delete", "Del", false, selected))
            action([this] { return doc().remove(doc().selection()); });
        ImGui::Separator();
        if (ImGui::MenuItem("Select all", shortcut_label("Ctrl+A").c_str(), false, editing)) {
            std::vector<EntityKey> all;
            for (std::size_t i = 0; i < doc().size(); ++i)
                all.push_back(doc().at(i).key);
            doc().set_selection(std::move(all));
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Create", editing)) {
        draw_create_menu(placing_position());
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Game")) {
        if (ImGui::MenuItem(session_->playing() ? "Stop" : "Play", "F5")) toggle_play();
        if (ImGui::MenuItem("Pause", "F6", session_->paused(), session_->playing()))
            session_->set_paused(!session_->paused());
        if (ImGui::MenuItem("One step", "F10", false, session_->playing())) session_->step();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        if (ImGui::MenuItem("Focus selection", "F", false, editing)) focus_selection();
        ImGui::MenuItem("Grid", "G", &grid_.visible);
        ImGui::MenuItem("Colliders", nullptr, session_->is_3d() ? &show_colliders_3d_ : &show_colliders_);
        if (session_->is_3d()) ImGui::MenuItem("Camera preview", nullptr, &show_camera_preview_);
        ImGui::Separator();
        for (const char* panel : {"Scene", "Entities", "Inspector", "Assets", "Log", "Profiler"})
            if (ImGui::MenuItem(panel)) focus_panel_ = panel;
        ImGui::Separator();
        if (ImGui::MenuItem("Reset layout")) reset_layout_ = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("Keyboard and mouse", "F1")) open_dialog(Dialog::Shortcuts);
        ImGui::Separator();
        const auto open_folder = [this](const std::filesystem::path& folder) {
            std::error_code error;
            open_outside(file_url(std::filesystem::absolute(folder, error)));
        };
        const std::filesystem::path docs = find_docs(executable_dir());
        if (!docs.empty() && ImGui::MenuItem("Documentation folder")) open_folder(docs);
        if (ImGui::MenuItem("Documentation on the web")) open_outside(kDocsUrl);
        if (ImGui::MenuItem("Open the log folder", nullptr, false, !settings_dir_.empty())) open_folder(settings_dir_);
        ImGui::Separator();
        if (ImGui::MenuItem("About Mazedorado")) open_dialog(Dialog::About);
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void EditorUi::handle_shortcuts() {
    const auto pressed = [](ImGuiKeyChord chord) { return ImGui::IsKeyChordPressed(chord); };
    // Escape closes the innermost menu or list, and nothing else in the same frame.
    const int open_popups = ImGui::GetCurrentContext()->OpenPopupStack.Size;
    const int dialogs = dialog_ != Dialog::None && dialog_opened_ ? 1 : 0;
    escape_used_ = pressed(ImGuiKey_Escape) && open_popups > dialogs;
    if (escape_used_) ImGui::ClosePopupToLevel(open_popups - 1, true);
    if (dialog_ != Dialog::None) return;
    if (pressed(ImGuiKey_F5)) toggle_play();
    if (pressed(ImGuiKey_F6)) session_->set_paused(!session_->paused());
    if (pressed(ImGuiKey_F10)) session_->step();
    if (pressed(ImGuiKey_F1)) open_dialog(Dialog::Shortcuts);
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_Q)) request_quit();
    if (game_has_mouse_ && pressed(ImGuiKey_Escape)) {
        ImGui::SetWindowFocus(nullptr);  // the game loses the mouse and the keyboard
        escape_used_ = true;
    }
    if (session_->playing()) return;

    // Saving also works while a text field is active: its text is stored first.
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_S)) {
        ImGui::ClearActiveID();
        action([this]() -> Result<void> {
            save();
            return {};
        });
    }
    if (pressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S)) {
        ImGui::ClearActiveID();
        open_dialog(Dialog::SaveSceneAs);
    }
    if (ImGui::GetIO().WantTextInput || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) return;
    if (drag_ == Drag::Move || drag_ == Drag::Gizmo || drag_ == Drag::Look) return;
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_N)) ask_new_scene(doc().dimension());
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_O)) open_dialog(Dialog::OpenScene);
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_Z)) action([this] { return doc().undo(); });
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_Y) || pressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z))
        action([this] { return doc().redo(); });
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_C)) session_->copy_selection();
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_X)) {
        session_->copy_selection();
        action([this] { return doc().remove(doc().selection()); });
    }
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_V)) action([this] { return session_->paste(paste_offset()); });
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_D))
        action([this] { return doc().duplicate(doc().selection(), paste_offset()); });
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_A)) {
        std::vector<EntityKey> all;
        for (std::size_t i = 0; i < doc().size(); ++i)
            all.push_back(doc().at(i).key);
        doc().set_selection(std::move(all));
    }
    if (pressed(ImGuiKey_Delete) || pressed(ImGuiKey_Backspace))
        action([this] { return doc().remove(doc().selection()); });
    if (pressed(ImGuiKey_Escape) && !escape_used_) doc().select(kNoEntity);
    if (pressed(ImGuiKey_F)) focus_selection();
    if (pressed(ImGuiKey_G)) grid_.visible = !grid_.visible;
    if (pressed(ImGuiKey_F2) && doc().primary() != kNoEntity) {
        renaming_ = doc().primary();
        rename_text_ = doc().name(renaming_);
        rename_focus_ = true;
        reveal(renaming_);
        focus_panel_ = "Entities";
    }
    if (session_->is_3d()) {
        if (pressed(ImGuiKey_W)) gizmo_mode_ = GizmoMode::Move;
        if (pressed(ImGuiKey_E)) gizmo_mode_ = GizmoMode::Rotate;
        if (pressed(ImGuiKey_R)) gizmo_mode_ = GizmoMode::Scale;
        if (pressed(ImGuiKey_X)) gizmo_local_ = !gizmo_local_;
        if (!scene_focused_ || doc().selection().empty()) return;
        const float distance = snap_3d_.on && !ImGui::GetIO().KeyShift ? snap_3d_.move : 0.1f;
        const auto nudge = [&](ImGuiKey key, Vec3 direction) {
            if (!ImGui::IsKeyPressed(key)) return;
            action([this, way = direction * distance] {
                std::vector<std::pair<EntityKey, Transform>> places;
                for (const EntityKey k : doc().top_level(doc().selection())) {
                    Transform place = doc().world(k);
                    place.position = tidy(place.position + way);
                    places.emplace_back(k, place);
                }
                return doc().set_world(places, {}, "Move");
            });
        };
        nudge(ImGuiKey_LeftArrow, {-1, 0, 0});
        nudge(ImGuiKey_RightArrow, {1, 0, 0});
        nudge(ImGuiKey_UpArrow, {0, 0, -1});
        nudge(ImGuiKey_DownArrow, {0, 0, 1});
        nudge(ImGuiKey_PageUp, {0, 1, 0});
        nudge(ImGuiKey_PageDown, {0, -1, 0});
        return;
    }
    if (scene_focused_ && !doc().selection().empty()) {
        const float distance = grid_.snap && !ImGui::GetIO().KeyShift ? grid_.size : 1.0f;
        const auto nudge = [&](ImGuiKey key, Vec2 direction) {
            if (ImGui::IsKeyPressed(key))
                action([this, delta = direction * distance] { return doc().move(doc().selection(), delta); });
        };
        nudge(ImGuiKey_LeftArrow, {-1.0f, 0.0f});
        nudge(ImGuiKey_RightArrow, {1.0f, 0.0f});
        nudge(ImGuiKey_UpArrow, {0.0f, -1.0f});
        nudge(ImGuiKey_DownArrow, {0.0f, 1.0f});
    }
}

void EditorUi::draw_dock_space() {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImGuiID id = ImGui::GetID("MazeDockSpace");
    if (reset_layout_ || !ImGui::DockBuilderGetNode(id)) {
        reset_layout_ = false;
        ImGui::DockBuilderRemoveNode(id);
        ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(id, viewport->WorkSize);
        ImGuiID center = id;
        const ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.24f, nullptr, &center);
        const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.29f, nullptr, &center);
        const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.21f, nullptr, &center);
        ImGui::DockBuilderDockWindow("Scene", center);
        ImGui::DockBuilderDockWindow("Entities", left);
        ImGui::DockBuilderDockWindow("Inspector", right);
        ImGui::DockBuilderDockWindow("Assets", bottom);
        ImGui::DockBuilderDockWindow("Log", bottom);
        ImGui::DockBuilderDockWindow("Profiler", bottom);
        ImGui::DockBuilderFinish(id);
        if (focus_panel_.empty()) focus_panel_ = "Assets";
    }
    ImGui::DockSpaceOverViewport(id, viewport);
    if (!focus_panel_.empty() && ImGui::FindWindowByName(focus_panel_.c_str())) {
        ImGui::SetWindowFocus(focus_panel_.c_str());
        focus_panel_.clear();
    }
}

void EditorUi::draw_toasts() {
    std::erase_if(toasts_, [](const Toast& toast) { return ImGui::GetTime() > toast.until; });
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    float y = viewport->WorkPos.y + viewport->WorkSize.y - 16.0f;
    for (std::size_t i = toasts_.size(); i-- > 0;) {
        const Toast& toast = toasts_[i];
        ImGui::SetNextWindowPos({viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, y}, ImGuiCond_Always, {0.5f, 1.0f});
        ImGui::SetNextWindowSizeConstraints({0.0f, 0.0f}, {viewport->WorkSize.x * 0.6f, FLT_MAX});
        ImGui::PushStyleColor(ImGuiCol_WindowBg,
                              toast.error ? ImVec4(0.45f, 0.16f, 0.15f, 0.97f) : ImVec4(0.16f, 0.32f, 0.22f, 0.97f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 5.0f);
        ImGui::Begin(("##toast" + std::to_string(i)).c_str(), nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDocking |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs);
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
        ImGui::PushTextWrapPos(viewport->WorkSize.x * 0.55f);
        ImGui::TextUnformatted(toast.text.c_str());
        ImGui::PopTextWrapPos();
        y -= ImGui::GetWindowSize().y + 6.0f;
        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }
}

}  // namespace maze::editor

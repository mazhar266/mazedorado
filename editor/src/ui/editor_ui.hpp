#pragma once
// The panels, menus and dialogs of an open project. Every change goes through EditorSession or SceneDocument.
//
// Panels never change the document while they draw it: they queue the change, and it runs at the end of draw().
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/render2d/renderer.hpp"
#include "maze/runtime/project.hpp"
#include "model/project_files.hpp"
#include "model/scene_view.hpp"
#include "model/session.hpp"
#include "ui/file_browser.hpp"

struct ImDrawList;
union SDL_Event;

namespace maze::editor {

class EditorUi {
public:
    explicit EditorUi(EditorSession& session);
    ~EditorUi();

    void draw();                              // between ImGuiLayer::begin_frame and end_frame
    bool handle_event(const SDL_Event& event);  // true: hide it from the game

    // What the program should do after this frame.
    struct Request {
        enum class Kind { None, Quit, OpenProject, CloseProject };
        Kind kind = Kind::None;
        std::filesystem::path project;
        AssetId scene;
    };
    Request take_request() { return std::exchange(request_, {}); }
    void request_quit();  // the user wants to close the window; asks about unsaved changes

    // For scripted sessions.
    ViewCamera& camera() { return camera_; }
    Vec2 panel_to_window(Vec2 panel) const;   // scene view pixels to window coordinates
    void reset_layout() { reset_layout_ = true; }
    void show_panel(const std::string& name) { focus_panel_ = name; }
    void open_project_settings();
    void focus_selection();

private:
    enum class Dialog {
        None,
        OpenProject,
        NewProject,
        OpenScene,
        SaveSceneAs,
        Import,
        NewScript,
        SavePrefab,
        Unsaved,
        RemoveAsset,
        ProjectSettings,
        Shortcuts
    };
    struct Toast {
        std::string text;
        bool error = false;
        double until = 0.0;
    };
    enum class Drag { None, Pan, Pending, Move, Select };

    // Queues. Edits run before actions, so that a text field that loses its focus is stored before "Save" runs.
    void edit(std::function<Result<void>()> change);
    void action(std::function<Result<void>()> command);
    void notify(std::string text, bool error = false);
    bool check(const Result<void>& result);
    void if_saved(std::function<void()> next);  // asks first when there are unsaved changes

    // Main window, editor_ui.cpp
    void draw_menu_bar();
    void draw_dock_space();
    void draw_toasts();
    void handle_shortcuts();
    void toggle_play();
    void save(std::function<void()> then = {});
    SceneDocument& doc() { return session_->document(); }

    // scene_panel.cpp
    void draw_scene_panel();
    void draw_scene_toolbar();
    void draw_edit_view(Vec2 origin, Vec2 size, float pixels);
    void draw_game_view(Vec2 origin, Vec2 size);
    void handle_scene_mouse(Vec2 origin, float pixels);
    void draw_scene_overlay(ImDrawList* list, Vec2 origin, Vec2 size, float pixels);
    void draw_grid(ImDrawList* list, Vec2 origin, Vec2 size, float pixels);
    void draw_entity_menu(EntityKey key);
    void draw_create_menu(Vec2 position);
    void accept_dropped_asset(Vec2 position, Entity target);
    bool resize_target(int width, int height);
    Vec2 placing_position() const;  // for new entities: the middle of the view

    // entity_panel.cpp
    void draw_entity_panel();

    // inspector_panel.cpp
    void draw_inspector_panel();
    void draw_scene_settings();
    void draw_component(EntityKey key, const ComponentInfo& info);
    void draw_field(EntityKey key, const ComponentInfo& info, const FieldInfo& field, const Json& value);
    void draw_script_properties(EntityKey key, const Json& component);
    void draw_live_inspector();
    // A text field that reports its value once, when the user has finished.
    std::optional<std::string> text_input(const char* label, const std::string& value, bool multiline = false);
    std::optional<AssetId> asset_input(const char* label, AssetId value, const std::string& type);
    const Result<Json>& script_defaults(AssetId script);
    // Draws an input for a value whose type is only known from the value.
    std::optional<Json> json_input(const char* label, const Json& value, const Json& example);

    // asset_panel.cpp
    void draw_asset_panel();
    void open_asset(const AssetInfo& info);
    void draw_thumbnail(const AssetInfo& info, float size);
    void draw_font_fallbacks(const AssetInfo& info, bool editing);

    // info_panels.cpp
    void draw_log_panel();
    void draw_profiler_panel();

    // dialogs.cpp
    void open_dialog(Dialog dialog);
    void draw_dialogs();
    void draw_project_settings();
    // Enter and Escape work too. enter_accepts: false in dialogs with number fields, where Enter only ends the typing.
    bool dialog_buttons(const char* accept, bool enabled = true, bool enter_accepts = true);
    void close_dialog();

    EditorSession* session_;
    std::vector<std::function<Result<void>()>> edits_;
    std::vector<std::function<Result<void>()>> actions_;
    std::vector<Toast> toasts_;
    Request request_;
    bool reset_layout_ = false;
    std::string focus_panel_;
    bool escape_used_ = false;
    std::vector<std::shared_ptr<const Texture>> used_textures_;  // drawn in this frame
    std::map<std::uint32_t, AssetHandle<Texture>> thumbnails_;  // stay loaded

    // Scene view
    ViewCamera camera_;
    GridSettings grid_;
    bool show_colliders_ = true;
    bool frame_scene_ = true;  // look at the scene's camera as soon as the panel has its size
    int same_size_frames_ = 0;
    std::unique_ptr<RenderTarget> target_;
    int target_width_ = 0;
    int target_height_ = 0;
    Vec2 view_origin_;
    Vec2 view_size_;
    float view_pixels_ = 1.0f;
    bool scene_focused_ = false;
    bool game_has_input_ = false;
    Drag drag_ = Drag::None;
    Vec2 drag_start_;
    bool drag_click_selects_ = false;
    std::vector<std::pair<EntityKey, Vec2>> drag_positions_;
    Vec2 menu_position_;
    std::string mouse_text_;

    // Entity list and inspector
    std::string entity_filter_;
    std::string component_filter_;
    std::string asset_filter_;
    std::string rename_text_;
    EntityKey renaming_ = kNoEntity;
    bool rename_focus_ = false;
    EntityKey scroll_to_ = kNoEntity;
    Entity live_selection_;
    unsigned int input_id_ = 0;
    std::string input_text_;
    std::map<std::uint32_t, Result<Json>> script_defaults_;
    Subscription script_reloaded_;

    // Asset browser
    std::string asset_search_;
    std::string asset_type_;
    AssetId selected_asset_;
    AssetId scroll_asset_;  // new in the list

    // Log
    std::vector<log::Message> messages_;
    std::uint64_t last_message_ = 0;
    int log_level_ = static_cast<int>(log::Level::Info);
    std::string log_search_;

    // Dialogs
    Dialog dialog_ = Dialog::None;
    bool dialog_opened_ = false;
    int dialog_frames_ = 0;
    std::string dialog_text_;
    std::string dialog_error_;
    EntityKey dialog_entity_ = kNoEntity;
    AssetId dialog_asset_;
    FileBrowser browser_;
    NewProject new_project_;
    std::function<void()> after_unsaved_;
    std::function<void()> after_save_as_;
    std::optional<Project> settings_;
};

// A header that opens and closes, in another colour than selected list entries.
bool section(const char* label, bool open_at_start, bool* keep = nullptr);

inline constexpr const char* kAssetPayload = "MAZE_ASSET";  // drag and drop: text of the asset ID

}  // namespace maze::editor

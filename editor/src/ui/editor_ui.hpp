#pragma once
// The panels, menus and dialogs of an open project. Every change goes through EditorSession or SceneDocument.
//
// Panels never change the document while they draw it: they queue the change, and it runs at the end of draw().
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/render2d/renderer.hpp"
#include "maze/runtime/project.hpp"
#include "model/entity_tree.hpp"
#include "model/gizmo.hpp"
#include "model/project_files.hpp"
#include "model/scene_view.hpp"
#include "model/session.hpp"
#include "model/view_3d.hpp"
#include "three/previews.hpp"
#include "three/scene_3d.hpp"
#include "ui/file_browser.hpp"

struct ImDrawList;
union SDL_Event;

namespace maze::editor {

class EditorUi {
public:
    // `settings`: the folder of the editor's settings and log, or empty.
    explicit EditorUi(EditorSession& session, std::filesystem::path settings = {});
    ~EditorUi();

    void draw();                              // between ImGuiLayer::begin_frame and end_frame
    bool handle_event(const SDL_Event& event);  // true: hide it from the game
    void render_previews();                     // in the overlay of the engine, before the panels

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
    // For 3D scenes.
    FreeCamera& camera_3d() { return camera_3d_; }
    std::optional<Vec2> world_to_window(Vec3 world) const;  // nothing when it is behind the camera
    std::optional<Vec2> gizmo_to_window(const std::string& handle) const;  // where to take a handle, such as "x"
    std::optional<Vec2> axis_button_to_window(const std::string& axis) const;  // "x", "-x", ...
    void set_gizmo(GizmoMode mode, bool local) { gizmo_mode_ = mode, gizmo_local_ = local; }
    // Middle of a row of the entity list or asset browser that was drawn in the last frame.
    std::optional<Vec2> entity_row(EntityKey key) const;
    std::optional<Vec2> asset_row(const std::string& id) const;
    bool game_has_mouse() const { return game_has_mouse_; }
    void select_asset(AssetId id) { selected_asset_ = scroll_asset_ = id; }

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
        Shortcuts,
        NewMaterial,
        About
    };
    struct Toast {
        std::string text;
        bool error = false;
        double until = 0.0;
    };
    enum class Drag { None, Pan, Pending, Move, Select, Look, Orbit, Gizmo };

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
    const SceneDocument& doc() const { return session_->document(); }
    void new_scene_menu(bool editing);
    void ask_new_scene(Dimension dimension);
    void update_mouse_capture();
    Vec3 paste_offset() const;

    // scene_panel.cpp
    void draw_scene_panel();
    void draw_scene_toolbar();
    void draw_edit_view(Vec2 origin, Vec2 size, float pixels);
    void draw_game_view(Vec2 origin, Vec2 size);
    void handle_scene_mouse(Vec2 origin, float pixels);
    void draw_scene_overlay(ImDrawList* list, Vec2 origin, Vec2 size, float pixels);
    void draw_grid(ImDrawList* list, Vec2 origin, Vec2 size, float pixels);
    void draw_entity_menu(EntityKey key);
    void draw_create_menu(Vec3 position, EntityKey parent = kNoEntity);
    void place_in_scene(AssetId asset, Vec3 surface);
    void draw_drop_target(Vec2 origin, float pixels);
    void draw_scene_menu();
    void accept_dropped_asset(Vec3 position, Entity target);
    void draw_picture(ImDrawList* list, const Texture& texture, Vec2 low, Vec2 high, bool pixel_art);
    // Where to put something that was clicked: the prefab instance first, then its parts.
    EntityKey clicked_key(Entity e) const;
    bool resize_target(int width, int height);
    Vec3 placing_position();  // for new entities: the middle of the view

    // scene_panel_3d.cpp
    void draw_toolbar_3d();
    void draw_edit_view_3d(Vec2 origin, Vec2 size, float pixels);
    void handle_scene_mouse_3d(Vec2 origin, float pixels);
    void click_in_scene_3d(Vec2 mouse);
    void fly();
    void frame_scene_3d();
    void focus_selection_3d();
    void draw_scene_overlay_3d(ImDrawList* list, Vec2 origin, Vec2 size, float pixels);
    void draw_gizmo(ImDrawList* list, Vec2 origin, float pixels);
    void draw_axis_buttons(ImDrawList* list, Vec2 origin, float pixels);
    void draw_camera_preview(ImDrawList* list, Vec2 origin, Vec2 size, float pixels);
    std::optional<GizmoShape> gizmo_shape() const;
    void drag_gizmo(Vec2 mouse);
    struct Icon {
        Entity entity;
        Icon3D kind = Icon3D::None;
        Vec2 place;  // pixels of the view
        float distance = 0.0f;
        float radius = 0.0f;  // before the scale of the display
    };
    std::vector<Icon> icons() const;
    // The entity at this place: things on the screen, then icons, then meshes.
    Entity pick_3d(Vec2 mouse) const;
    // A place on the surface at the mouse, or on the ground. `components`: what will stand there.
    struct Surface {
        Vec3 point;
        Vec3 normal{0.0f, 1.0f, 0.0f};
    };
    Surface surface_at(Vec2 mouse) const;
    Vec3 standing_on(const Surface& surface, const Json& components) const;
    Json components_of(AssetId asset) const;
    struct AxisButton {
        Vec2 place;  // pixels of the view
        Vec3 axis;
        int index = 0;
        bool positive = true;
        float depth = 0.0f;
    };
    std::vector<AxisButton> axis_buttons() const;

    // entity_panel.cpp
    void draw_entity_panel();
    void draw_live_entities();
    void draw_entity_row(const TreeRow& row, bool is_tree, const std::vector<EntityKey>& order);
    void drop_on_row(EntityKey key, const TreeRow& row);
    bool is_open(EntityKey key) const;
    void set_open(EntityKey key, bool open);
    void reveal(EntityKey key);  // opens everything above it

    // inspector_panel.cpp
    void draw_inspector_panel();
    void draw_scene_settings();
    void draw_component(EntityKey key, const ComponentInfo& info);
    void draw_field(EntityKey key, const ComponentInfo& info, const FieldInfo& field, const Json& value);
    void draw_script_properties(EntityKey key, const Json& component);
    void draw_live_inspector();
    void draw_asset_list(const std::vector<EntityKey>& keys, const std::string& component, const FieldInfo& field,
                         const Json& value);
    // A text field that reports its value once, when the user has finished.
    std::optional<std::string> text_input(const char* label, const std::string& value, bool multiline = false);
    std::optional<AssetId> asset_input(const char* label, AssetId value, const std::string& type,
                                       const char* nothing = "(none)");
    const Result<Json>& script_defaults(AssetId script);
    // Draws an input for a value whose type is only known from the value.
    std::optional<Json> json_input(const char* label, const Json& value, const Json& example);

    // asset_panel.cpp
    void draw_asset_panel();
    void open_asset(const AssetInfo& info);
    void draw_thumbnail(const AssetInfo& info, float size);
    void draw_font_fallbacks(const AssetInfo& info, bool editing);
    // asset_details.cpp: the right side of the asset browser in 3D projects
    static bool has_details(const std::string& type);
    void draw_asset_details(const AssetInfo& info, bool editing);
    void draw_model_details(const AssetInfo& info, bool editing);
    void draw_material_editor(const AssetInfo& info, bool editing);
    void draw_image_details(const AssetInfo& info, bool editing);
    void save_material();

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

    void open_outside(const std::string& url);  // with a program of the system

    EditorSession* session_;
    std::filesystem::path settings_dir_;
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
    bool show_colliders_3d_ = false;  // only those of the selection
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
    bool game_hovered_ = false;  // the mouse is over the picture of the running game, with nothing in front of it
    bool game_clicked_ = false;  // a click has just given it the keyboard and the mouse
    Drag drag_ = Drag::None;
    Vec2 drag_start_;
    bool drag_click_selects_ = false;
    std::vector<std::pair<EntityKey, Vec2>> drag_positions_;
    Vec3 menu_position_;
    std::string mouse_text_;

    // 3D scenes
    std::unique_ptr<SceneQueries3D> queries_;  // both null in 2D projects
    std::unique_ptr<Previews3D> previews_;
    FreeCamera camera_3d_;
    SnapSettings3D snap_3d_;
    GizmoMode gizmo_mode_ = GizmoMode::Move;
    bool gizmo_local_ = false;
    GizmoHandle gizmo_hover_ = GizmoHandle::None;
    GizmoDrag gizmo_drag_;
    GizmoChange gizmo_change_;
    std::vector<std::pair<EntityKey, Transform>> gizmo_start_;
    bool show_camera_preview_ = true;
    float flight_seconds_ = 0.0f;  // the speed is shown for a moment
    bool mouse_moved_ = false;  // since the button went down
    bool game_has_mouse_ = false;  // it is hidden and belongs to the game
    bool recapture_mouse_ = false;  // after a pause

    // Entity list and inspector
    std::unordered_set<EntityKey> toggled_;  // prefab instances start closed, others open
    std::unordered_set<std::uint32_t> live_closed_;
    std::unordered_map<EntityKey, Vec2> entity_rows_;
    std::unordered_map<std::string, Vec2> asset_rows_;
    EntityKey range_start_ = kNoEntity;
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
    PreviewSubject preview_;
    bool preview_plays_ = true;
    unsigned int edited_option_ = 0;  // of a model, while the mouse changes it
    std::vector<float> edited_values_;
    AssetId material_id_;  // that is being edited
    Json material_;
    std::string material_text_;  // of the file when it was selected
    std::filesystem::file_time_type material_time_;
    std::string material_error_;
    bool material_changed_ = false;
    double material_saved_ = 0.0;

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

// 2D or 3D, for the dialog and the start screen. Draws nothing in a program without 3D.
void choose_dimension(NewProject& project);

// A button that stays down while `active`.
bool tool_button(const char* label, bool active, const char* tip);
// Text that can be read on any background.
void label(ImDrawList* list, Vec2 at, std::uint32_t color, const char* text);
inline constexpr std::uint32_t kSelectedColor = 0xff3caaffu;  // as in IM_COL32: orange

inline constexpr const char* kAssetPayload = "MAZE_ASSET";  // drag and drop: text of the asset ID

}  // namespace maze::editor

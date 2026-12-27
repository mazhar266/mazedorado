// The scene view: the picture of the scene, the grid and outlines over it, and the mouse.
#include <SDL3/SDL_render.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>

#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/physics2d/components.hpp"
#include "maze/platform/input.hpp"
#include "maze/render2d/components.hpp"
#include "maze/render2d/scene_renderer.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"
#include "ui/editor_ui.hpp"
#include "ui/imgui_layer.hpp"

namespace maze::editor {

namespace {

constexpr ImU32 kColliderColor = IM_COL32(90, 220, 130, 220);
constexpr ImU32 kSensorColor = IM_COL32(240, 220, 90, 220);
constexpr ImU32 kCameraColor = IM_COL32(120, 170, 255, 200);

ImVec2 im(Vec2 v) { return {v.x, v.y}; }

}  // namespace

void label(ImDrawList* list, Vec2 at, std::uint32_t color, const char* text) {
    if (!*text) return;
    const ImVec2 size = ImGui::CalcTextSize(text);
    list->AddRectFilled({at.x - 3.0f, at.y - 1.0f}, {at.x + size.x + 3.0f, at.y + size.y + 1.0f},
                        IM_COL32(20, 23, 29, 170), 3.0f);
    list->AddText(im(at), color, text);
}

bool tool_button(const char* label, bool active, const char* tip) {
    if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
    const bool clicked = ImGui::Button(label);
    if (active) ImGui::PopStyleColor();
    ImGui::SetItemTooltip("%s", tip);
    return clicked;
}

Vec2 EditorUi::panel_to_window(Vec2 panel) const { return view_origin_ + panel / view_pixels_; }

Vec3 EditorUi::placing_position() {
    if (session_->is_3d()) {
        Surface surface = surface_at(camera_3d_.viewport() * 0.5f);
        if (surface.normal.y < 0.7f) {  // not on a wall, but on the floor in front of it
            const Ray down{surface.point + surface.normal * 0.75f, {0.0f, -1.0f, 0.0f}};
            const std::optional<SceneHit> floor = queries_->pick(session_->engine().registry(), down);
            surface.point = floor ? floor->point : Vec3{down.origin.x, 0.0f, down.origin.z};
        }
        if (snap_3d_.on) {
            surface.point.x = snap(surface.point.x, snap_3d_.move);
            surface.point.z = snap(surface.point.z, snap_3d_.move);
        }
        return surface.point;
    }
    const Vec2 place = grid_.snap ? snap(camera_.view().center, grid_.size) : camera_.view().center;
    return {place.x, place.y, 0.0f};
}

EntityKey EditorUi::clicked_key(Entity e) const {
    const EntityKey key = doc().key_of(e);
    if (!doc().is_part(key)) return key;
    const EntityKey whole = doc().owner(key);
    const auto& selection = doc().selection();
    const bool known =
        std::any_of(selection.begin(), selection.end(), [&](EntityKey k) { return doc().owner(k) == whole; });
    return known ? key : whole;
}

// Dear ImGui's textures are what native() returns, with both renderers.
void EditorUi::draw_picture(ImDrawList* list, const Texture& texture, Vec2 low, Vec2 high, bool pixel_art) {
    const ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
    if (session_->project_is_3d()) {
        if (pixel_art) list->AddCallback(platform.DrawCallback_SetSamplerNearest, nullptr);
    } else {
        SDL_SetTextureScaleMode(static_cast<SDL_Texture*>(texture.native()),
                                pixel_art ? SDL_SCALEMODE_PIXELART : SDL_SCALEMODE_LINEAR);
        list->AddCallback(platform.DrawCallback_SetSamplerFromTex, nullptr);
    }
    list->AddImage(reinterpret_cast<ImTextureID>(texture.native()), im(low), im(high));
    list->AddCallback(platform.DrawCallback_SetSamplerLinear, nullptr);
}

void EditorUi::focus_selection() {
    if (session_->is_3d()) return focus_selection_3d();
    AssetManager& assets = session_->engine().assets();
    const Registry& registry = session_->engine().registry();
    Rect all;
    const auto add = [&](EntityKey key) {
        const Entity e = doc().entity(key);
        if (in_screen_space(registry, e)) return;
        const Rect r = pick_bounds(assets, registry, e, 32.0f, session_->engine().default_font());
        if (r.empty()) return;
        if (all.empty()) {
            all = r;
            return;
        }
        const float right = std::max(all.x + all.w, r.x + r.w), bottom = std::max(all.y + all.h, r.y + r.h);
        all.x = std::min(all.x, r.x);
        all.y = std::min(all.y, r.y);
        all.w = right - all.x;
        all.h = bottom - all.y;
    };
    if (doc().selection().empty())
        for (std::size_t i = 0; i < doc().size(); ++i)
            add(doc().at(i).key);
    else
        for (const EntityKey key : doc().selection())
            add(key);
    if (!all.empty()) camera_.frame(all);
}

bool EditorUi::resize_target(int width, int height) {
    width = std::clamp(width, 1, 8192);
    height = std::clamp(height, 1, 8192);
    if (target_ && width == target_width_ && height == target_height_) return true;
    Result<std::unique_ptr<RenderTarget>> target = session_->engine().renderer().create_target(width, height);
    if (!target) {
        notify("The scene view cannot be drawn: " + target.error(), true);
        return false;
    }
    session_->engine().set_scene_target(nullptr);
    target_ = std::move(target).value();
    target_width_ = width;
    target_height_ = height;
    session_->engine().set_scene_target(target_.get());
    return true;
}

void EditorUi::draw_scene_panel() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {6.0f, 6.0f});
    const bool open = ImGui::Begin("Scene", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    if (std::exchange(game_clicked_, false)) ImGui::SetWindowFocus();
    game_hovered_ = false;
    scene_focused_ = ImGui::IsWindowFocused();
    const bool had_input = game_has_input_;
    game_has_input_ = session_->playing() && open && scene_focused_ && dialog_ == Dialog::None;
    if (had_input && !game_has_input_) session_->engine().input().clear();
    update_mouse_capture();
    if (open) {
        draw_scene_toolbar();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const ImVec2 size = ImGui::GetContentRegionAvail();
        if (size.x >= 8.0f && size.y >= 8.0f) {
            view_origin_ = {origin.x, origin.y};
            same_size_frames_ = view_size_ == Vec2{size.x, size.y} ? same_size_frames_ + 1 : 0;
            view_size_ = {size.x, size.y};
            view_pixels_ = std::max(ImGui::GetIO().DisplayFramebufferScale.x, 0.1f);
            if (session_->playing())
                draw_game_view(view_origin_, view_size_);
            else if (session_->is_3d())
                draw_edit_view_3d(view_origin_, view_size_, view_pixels_);
            else
                draw_edit_view(view_origin_, view_size_, view_pixels_);
        }
    }
    ImGui::End();
}

void EditorUi::draw_scene_toolbar() {
    const bool playing = session_->playing();
    if (tool_button(playing ? "Stop" : "Play", playing, playing ? "Back to editing (F5)" : "Run this scene (F5)"))
        toggle_play();
    ImGui::SameLine();
    ImGui::BeginDisabled(!playing);
    if (tool_button("Pause", session_->paused(), "Stop the time (F6)")) session_->set_paused(!session_->paused());
    ImGui::SameLine();
    if (tool_button("Step", false, "Run one step (F10)")) session_->step();
    ImGui::EndDisabled();
    ImGui::SameLine(0.0f, 18.0f);
    if (playing) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored({0.55f, 0.85f, 0.6f, 1.0f}, "%s", session_->paused() ? "Paused" : "Running");
        ImGui::SameLine();
        ImGui::TextDisabled("%s", !game_has_input_  ? "Click the picture to control the game."
                                  : game_has_mouse_ ? "The game has the mouse. Esc gives it back."
                                                    : "");
        bool colliders = session_->engine().state().show_colliders;
        ImGui::SameLine();
        if (ImGui::Checkbox("Colliders", &colliders)) session_->engine().state().show_colliders = colliders;
        return;
    }
    if (session_->is_3d()) return draw_toolbar_3d();
    ImGui::Checkbox("Snap", &grid_.snap);
    ImGui::SetItemTooltip("Place things on the grid. Hold Alt for the opposite.");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4.0f);
    ImGui::DragFloat("##grid", &grid_.size, 0.25f, 1.0f, 1024.0f, "%.4g", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("Grid size in world units");
    ImGui::SameLine();
    ImGui::Checkbox("Grid", &grid_.visible);
    ImGui::SameLine();
    ImGui::Checkbox("Colliders", &show_colliders_);
    ImGui::SameLine();
    char zoom[32];
    std::snprintf(zoom, sizeof zoom, "%d%%###zoom",
                  static_cast<int>(std::lround(camera_.view().zoom / view_pixels_ * 100.0f)));
    if (ImGui::Button(zoom)) camera_.set_zoom(view_pixels_);
    ImGui::SetItemTooltip("Zoom. Click for 100%%");
}

// --- Play mode ---

void EditorUi::draw_game_view(Vec2 origin, Vec2 size) {
    Engine& engine = session_->engine();
    const ProjectWindow& window = engine.project().window;
    if (!resize_target(window.width, window.height)) return;
    engine.set_view_override(std::nullopt);
    engine.set_view_override_3d(std::nullopt);
    // The game always sees its own screen size, enlarged to fit.
    const Vec2 screen{static_cast<float>(window.width), static_cast<float>(window.height)};
    const float scale = std::min(size.x / screen.x, size.y / screen.y);
    const Vec2 shown = screen * scale;
    const Vec2 corner = origin + (size - shown) * 0.5f;
    engine.input().set_mouse_mapping(corner, {1.0f / scale, 1.0f / scale});

    ImDrawList* list = ImGui::GetWindowDrawList();
    list->AddRectFilled({origin.x, origin.y}, {origin.x + size.x, origin.y + size.y}, IM_COL32(12, 13, 16, 255));
    const bool drawn_in_3d = engine.scenes().dimension() == Dimension::Three;
    draw_picture(list, target_->texture(), corner, corner + shown, scale >= 1.0f && !drawn_in_3d);
    if (game_has_input_)
        list->AddRect({corner.x, corner.y}, {corner.x + shown.x, corner.y + shown.y}, IM_COL32(106, 165, 245, 160));
    ImGui::InvisibleButton("##game", {size.x, size.y});
    game_hovered_ = ImGui::IsItemHovered();
}

// --- Edit mode ---

void EditorUi::draw_edit_view(Vec2 origin, Vec2 size, float pixels) {
    Engine& engine = session_->engine();
    const Vec2 viewport{std::floor(size.x * pixels), std::floor(size.y * pixels)};
    if (!resize_target(static_cast<int>(viewport.x), static_cast<int>(viewport.y))) return;
    camera_.set_viewport(viewport);
    if (frame_scene_ && same_size_frames_ >= 2) {  // the layout needs a few frames at the start
        // Start with what the player will see.
        const ProjectWindow& window = engine.project().window;
        const Vec2 screen{static_cast<float>(window.width), static_cast<float>(window.height)};
        const CameraView view = active_camera_view(engine.registry(), screen, 1.0f);
        camera_.look_at(view.center);
        camera_.set_zoom(std::min(viewport.x / screen.x, viewport.y / screen.y) * view.zoom * 0.9f);
        frame_scene_ = false;
    }

    ImGui::InvisibleButton("##scene", {size.x, size.y},
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    handle_scene_mouse(origin, pixels);
    draw_drop_target(origin, pixels);
    draw_scene_menu();

    engine.set_view_override(camera_.view());
    ImDrawList* list = ImGui::GetWindowDrawList();
    const ImVec2 low{origin.x, origin.y}, high{origin.x + size.x, origin.y + size.y};
    list->AddImage(reinterpret_cast<ImTextureID>(target_->texture().native()), low, high);
    list->PushClipRect(low, high, true);
    draw_grid(list, origin, size, pixels);
    draw_scene_overlay(list, origin, size, pixels);
    if (doc().size() == 0) {
        const char* text = "This scene is empty. Drag an asset here or use the Create menu.";
        const ImVec2 extent = ImGui::CalcTextSize(text);
        list->AddText({origin.x + (size.x - extent.x) / 2, origin.y + size.y / 2}, IM_COL32(200, 205, 215, 255), text);
    }
    list->PopClipRect();
}

void EditorUi::draw_drop_target(Vec2 origin, float pixels) {
    if (!ImGui::BeginDragDropTarget()) return;
    Engine& engine = session_->engine();
    const ImVec2 mouse = ImGui::GetMousePos();
    const Vec2 panel = (Vec2{mouse.x, mouse.y} - origin) * pixels;
    if (session_->is_3d()) {
        const ImGuiPayload* payload = ImGui::GetDragDropPayload();
        Json components = Json::object();
        if (payload && payload->IsDataType(kAssetPayload))
            components = components_of(AssetId(std::string_view(static_cast<const char*>(payload->Data),
                                                                static_cast<std::size_t>(payload->DataSize))));
        accept_dropped_asset(standing_on(surface_at(panel), components), pick_3d(panel));
        ImGui::EndDragDropTarget();
        return;
    }
    const Vec2 world = camera_.to_world(panel);
    // The selected entity goes first, so that something in front of it can be avoided.
    Entity target = doc().entity(doc().primary());
    if (!engine.registry().valid(target) ||
        !pick_bounds(engine.assets(), engine.registry(), target, marker_size(engine.registry(), target, camera_),
                     session_->engine().default_font())
             .contains(in_screen_space(engine.registry(), target) ? panel : world))
        target = pick(engine.assets(), engine.registry(), camera_, panel, session_->engine().default_font());
    const Vec2 place = grid_.snap ? snap(world, grid_.size) : world;
    accept_dropped_asset({place.x, place.y, 0.0f}, target);
    ImGui::EndDragDropTarget();
}

void EditorUi::draw_scene_menu() {
    if (!ImGui::BeginPopup("##scene_menu")) return;
    if (doc().primary() != kNoEntity) {
        draw_entity_menu(doc().primary());
        ImGui::Separator();
    }
    if (ImGui::BeginMenu("Create here")) {
        draw_create_menu(menu_position_);
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Paste", shortcut_label("Ctrl+V").c_str(), false, session_->can_paste()))
        action([this] { return session_->paste(paste_offset()); });
    ImGui::EndPopup();
}

void EditorUi::handle_scene_mouse(Vec2 origin, float pixels) {
    Engine& engine = session_->engine();
    AssetManager& assets = engine.assets();
    const Registry& registry = engine.registry();
    const ImGuiIO& io = ImGui::GetIO();
    const Vec2 mouse = (Vec2{io.MousePos.x, io.MousePos.y} - origin) * pixels;
    const float click_distance = 4.0f * pixels;

    mouse_text_.clear();
    if (ImGui::IsItemHovered()) {
        if (io.MouseWheel != 0.0f) camera_.zoom_at(mouse, std::pow(1.15f, io.MouseWheel));
        const Vec2 world = camera_.to_world(mouse);
        mouse_text_ = std::format("{}, {}", std::lround(world.x), std::lround(world.y));
    }

    if (ImGui::IsItemActivated()) {
        drag_start_ = mouse;
        drag_click_selects_ = false;
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyShift && !ImGui::IsKeyDown(ImGuiKey_Space)) {
            const EntityKey hit =
                clicked_key(pick(assets, registry, camera_, mouse, session_->engine().default_font()));
            const auto under_mouse = [&](EntityKey key) {
                const Entity e = doc().entity(key);
                const Vec2 point = in_screen_space(registry, e) ? mouse : camera_.to_world(mouse);
                return pick_bounds(assets, registry, e, marker_size(registry, e, camera_),
                                   session_->engine().default_font())
                    .contains(point);
            };
            if (io.KeyCtrl) {
                if (hit != kNoEntity) doc().toggle(hit);
                drag_ = hit == kNoEntity ? Drag::Select : Drag::None;
            } else if (doc().primary() != kNoEntity && under_mouse(doc().primary())) {
                // Drags the selection also when something else is in front; a click without moving selects that.
                drag_ = Drag::Pending;
                drag_click_selects_ = true;
            } else if (hit != kNoEntity) {
                if (!doc().selected(hit)) doc().select(hit);
                drag_ = Drag::Pending;
            } else {
                doc().select(kNoEntity);
                drag_ = Drag::Select;
            }
        } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && io.KeyShift) {
            drag_ = Drag::Select;
        } else {
            drag_ = Drag::Pan;
        }
        if (drag_ == Drag::Pending) {
            drag_positions_.clear();
            // The primary entity first: it is the one that snaps to the grid.
            drag_positions_.emplace_back(doc().primary(), doc().position(doc().primary()));
            const std::vector<EntityKey> top = doc().top_level(doc().selection());
            if (std::find(top.begin(), top.end(), doc().primary()) == top.end()) drag_positions_.clear();
            for (const EntityKey key : top)
                if (key != doc().primary()) drag_positions_.emplace_back(key, doc().position(key));
        }
    }

    if (ImGui::IsItemActive()) {
        const Vec2 distance = mouse - drag_start_;
        if (drag_ == Drag::Pan) camera_.pan(Vec2{io.MouseDelta.x, io.MouseDelta.y} * pixels);
        if (drag_ == Drag::Pending && length(distance) > click_distance) drag_ = Drag::Move;
        if (drag_ == Drag::Move && !drag_positions_.empty()) {
            const bool screen = in_screen_space(registry, doc().entity(drag_positions_.front().first));
            const Vec2 delta = screen ? distance : distance / camera_.view().zoom;
            const Vec2 from = drag_positions_.front().second;
            const Vec2 to = grid_.snap != io.KeyAlt ? snap(from + delta, grid_.size) : from + delta;
            std::vector<std::pair<EntityKey, Vec2>> positions = drag_positions_;
            for (auto& [key, position] : positions)
                position += to - from;
            edit([this, positions = std::move(positions)] { return doc().set_positions(positions, "drag"); });
        }
    }

    if (ImGui::IsItemDeactivated()) {
        if (drag_ == Drag::Pending && drag_click_selects_) {
            const EntityKey hit =
                clicked_key(pick(assets, registry, camera_, mouse, session_->engine().default_font()));
            if (hit != kNoEntity) doc().select(hit);
        }
        if (drag_ == Drag::Select && length(mouse - drag_start_) > click_distance) {
            std::vector<EntityKey> keys = io.KeyCtrl || io.KeyShift ? doc().selection() : std::vector<EntityKey>{};
            for (const Entity e :
                 pick_rect(assets, registry, camera_, drag_start_, mouse, session_->engine().default_font())) {
                const EntityKey key = doc().owner(doc().key_of(e));  // whole prefab instances
                if (std::find(keys.begin(), keys.end(), key) == keys.end()) keys.push_back(key);
            }
            doc().set_selection(std::move(keys));
        }
        if (drag_ == Drag::Pan && ImGui::IsMouseReleased(ImGuiMouseButton_Right) &&
            length(mouse - drag_start_) <= click_distance) {
            const EntityKey hit =
                clicked_key(pick(assets, registry, camera_, mouse, session_->engine().default_font()));
            if (!doc().selected(hit)) doc().select(hit);
            const Vec2 world = camera_.to_world(mouse);
            const Vec2 place = grid_.snap ? snap(world, grid_.size) : world;
            menu_position_ = {place.x, place.y, 0.0f};
            ImGui::OpenPopup("##scene_menu");
        }
        drag_ = Drag::None;
    }
}

void EditorUi::accept_dropped_asset(Vec3 position, Entity target) {
    const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kAssetPayload);
    if (!payload) return;
    const AssetId id(
        std::string_view(static_cast<const char*>(payload->Data), static_cast<std::size_t>(payload->DataSize)));
    const AssetInfo* info = session_->engine().assets().info(id);
    if (!info) return;
    if (info->type == "scene") {
        open_asset(*info);
        return;
    }
    const EntityKey key = doc().key_of(target);
    if (info->type == "script" && key != kNoEntity) {
        edit([this, key, id] { return doc().set_field({key}, "Script", "script", id.str()); });
        doc().select(key);
        return;
    }
    if (info->type == "material" && session_->is_3d()) {
        if (key == kNoEntity) return notify("Drop a material onto an entity", true);
        edit([this, key, id] { return session_->set_material(key, id); });
        doc().select(key);
        return;
    }
    action([this, id, position]() -> Result<void> {
        if (Result<EntityKey> placed = session_->place_asset(id, position); !placed) return Error{placed.error()};
        focus_panel_ = "Scene";
        return {};
    });
}

void EditorUi::draw_grid(ImDrawList* list, Vec2 origin, Vec2 size, float pixels) {
    if (!grid_.visible) return;
    const float step = visible_grid_step(grid_.size, camera_.view().zoom, 8.0f * pixels);
    if (step <= 0.0f) return;
    const Rect area = camera_.view().visible_bounds();
    const auto color = [&](float value) {
        if (std::abs(value) < step * 0.5f) return IM_COL32(255, 255, 255, 70);  // the axes
        const float major = std::remainder(value, step * 8.0f);
        return std::abs(major) < step * 0.5f ? IM_COL32(255, 255, 255, 34) : IM_COL32(255, 255, 255, 14);
    };
    for (float x = std::ceil(area.x / step) * step; x <= area.x + area.w; x += step) {
        const float at = std::floor(origin.x + camera_.to_panel({x, 0.0f}).x / pixels);
        list->AddLine({at, origin.y}, {at, origin.y + size.y}, color(x));
    }
    for (float y = std::ceil(area.y / step) * step; y <= area.y + area.h; y += step) {
        const float at = std::floor(origin.y + camera_.to_panel({0.0f, y}).y / pixels);
        list->AddLine({origin.x, at}, {origin.x + size.x, at}, color(y));
    }
}

void EditorUi::draw_scene_overlay(ImDrawList* list, Vec2 origin, Vec2 size, float pixels) {
    Engine& engine = session_->engine();
    AssetManager& assets = engine.assets();
    const Registry& registry = engine.registry();
    const Vec2 screen{static_cast<float>(engine.project().window.width),
                      static_cast<float>(engine.project().window.height)};
    const auto to_window = [&](Vec2 panel) { return ImVec2(origin.x + panel.x / pixels, origin.y + panel.y / pixels); };
    const auto at = [&](Vec2 world) { return to_window(camera_.to_panel(world)); };
    bool screen_things = false;

    for (const Entity e : registry.view<Transform>().entities()) {
        const EntityKey key = doc().key_of(e);
        const Transform place = world_transform(registry, e);
        const Transform* transform = &place;
        const bool selected = doc().selected(key);
        const bool on_screen = in_screen_space(registry, e);
        screen_things |= on_screen;

        if (const Camera* camera = registry.try_get<Camera>(e); camera && camera->zoom > 0.0f) {
            const Vec2 half = screen / camera->zoom * 0.5f, center = transform->position.xy();
            const ImVec2 corner = at(center - half);
            list->AddRect(corner, at(center + half), kCameraColor, 0.0f, 0, selected ? 2.0f : 1.0f);
            label(list, {corner.x + 5.0f, corner.y + 3.0f}, kCameraColor, doc().name(key).c_str());
        }
        if (show_colliders_ && !on_screen) {
            const Collider* collider = registry.try_get<Collider>(e);
            const ImU32 color = collider && collider->sensor ? kSensorColor : kColliderColor;
            std::vector<ImVec2> points;
            for (const Vec2 p : collider_outline(registry, e))
                points.push_back(at(p));
            if (!points.empty())
                list->AddPolyline(points.data(), static_cast<int>(points.size()), color, ImDrawFlags_Closed, 1.5f);
            for (const Rect& r : solid_tiles(assets, registry, e, camera_.view().visible_bounds()))
                list->AddRect(at({r.x, r.y}), at({r.x + r.w, r.y + r.h}), IM_COL32(90, 220, 130, 110));
        }

        const bool visible_thing =
            !entity_bounds(assets, registry, e, session_->engine().default_font()).empty() || registry.has<Collider>(e);
        const Rect bounds =
            pick_bounds(assets, registry, e, marker_size(registry, e, camera_), session_->engine().default_font());
        if (!visible_thing) {
            const ImVec2 c = on_screen ? to_window(transform->position.xy()) : at(transform->position.xy());
            const float r = 7.0f;
            list->AddQuadFilled({c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y},
                                IM_COL32(30, 34, 42, 200));
            list->AddQuad({c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y},
                          selected ? kSelectedColor : IM_COL32(190, 200, 215, 255), 1.5f);
            if (!registry.has<Camera>(e))
                label(list, {c.x + r + 6.0f, c.y - ImGui::GetFontSize() / 2}, IM_COL32(210, 218, 230, 255),
                      doc().name(key).c_str());
        }
        if (selected) {
            const Vec2 low{bounds.x, bounds.y}, high{bounds.x + bounds.w, bounds.y + bounds.h};
            const ImVec2 a = on_screen ? to_window(low) : at(low), b = on_screen ? to_window(high) : at(high);
            list->AddRect({a.x - 2.0f, a.y - 2.0f}, {b.x + 2.0f, b.y + 2.0f}, kSelectedColor, 0.0f, 0,
                          key == doc().primary() ? 2.0f : 1.0f);
        }
    }
    if (screen_things) {
        // Things in screen space are drawn from the view's top left corner, so show where the screen ends.
        const ImVec2 end = to_window(screen);
        list->AddRect({origin.x, origin.y}, end, IM_COL32(220, 130, 220, 150));
        label(list, {end.x - 58.0f, end.y - ImGui::GetFontSize() - 4.0f}, IM_COL32(235, 150, 235, 255), "screen");
    }
    label(list, {origin.x + 8.0f, origin.y + size.y - ImGui::GetFontSize() - 7.0f}, IM_COL32(220, 225, 235, 255),
          mouse_text_.c_str());
    if (drag_ == Drag::Select) {
        const ImVec2 mouse = ImGui::GetMousePos(), start = to_window(drag_start_);
        const ImVec2 low{std::min(mouse.x, start.x), std::min(mouse.y, start.y)};
        const ImVec2 high{std::max(mouse.x, start.x), std::max(mouse.y, start.y)};
        list->AddRectFilled(low, high, IM_COL32(106, 165, 245, 40));
        list->AddRect(low, high, IM_COL32(106, 165, 245, 200));
    }
}

// --- Menus shared with the entity list ---

namespace {

// Calls draw for each template, inside of its submenu.
void for_each_template(const std::vector<EntityTemplate>& templates,
                       const std::function<void(const EntityTemplate&)>& draw) {
    for (std::size_t i = 0; i < templates.size();) {
        const std::string& group = templates[i].group;
        std::size_t end = i + 1;
        while (!group.empty() && end < templates.size() && templates[end].group == group)
            ++end;
        const bool open = group.empty() || ImGui::BeginMenu(group.c_str());
        for (; i < end; ++i)
            if (open) draw(templates[i]);
        if (open && !group.empty()) ImGui::EndMenu();
    }
}

}  // namespace

// `position` is relative to the parent. In 3D it is a place on a surface.
void EditorUi::draw_create_menu(Vec3 position, EntityKey parent) {
    const bool stands = session_->is_3d() && parent == kNoEntity;
    for_each_template(entity_templates(doc().dimension()), [&](const EntityTemplate& entity) {
        if (ImGui::MenuItem(entity.label.c_str()))
            action([this, &entity, position, parent, stands]() -> Result<void> {
                const Vec3 place = stands ? standing_on({position}, entity.entity["components"]) : position;
                Result<EntityKey> created = session_->create_from_template(entity, place, parent);
                if (!created) return Error{created.error()};
                scroll_to_ = created.value();
                reveal(created.value());
                return {};
            });
        ImGui::SetItemTooltip("%s", entity.help.c_str());
    });
    if (parent != kNoEntity) return;
    const std::vector<AssetInfo> prefabs = session_->engine().assets().entries("prefab");
    if (prefabs.empty()) return;
    ImGui::Separator();
    if (ImGui::BeginMenu("Prefab")) {
        for (const AssetInfo& prefab : prefabs)
            if (ImGui::MenuItem(prefab.id.str().c_str())) place_in_scene(prefab.id, position);
        ImGui::EndMenu();
    }
}

// `surface`: a place in the scene; in 3D the new entity stands on it.
void EditorUi::place_in_scene(AssetId asset, Vec3 surface) {
    action([this, asset, surface]() -> Result<void> {
        const Vec3 position = session_->is_3d() ? standing_on({surface}, components_of(asset)) : surface;
        Result<EntityKey> placed = session_->place_asset(asset, position);
        if (!placed) return Error{placed.error()};
        scroll_to_ = placed.value();
        return {};
    });
}

void EditorUi::draw_entity_menu(EntityKey key) {
    if (ImGui::MenuItem("Rename", "F2")) {
        renaming_ = key;
        rename_text_ = doc().name(key);
        rename_focus_ = true;
        reveal(key);
        focus_panel_ = "Entities";
    }
    if (ImGui::MenuItem("Copy", shortcut_label("Ctrl+C").c_str())) session_->copy_selection();
    if (ImGui::MenuItem("Duplicate", shortcut_label("Ctrl+D").c_str()))
        action([this] { return doc().duplicate(doc().selection(), paste_offset()); });
    if (ImGui::MenuItem("Delete", "Del")) action([this] { return doc().remove(doc().selection()); });
    ImGui::Separator();
    const auto family = [&] {
        ImGui::Separator();
        if (ImGui::BeginMenu("Create below it")) {
            draw_create_menu({}, key);
            ImGui::EndMenu();
        }
        const bool child = doc().parent(key) != kNoEntity && !doc().is_part(key);
        if (child && ImGui::MenuItem("Take out of its parent"))
            action([this] { return doc().move_in_tree(doc().selection(), kNoEntity); });
    };
    if (doc().is_part(key)) {
        if (ImGui::MenuItem("Select the prefab instance")) doc().select(doc().owner(key));
        return family();
    }
    if (ImGui::MenuItem("Save as prefab...")) {
        dialog_entity_ = key;
        open_dialog(Dialog::SavePrefab);
    }
    const bool instance = !doc().prefab(key).empty();
    if (ImGui::MenuItem("Apply changes to prefab", nullptr, false, instance))
        action([this, key]() -> Result<void> {
            Result<void> applied = session_->apply_to_prefab(key);
            if (applied) notify("Changed " + doc().prefab(key).str());
            return applied;
        });
    if (ImGui::MenuItem("Unlink from prefab", nullptr, false, instance))
        action([this, key] { return session_->unlink_prefab(key); });
    family();
}

}  // namespace maze::editor

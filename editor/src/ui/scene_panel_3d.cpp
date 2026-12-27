// The scene view of 3D scenes: free camera, picking, gizmos, and the drawing over the picture. Positions called `mouse`
// and `place` are pixels of the view, from its top left corner.
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>

#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/platform/files.hpp"
#include "maze/render2d/components.hpp"
#include "maze/scene/scene.hpp"
#include "maze/scene/scene_manager.hpp"
#include "ui/editor_ui.hpp"
#include "ui/imgui_layer.hpp"

namespace maze::editor {

namespace {

constexpr ImU32 kColliderColor = IM_COL32(90, 220, 130, 200);
constexpr ImU32 kSensorColor = IM_COL32(240, 220, 90, 200);
constexpr ImU32 kHelperColor = IM_COL32(120, 170, 255, 210);
constexpr ImU32 kHoverColor = IM_COL32(255, 226, 90, 255);
constexpr std::array<ImU32, 3> kAxisColors{IM_COL32(236, 84, 92, 255), IM_COL32(126, 204, 74, 255),
                                           IM_COL32(82, 150, 250, 255)};
constexpr float kIconRadius = 13.0f;
constexpr float kAxisButtonRadius = 9.0f;

ImVec2 im(Vec2 v) { return {v.x, v.y}; }

ImU32 faded(ImU32 color, float strength) {
    const auto alpha =
        static_cast<ImU32>(static_cast<float>(color >> IM_COL32_A_SHIFT) * std::clamp(strength, 0.0f, 1.0f));
    return (color & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
}

// Things with a 2D component lie on the screen, whatever their "space" says.
bool lies_on_screen(const Registry& registry, Entity e) {
    return registry.has<Sprite>(e) || registry.has<Shape>(e) || registry.has<Text>(e);
}

struct IconStyle {
    ImU32 color;
    const char* name;
};
IconStyle icon_style(Icon3D kind) {
    switch (kind) {
    case Icon3D::Camera: return {IM_COL32(130, 180, 255, 255), "camera"};
    case Icon3D::Sun: return {IM_COL32(255, 214, 90, 255), "sun"};
    case Icon3D::PointLight: return {IM_COL32(255, 226, 140, 255), "point light"};
    case Icon3D::SpotLight: return {IM_COL32(255, 226, 140, 255), "spot light"};
    case Icon3D::Environment: return {IM_COL32(140, 210, 240, 255), "environment"};
    case Icon3D::Sound: return {IM_COL32(230, 160, 100, 255), "sound"};
    case Icon3D::Trigger: return {IM_COL32(240, 220, 90, 255), "trigger area"};
    case Icon3D::Collider: return {IM_COL32(110, 225, 145, 255), "collider"};
    case Icon3D::Character: return {IM_COL32(110, 225, 145, 255), "character"};
    case Icon3D::Model: return {IM_COL32(225, 130, 220, 255), "no model"};
    case Icon3D::None:
    case Icon3D::Entity: break;
    }
    return {IM_COL32(200, 208, 222, 255), "entity"};
}

// Small signs made of lines, so that they need no pictures. `r` is about half of the size.
void draw_sign(ImDrawList* list, Icon3D kind, ImVec2 c, float r, ImU32 color) {
    const float w = std::max(1.0f, r * 0.16f);
    const auto ray = [&](float degrees, float from, float to) {
        const float a = to_radians(degrees);
        list->AddLine({c.x + std::cos(a) * from, c.y + std::sin(a) * from},
                      {c.x + std::cos(a) * to, c.y + std::sin(a) * to}, color, w);
    };
    switch (kind) {
    case Icon3D::Camera:
        list->AddRectFilled({c.x - r * 0.95f, c.y - r * 0.55f}, {c.x + r * 0.35f, c.y + r * 0.55f}, color, r * 0.15f);
        list->AddTriangleFilled({c.x + r * 0.4f, c.y}, {c.x + r, c.y - r * 0.5f}, {c.x + r, c.y + r * 0.5f}, color);
        break;
    case Icon3D::Sun:
        list->AddCircleFilled(c, r * 0.45f, color);
        for (int i = 0; i < 8; ++i)
            ray(45.0f * static_cast<float>(i), r * 0.65f, r);
        break;
    case Icon3D::PointLight:
        list->AddCircleFilled({c.x, c.y - r * 0.2f}, r * 0.6f, color);
        list->AddRectFilled({c.x - r * 0.28f, c.y + r * 0.45f}, {c.x + r * 0.28f, c.y + r * 0.9f}, color);
        break;
    case Icon3D::SpotLight:
        list->AddTriangleFilled({c.x, c.y - r * 0.8f}, {c.x - r * 0.75f, c.y + r * 0.35f},
                                {c.x + r * 0.75f, c.y + r * 0.35f}, color);
        for (const float degrees : {60.0f, 90.0f, 120.0f})
            ray(degrees, r * 0.6f, r);
        break;
    case Icon3D::Environment:
        list->AddCircleFilled({c.x - r * 0.4f, c.y + r * 0.15f}, r * 0.4f, color);
        list->AddCircleFilled({c.x + r * 0.05f, c.y - r * 0.15f}, r * 0.5f, color);
        list->AddCircleFilled({c.x + r * 0.5f, c.y + r * 0.2f}, r * 0.35f, color);
        list->AddRectFilled({c.x - r * 0.4f, c.y + r * 0.1f}, {c.x + r * 0.5f, c.y + r * 0.55f}, color, r * 0.2f);
        break;
    case Icon3D::Sound:
        list->AddRectFilled({c.x - r * 0.8f, c.y - r * 0.3f}, {c.x - r * 0.4f, c.y + r * 0.3f}, color);
        list->AddTriangleFilled({c.x - r * 0.65f, c.y}, {c.x + r * 0.05f, c.y - r * 0.75f},
                                {c.x + r * 0.05f, c.y + r * 0.75f}, color);
        list->PathArcTo({c.x + r * 0.1f, c.y}, r * 0.45f, -0.9f, 0.9f);
        list->PathStroke(color, w);
        list->PathArcTo({c.x + r * 0.1f, c.y}, r * 0.8f, -0.9f, 0.9f);
        list->PathStroke(color, w);
        break;
    case Icon3D::Character:
        list->AddCircleFilled({c.x, c.y - r * 0.55f}, r * 0.35f, color);
        list->AddRectFilled({c.x - r * 0.4f, c.y - r * 0.1f}, {c.x + r * 0.4f, c.y + r * 0.9f}, color, r * 0.35f);
        break;
    case Icon3D::Trigger:
    case Icon3D::Collider:
    case Icon3D::Model:
        list->AddRect({c.x - r * 0.65f, c.y - r * 0.65f}, {c.x + r * 0.65f, c.y + r * 0.65f}, color, 0.0f, 0, w);
        if (kind == Icon3D::Model) {
            list->AddLine({c.x - r * 0.65f, c.y - r * 0.65f}, {c.x + r * 0.65f, c.y + r * 0.65f}, color, w);
            list->AddLine({c.x + r * 0.65f, c.y - r * 0.65f}, {c.x - r * 0.65f, c.y + r * 0.65f}, color, w);
        }
        break;
    case Icon3D::None:
    case Icon3D::Entity: list->AddNgonFilled(c, r * 0.7f, color, 4); break;
    }
}

}  // namespace

// --- Places in the window ---

std::optional<Vec2> EditorUi::world_to_window(Vec3 world) const {
    const std::optional<Vec2> place = Projector(camera_3d_.view()).point(world);
    if (!place) return std::nullopt;
    return panel_to_window(*place);
}

std::optional<Vec2> EditorUi::gizmo_to_window(const std::string& handle) const {
    const std::optional<GizmoShape> shape = gizmo_shape();
    if (!shape) return std::nullopt;
    for (const GizmoHandle h : {GizmoHandle::X, GizmoHandle::Y, GizmoHandle::Z, GizmoHandle::YZ, GizmoHandle::ZX,
                                GizmoHandle::XY, GizmoHandle::View, GizmoHandle::All})
        if (to_string(h) == handle) return world_to_window(shape->grip(h, camera_3d_.view()));
    return std::nullopt;
}

std::optional<Vec2> EditorUi::axis_button_to_window(const std::string& axis) const {
    for (const AxisButton& button : axis_buttons())
        if (axis == std::string(button.positive ? "" : "-") + "xyz"[button.index]) return panel_to_window(button.place);
    return std::nullopt;
}

EditorUi::Surface EditorUi::surface_at(Vec2 mouse) const {
    const Ray ray = camera_3d_.view().screen_to_ray(mouse);
    if (const std::optional<SceneHit> hit = queries_->pick(session_->engine().registry(), ray))
        return {hit->point, hit->normal};
    if (const std::optional<float> ground = intersect(ray, Plane{}); ground && *ground < 500.0f)
        return {ray.at(*ground)};
    return {ray.at(std::min(camera_3d_.distance(), 20.0f))};
}

// On the ground and on level surfaces, things are placed on the grid.
Vec3 EditorUi::standing_on(const Surface& surface, const Json& components) const {
    Vec3 point = surface.point;
    if (snap_3d_.on && surface.normal.y > 0.99f) {
        point.x = snap(point.x, snap_3d_.move);
        point.z = snap(point.z, snap_3d_.move);
    }
    return tidy(point + surface.normal * queries_->height_above_ground(components));
}

Json EditorUi::components_of(AssetId asset) const {
    AssetManager& assets = session_->engine().assets();
    const AssetInfo* info = assets.info(asset);
    if (!info) return Json::object();
    if (info->type == "model") return {{"MeshRenderer", {{"model", asset.str()}}}};
    if (info->type == "prefab")
        if (const AssetHandle<PrefabAsset> prefab = assets.load_now<PrefabAsset>(asset))
            return prefab->document.value("components", Json::object());
    return Json::object();
}

// --- The view ---

void EditorUi::draw_toolbar_3d() {
    const auto mode = [&](const char* text, GizmoMode wanted, const char* tip) {
        if (tool_button(text, gizmo_mode_ == wanted, tip)) gizmo_mode_ = wanted;
        ImGui::SameLine(0.0f, 2.0f);
    };
    mode("Move", GizmoMode::Move, "Move the selection (W)");
    mode("Turn", GizmoMode::Rotate, "Turn the selection (E)");
    mode("Scale", GizmoMode::Scale, "Change the size of the selection (R)");
    ImGui::SameLine(0.0f, 10.0f);
    ImGui::BeginDisabled(gizmo_mode_ == GizmoMode::Scale);  // sizes are always along the entity's own axes
    const bool local = gizmo_local_ || gizmo_mode_ == GizmoMode::Scale;
    if (ImGui::Button(local ? "Own axes###axes" : "World axes###axes", {ImGui::GetFontSize() * 6.0f, 0.0f}))
        gizmo_local_ = !gizmo_local_;
    ImGui::SetItemTooltip("Along the axes of the world, or of the entity (X)");
    ImGui::EndDisabled();
    ImGui::SameLine(0.0f, 10.0f);
    ImGui::Checkbox("Snap", &snap_3d_.on);
    ImGui::SetItemTooltip("Move, turn and scale in steps. Hold Alt for the opposite.");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4.5f);
    switch (gizmo_mode_) {
    case GizmoMode::Move:
        ImGui::DragFloat("##step", &snap_3d_.move, 0.01f, 0.01f, 100.0f, "%.4g m", ImGuiSliderFlags_AlwaysClamp);
        break;
    case GizmoMode::Rotate:
        ImGui::DragFloat("##step", &snap_3d_.angle, 0.5f, 0.1f, 180.0f, "%.4g°", ImGuiSliderFlags_AlwaysClamp);
        break;
    case GizmoMode::Scale:
        ImGui::DragFloat("##step", &snap_3d_.scale, 0.01f, 0.01f, 10.0f, "%.4g x", ImGuiSliderFlags_AlwaysClamp);
        break;
    }
    ImGui::SetItemTooltip("Size of a step");
    ImGui::SameLine(0.0f, 10.0f);
    // In a narrow window they are only in the View menu.
    if (ImGui::GetContentRegionAvail().x < ImGui::GetFontSize() * 12.0f) return ImGui::NewLine();
    ImGui::Checkbox("Grid", &grid_.visible);
    ImGui::SameLine();
    ImGui::Checkbox("Colliders", &show_colliders_3d_);
    ImGui::SetItemTooltip("Show the colliders of all entities, not only of the selection");
}

void EditorUi::frame_scene_3d() {
    const Registry& registry = session_->engine().registry();
    camera_3d_.set_orthographic(false);
    // From behind the game's camera, so that it and what it sees are in the picture.
    const Entity camera = queries_->active_camera(registry);
    if (const auto view = queries_->camera_view(registry, camera, camera_3d_.viewport())) {
        const Vec3 forward = view->screen_to_ray(camera_3d_.viewport() * 0.5f).direction;
        const Vec3 side = normalize(cross(forward, {0, 1, 0}), {1, 0, 0});
        const Vec3 position = view->position - forward * 3.0f + side * 3.0f + Vec3{0.0f, 2.0f, 0.0f};
        camera_3d_.place(position, view->position + forward * 7.0f);
        return;
    }
    Aabb all;
    for (const Entity e : registry.view<Transform>().entities())
        all.include(queries_->world_bounds(registry, e));
    if (all.empty()) all = {{-3, 0, -3}, {3, 3, 3}};
    camera_3d_.look_along({-0.5f, -0.45f, -0.8f});
    camera_3d_.frame(all);
}

void EditorUi::focus_selection_3d() {
    const Registry& registry = session_->engine().registry();
    std::vector<Entity> wanted;
    if (doc().selection().empty()) wanted = registry.view<Transform>().entities();
    for (const EntityKey key : doc().selection())
        wanted.push_back(doc().entity(key));
    Aabb all;
    for (std::size_t i = 0; i < wanted.size(); ++i) {  // `wanted` grows: with everything below
        const Entity e = wanted[i];
        if (!registry.valid(e) || lies_on_screen(registry, e) || !registry.has<Transform>(e)) continue;
        const Aabb box = queries_->world_bounds(registry, e);
        const Vec3 place = doc().world(doc().key_of(e)).position;
        all.include(box.empty() ? Aabb{place - Vec3{0.5f, 0.5f, 0.5f}, place + Vec3{0.5f, 0.5f, 0.5f}} : box);
        if (!doc().selection().empty()) {
            const std::vector<Entity>& below = registry.children(e);
            wanted.insert(wanted.end(), below.begin(), below.end());
        }
    }
    camera_3d_.frame(all);
}

void EditorUi::draw_edit_view_3d(Vec2 origin, Vec2 size, float pixels) {
    Engine& engine = session_->engine();
    const Vec2 viewport{std::floor(size.x * pixels), std::floor(size.y * pixels)};
    if (!resize_target(static_cast<int>(viewport.x), static_cast<int>(viewport.y))) return;
    camera_3d_.set_viewport(viewport);
    if (frame_scene_ && same_size_frames_ >= 2) {  // the layout needs a few frames at the start
        frame_scene_3d();
        frame_scene_ = false;
    }
    ImGui::SetNextItemAllowOverlap();  // a small button lies on top
    ImGui::InvisibleButton("##scene", {size.x, size.y},
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    handle_scene_mouse_3d(origin, pixels);
    draw_drop_target(origin, pixels);
    draw_scene_menu();

    engine.set_view_override_3d(camera_3d_.view());
    ImDrawList* list = ImGui::GetWindowDrawList();
    const Vec2 end = origin + size;
    list->AddImage(reinterpret_cast<ImTextureID>(target_->texture().native()), im(origin), im(end));
    list->PushClipRect(im(origin), im(end), true);
    draw_scene_overlay_3d(list, origin, size, pixels);
    list->PopClipRect();
}

// --- Mouse ---

std::vector<EditorUi::Icon> EditorUi::icons() const {
    const Registry& registry = session_->engine().registry();
    const View3D view = camera_3d_.view();
    const Projector projector(view);
    std::vector<Icon> found;
    for (const Entity e : registry.view<Transform>().entities()) {
        if (lies_on_screen(registry, e)) continue;
        const Icon3D kind = queries_->icon(registry, e);
        if (kind == Icon3D::None) continue;
        const Vec3 place = doc().world(doc().key_of(e)).position;
        const std::optional<Vec2> p = projector.point(place);
        if (!p) continue;
        // Smaller far away, so that a large scene is not covered with them.
        const float distance = length(place - view.position);
        const float size = camera_3d_.orthographic() ? 1.0f : std::clamp(18.0f / std::max(distance, 0.1f), 0.4f, 1.0f);
        if (distance > 150.0f && !camera_3d_.orthographic() && !doc().selected(doc().key_of(e))) continue;
        found.push_back({e, kind, *p, distance, kIconRadius * size});
    }
    // From back to front, as they are drawn.
    std::stable_sort(found.begin(), found.end(), [](const Icon& a, const Icon& b) { return a.distance > b.distance; });
    return found;
}

Entity EditorUi::pick_3d(Vec2 mouse) const {
    Engine& engine = session_->engine();
    const Registry& registry = engine.registry();
    Entity best;
    int best_layer = 0;
    for (const Entity e : registry.view<Transform>().entities()) {
        if (!lies_on_screen(registry, e) ||
            !pick_bounds(engine.assets(), registry, e, 18.0f, engine.default_font()).contains(mouse))
            continue;
        int layer = 0;
        if (const Sprite* sprite = registry.try_get<Sprite>(e)) layer = std::max(layer, sprite->layer);
        if (const Shape* shape = registry.try_get<Shape>(e)) layer = std::max(layer, shape->layer);
        if (const Text* text = registry.try_get<Text>(e)) layer = std::max(layer, text->layer);
        if (best && layer < best_layer) continue;
        best = e;
        best_layer = layer;
    }
    if (best) return best;
    const std::vector<Icon> signs = icons();
    for (auto icon = signs.rbegin(); icon != signs.rend(); ++icon)
        if (length(icon->place - mouse) <= (icon->radius + 2.0f) * view_pixels_) return icon->entity;
    const std::optional<SceneHit> hit = queries_->pick(registry, camera_3d_.view().screen_to_ray(mouse));
    return hit ? hit->entity : kNullEntity;
}

void EditorUi::fly() {
    const auto held = [](ImGuiKey key) { return ImGui::IsKeyDown(key) ? 1.0f : 0.0f; };
    const Vec3 way{held(ImGuiKey_D) - held(ImGuiKey_A), held(ImGuiKey_E) - held(ImGuiKey_Q),
                   held(ImGuiKey_S) - held(ImGuiKey_W)};
    if (way == Vec3{}) return;
    camera_3d_.fly(way, std::min(ImGui::GetIO().DeltaTime, 0.1f), ImGui::GetIO().KeyShift);
    mouse_moved_ = true;
}

void EditorUi::click_in_scene_3d(Vec2 mouse) {
    const ImGuiIO& io = ImGui::GetIO();
    const EntityKey hit = clicked_key(pick_3d(mouse));
    if (io.KeyCtrl || io.KeyShift) {
        if (hit != kNoEntity) doc().toggle(hit);
        return;
    }
    doc().select(hit);
    if (hit == kNoEntity) return;
    scroll_to_ = hit;
    reveal(hit);
}

void EditorUi::handle_scene_mouse_3d(Vec2 origin, float pixels) {
    const ImGuiIO& io = ImGui::GetIO();
    const Registry& registry = session_->engine().registry();
    const Vec2 mouse = (Vec2{io.MousePos.x, io.MousePos.y} - origin) * pixels;
    const Vec2 moved = Vec2{io.MouseDelta.x, io.MouseDelta.y} * pixels;
    const float click_distance = 4.0f * pixels;
    const View3D view = camera_3d_.view();

    mouse_text_.clear();
    gizmo_hover_ = GizmoHandle::None;
    const auto over_axis_button = [&]() -> std::optional<AxisButton> {
        std::optional<AxisButton> found;
        for (const AxisButton& button : axis_buttons())  // the front ones come last
            if (length(button.place - mouse) <= (kAxisButtonRadius + 2.0f) * pixels) found = button;
        return found;
    };
    if (ImGui::IsItemHovered()) {
        if (io.MouseWheel != 0.0f) {
            if (drag_ == Drag::Look) {
                camera_3d_.change_speed(io.MouseWheel);
                flight_seconds_ = 1.5f;
            } else {
                camera_3d_.zoom(io.MouseWheel);
            }
        }
        if (drag_ == Drag::None && !over_axis_button())
            if (const std::optional<GizmoShape> shape = gizmo_shape())
                gizmo_hover_ = gizmo_hit(*shape, view, mouse, 8.0f * pixels);
        const Ray ray = view.screen_to_ray(mouse);
        if (const std::optional<float> ground = intersect(ray, Plane{}); ground && *ground < 1000.0f) {
            const Vec3 place = ray.at(*ground);
            mouse_text_ = std::format("ground {:.1f}, {:.1f}", place.x, place.z);
        }
    }

    if (ImGui::IsItemActivated()) {
        drag_start_ = mouse;
        mouse_moved_ = false;
        const bool left = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            drag_ = Drag::Look;
        } else if (!left || ImGui::IsKeyDown(ImGuiKey_Space)) {
            drag_ = Drag::Pan;
        } else if (const std::optional<AxisButton> button = over_axis_button()) {
            camera_3d_.look_along(-button->axis);
            drag_ = Drag::None;
        } else if (io.KeyAlt) {
            drag_ = Drag::Orbit;
        } else if (gizmo_hover_ != GizmoHandle::None) {
            drag_ = Drag::Gizmo;
            gizmo_drag_ = GizmoDrag(*gizmo_shape(), gizmo_hover_, view, mouse);
            gizmo_change_ = {};
            gizmo_start_.clear();
            for (const EntityKey key : doc().top_level(doc().selection()))
                if (registry.has<Transform>(doc().entity(key))) gizmo_start_.emplace_back(key, doc().world(key));
        } else {
            drag_ = Drag::Pending;
            drag_positions_.clear();
            // Things on the screen are dragged as in 2D.
            const EntityKey hit = clicked_key(pick_3d(mouse));
            if (hit != kNoEntity && !io.KeyCtrl && !io.KeyShift && lies_on_screen(registry, doc().entity(hit))) {
                if (!doc().selected(hit)) doc().select(hit);
                drag_positions_.emplace_back(hit, doc().position(hit));
            }
        }
    }

    if (ImGui::IsItemActive()) {
        if (length(mouse - drag_start_) > click_distance) mouse_moved_ = true;
        switch (drag_) {
        case Drag::Look:
            if (mouse_moved_) camera_3d_.look(moved);
            fly();
            break;
        case Drag::Orbit: camera_3d_.orbit(moved); break;
        case Drag::Pan: camera_3d_.pan(moved); break;
        case Drag::Gizmo:
            if (mouse_moved_) drag_gizmo(mouse);
            break;
        case Drag::Pending:
            if (mouse_moved_) drag_ = drag_positions_.empty() ? Drag::Select : Drag::Move;
            break;
        case Drag::Move: {
            const auto [key, from] = drag_positions_.front();
            edit([this, key = key, to = from + mouse - drag_start_] {
                return doc().set_positions({{key, {std::round(to.x), std::round(to.y)}}}, "drag");
            });
            break;
        }
        case Drag::Select:
        case Drag::None: break;
        }
    }

    if (ImGui::IsItemDeactivated()) {
        // A click on a handle without moving means what is behind it.
        if (drag_ == Drag::Pending || (drag_ == Drag::Gizmo && !mouse_moved_)) click_in_scene_3d(mouse);
        if (drag_ == Drag::Look && !mouse_moved_) {
            const EntityKey hit = clicked_key(pick_3d(mouse));
            if (!doc().selected(hit)) doc().select(hit);
            menu_position_ = standing_on(surface_at(mouse), Json::object());
            ImGui::OpenPopup("##scene_menu");
        }
        if (drag_ == Drag::Select) {
            const Vec2 low{std::min(mouse.x, drag_start_.x), std::min(mouse.y, drag_start_.y)};
            const Rect area{low.x, low.y, std::abs(mouse.x - drag_start_.x), std::abs(mouse.y - drag_start_.y)};
            std::vector<EntityKey> keys = io.KeyCtrl || io.KeyShift ? doc().selection() : std::vector<EntityKey>{};
            const Projector projector(view);
            for (const Entity e : registry.view<Transform>().entities()) {
                const EntityKey key = doc().owner(doc().key_of(e));
                Vec2 middle;
                bool seen = true;
                if (lies_on_screen(registry, e)) {
                    middle =
                        pick_bounds(session_->engine().assets(), registry, e, 1.0f, session_->engine().default_font())
                            .center();
                } else {
                    const Aabb box = queries_->world_bounds(registry, e);
                    const std::optional<Vec2> place =
                        projector.point(box.empty() ? doc().world(doc().key_of(e)).position : box.center());
                    seen = place.has_value();
                    middle = place.value_or(Vec2{});
                    // Not the floor below everything: what reaches beyond the rectangle on all sides is not meant.
                    Vec2 first{FLT_MAX, FLT_MAX}, last{-FLT_MAX, -FLT_MAX};
                    for (int i = 0; i < 8 && !box.empty(); ++i) {
                        const std::optional<Vec2> corner =
                            projector.point({(i & 1) != 0 ? box.max.x : box.min.x, (i & 2) != 0 ? box.max.y : box.min.y,
                                             (i & 4) != 0 ? box.max.z : box.min.z});
                        if (!corner) seen = false;  // it goes past the camera
                        first = {std::min(first.x, corner.value_or(first).x),
                                 std::min(first.y, corner.value_or(first).y)};
                        last = {std::max(last.x, corner.value_or(last).x), std::max(last.y, corner.value_or(last).y)};
                    }
                    if (first.x < area.x && first.y < area.y && last.x > area.x + area.w && last.y > area.y + area.h)
                        seen = false;
                }
                if (seen && area.contains(middle) && std::find(keys.begin(), keys.end(), key) == keys.end())
                    keys.push_back(key);
            }
            doc().set_selection(std::move(keys));
        }
        drag_ = Drag::None;
    }
}

// --- Gizmo ---

std::optional<GizmoShape> EditorUi::gizmo_shape() const {
    const Registry& registry = session_->engine().registry();
    const EntityKey key = doc().primary();
    const Entity e = doc().entity(key);
    if (!registry.valid(e) || !registry.has<Transform>(e) || lies_on_screen(registry, e)) return std::nullopt;
    const Transform place = doc().world(key);
    const View3D view = camera_3d_.view();
    if (!Projector(view).point(place.position)) return std::nullopt;
    const bool own = gizmo_local_ || gizmo_mode_ == GizmoMode::Scale;
    return GizmoShape::make(gizmo_mode_, {place.position, own ? Quat::from_euler(place.rotation) : Quat{}}, view,
                            kGizmoPixels * view_pixels_);
}

void EditorUi::drag_gizmo(Vec2 mouse) {
    SnapSettings3D snapping = snap_3d_;
    snapping.on = snapping.on != ImGui::GetIO().KeyAlt;
    gizmo_change_ = gizmo_drag_.update(camera_3d_.view(), mouse, snapping);
    std::vector<std::pair<EntityKey, Transform>> places = gizmo_start_;
    for (auto& [key, place] : places)
        place = gizmo_drag_.apply(gizmo_change_, place);
    const GizmoMode mode = gizmo_drag_.mode();
    const TransformFields fields{mode == GizmoMode::Move || places.size() > 1, mode == GizmoMode::Rotate,
                                 mode == GizmoMode::Scale};
    const char* name = mode == GizmoMode::Move ? "Move" : mode == GizmoMode::Rotate ? "Turn" : "Scale";
    edit([this, places = std::move(places), fields, name] { return doc().set_world(places, fields, name, "gizmo"); });
}

void EditorUi::draw_gizmo(ImDrawList* list, Vec2 origin, float pixels) {
    const std::optional<GizmoShape> shape = gizmo_shape();
    if (!shape) return;
    const Projector projector(camera_3d_.view());
    const Vec3 to_origin = normalize(shape->frame.origin - camera_3d_.position());
    const GizmoHandle active = drag_ == Drag::Gizmo ? gizmo_drag_.handle() : gizmo_hover_;
    const float scale = std::max(ImGui::GetFontSize() / 15.0f, 1.0f);
    const auto window = [&](Vec2 p) { return ImVec2(origin.x + p.x / pixels, origin.y + p.y / pixels); };
    const auto line = [&](Vec3 a, Vec3 b, ImU32 color, float width) {
        if (const auto p = projector.line(a, b))
            list->AddLine(window(p->first), window(p->second), color, width * scale);
    };
    constexpr std::array kAxisHandles{GizmoHandle::X, GizmoHandle::Y, GizmoHandle::Z};
    constexpr std::array kPlaneHandles{GizmoHandle::YZ, GizmoHandle::ZX, GizmoHandle::XY};
    const std::optional<Vec2> middle = projector.point(shape->frame.origin);
    if (!middle) return;
    const ImVec2 center = window(*middle);

    if (shape->mode == GizmoMode::Rotate) {
        const float radius =
            shape->size * kViewRing / world_size(camera_3d_.view(), shape->frame.origin, 1.0f) / pixels;
        list->AddCircle(center, radius, active == GizmoHandle::View ? kHoverColor : IM_COL32(210, 216, 228, 130), 64,
                        1.5f * scale);
        for (std::size_t i = 0; i < 3; ++i) {
            const std::vector<Vec3> points = shape->ring(static_cast<int>(i));
            for (std::size_t k = 0; k < points.size(); ++k) {
                const Vec3 a = points[k], b = points[(k + 1) % points.size()];
                const bool behind = dot((a + b) * 0.5f - shape->frame.origin, to_origin) > shape->size * 0.1f;
                const ImU32 color = active == kAxisHandles[i] ? kHoverColor : kAxisColors[i];
                line(a, b, behind ? faded(color, 0.22f) : color, behind ? 1.5f : 3.0f);
            }
        }
    } else {
        for (std::size_t i = 0; i < 3; ++i) {
            if (!shape->plane_visible[i]) continue;
            std::array<ImVec2, 4> corners;
            const std::array<Vec3, 4> square = shape->plane(static_cast<int>(i));
            bool seen = true;
            for (std::size_t k = 0; k < 4; ++k) {
                const std::optional<Vec2> p = projector.point(square[k]);
                seen = seen && p;
                corners[k] = window(p.value_or(Vec2{}));
            }
            if (!seen) continue;
            const ImU32 color = active == kPlaneHandles[i] ? kHoverColor : kAxisColors[i];
            list->AddConvexPolyFilled(corners.data(), 4, faded(color, 0.35f));
            list->AddPolyline(corners.data(), 4, color, ImDrawFlags_Closed, 1.5f * scale);
        }
        for (std::size_t i = 0; i < 3; ++i) {
            if (!shape->axis_visible[i]) continue;
            const ImU32 color = active == kAxisHandles[i] ? kHoverColor : kAxisColors[i];
            const Vec3 end = shape->axis_end(static_cast<int>(i));
            line(shape->frame.origin, end, color, 3.0f);
            const std::optional<Vec2> tip = projector.point(end);
            if (!tip) continue;
            const ImVec2 t = window(*tip);
            if (shape->mode == GizmoMode::Scale) {
                const float h = 5.0f * scale;
                list->AddRectFilled({t.x - h, t.y - h}, {t.x + h, t.y + h}, color, 1.0f);
                continue;
            }
            const Vec2 way = *tip - *middle;
            const float long_way = length(way);
            const Vec2 d = long_way > 0.0f ? way / long_way : Vec2{1.0f, 0.0f}, n{-d.y, d.x};
            const float h = 6.0f * scale;
            list->AddTriangleFilled({t.x + d.x * h * 2.2f, t.y + d.y * h * 2.2f}, {t.x + n.x * h, t.y + n.y * h},
                                    {t.x - n.x * h, t.y - n.y * h}, color);
        }
        const bool scaling = shape->mode == GizmoMode::Scale;
        const ImU32 color =
            active == GizmoHandle::View || active == GizmoHandle::All ? kHoverColor : IM_COL32(236, 240, 248, 255);
        const float h = (scaling ? 6.0f : 5.0f) * scale;
        if (scaling)
            list->AddRectFilled({center.x - h, center.y - h}, {center.x + h, center.y + h}, color, 1.0f);
        else
            list->AddCircleFilled(center, h, color);
    }

    if (drag_ != Drag::Gizmo || !mouse_moved_) return;
    std::string text;
    switch (shape->mode) {
    case GizmoMode::Move:
        text =
            std::format("{:.2f}, {:.2f}, {:.2f} m", gizmo_change_.move.x, gizmo_change_.move.y, gizmo_change_.move.z);
        break;
    case GizmoMode::Rotate: text = std::format("{:.1f}°", gizmo_change_.amount); break;
    case GizmoMode::Scale: text = std::format("{:.2f} x", gizmo_change_.amount); break;
    }
    const ImVec2 at = ImGui::GetMousePos();
    label(list, {at.x + 16.0f, at.y + 18.0f}, IM_COL32(255, 236, 170, 255), text.c_str());
}

// --- Axis buttons ---

std::vector<EditorUi::AxisButton> EditorUi::axis_buttons() const {
    const float scale = std::max(ImGui::GetFontSize() / 15.0f, 1.0f) * view_pixels_;
    const Vec2 center{camera_3d_.viewport().x - 50.0f * scale, 50.0f * scale};
    const Quat to_camera = conjugate(camera_3d_.rotation());
    std::vector<AxisButton> buttons;
    for (int i = 0; i < 3; ++i)
        for (const bool positive : {true, false}) {
            AxisButton button;
            const float sign = positive ? 1.0f : -1.0f;
            button.axis = {i == 0 ? sign : 0.0f, i == 1 ? sign : 0.0f, i == 2 ? sign : 0.0f};
            const Vec3 seen = rotate(to_camera, button.axis);
            button.place = center + Vec2{seen.x, -seen.y} * (32.0f * scale);
            button.index = i;
            button.positive = positive;
            button.depth = seen.z;  // towards the viewer
            buttons.push_back(button);
        }
    std::stable_sort(buttons.begin(), buttons.end(),
                     [](const AxisButton& a, const AxisButton& b) { return a.depth < b.depth; });
    return buttons;
}

void EditorUi::draw_axis_buttons(ImDrawList* list, Vec2 origin, float pixels) {
    const float scale = std::max(ImGui::GetFontSize() / 15.0f, 1.0f);
    const auto window = [&](Vec2 p) { return ImVec2(origin.x + p.x / pixels, origin.y + p.y / pixels); };
    const ImVec2 center = window({camera_3d_.viewport().x - 50.0f * scale * pixels, 50.0f * scale * pixels});
    list->AddCircleFilled(center, 45.0f * scale, IM_COL32(20, 23, 29, 120));
    const float radius = kAxisButtonRadius * scale;
    for (const AxisButton& button : axis_buttons()) {
        const ImVec2 at = window(button.place);
        const ImU32 color =
            faded(kAxisColors[static_cast<std::size_t>(button.index)], button.depth < -0.2f ? 0.6f : 1.0f);
        if (button.positive) {
            list->AddLine(center, at, color, 2.0f * scale);
            list->AddCircleFilled(at, radius, color);
            const char letter[2] = {"XYZ"[button.index], 0};
            const ImVec2 size = ImGui::CalcTextSize(letter);
            list->AddText({at.x - size.x / 2, at.y - size.y / 2}, IM_COL32(15, 17, 22, 255), letter);
        } else {
            list->AddCircleFilled(at, radius * 0.72f, IM_COL32(20, 23, 29, 200));
            list->AddCircle(at, radius * 0.72f, color, 0, 1.5f * scale);
        }
    }
}

// --- What the game shows ---

void EditorUi::draw_camera_preview(ImDrawList* list, Vec2 origin, Vec2 size, float pixels) {
    if (!show_camera_preview_ || !previews_) return;
    const Registry& registry = session_->engine().registry();
    // The selected camera, or the one that the game uses.
    Entity camera = doc().entity(doc().primary());
    const ProjectWindow& window = session_->engine().project().window;
    const float aspect = static_cast<float>(window.width) / static_cast<float>(std::max(window.height, 1));
    if (!registry.valid(camera) || queries_->icon(registry, camera) != Icon3D::Camera)
        camera = queries_->active_camera(registry);
    if (!registry.valid(camera)) return;
    const float width = std::floor(std::min({size.x * 0.27f, 300.0f, size.y * 0.4f * aspect}));
    const float height = std::floor(width / aspect);
    if (width < 60.0f || height < 40.0f) return;
    const std::optional<View3D> view =
        queries_->camera_view(registry, camera, {std::floor(width * pixels), std::floor(height * pixels)});
    const Texture* picture = view ? previews_->camera(*view) : nullptr;
    if (!picture) return;
    const Vec2 low{origin.x + size.x - width - 10.0f, origin.y + size.y - height - 10.0f},
        high = low + Vec2{width, height};
    list->AddImage(reinterpret_cast<ImTextureID>(picture->native()), im(low), im(high));
    list->AddRect({low.x - 1.0f, low.y - 1.0f}, {high.x + 1.0f, high.y + 1.0f}, kHelperColor, 0.0f, 0, 1.5f);
    label(list, low + Vec2{6.0f, 4.0f}, IM_COL32(170, 205, 255, 255), doc().name(doc().key_of(camera)).c_str());
}

// --- Drawing over the picture ---

void EditorUi::draw_scene_overlay_3d(ImDrawList* list, Vec2 origin, Vec2 size, float pixels) {
    Engine& engine = session_->engine();
    AssetManager& assets = engine.assets();
    const Registry& registry = engine.registry();
    const Vec2 screen{static_cast<float>(engine.project().window.width),
                      static_cast<float>(engine.project().window.height)};
    const float aspect = screen.x / std::max(screen.y, 1.0f);
    const Projector projector(camera_3d_.view());
    const auto window = [&](Vec2 p) { return ImVec2(origin.x + p.x / pixels, origin.y + p.y / pixels); };
    const auto lines = [&](ImU32 color, float width) {
        return [&, color, width](Vec3 a, Vec3 b) {
            if (const auto p = projector.line(a, b)) list->AddLine(window(p->first), window(p->second), color, width);
        };
    };

    if (grid_.visible)
        grid_lines(camera_3d_, [&](const GridLine& line) {
            const ImU32 color = line.axis >= 0 ? faded(kAxisColors[static_cast<std::size_t>(line.axis)], 0.75f)
                                : line.major   ? IM_COL32(255, 255, 255, 60)
                                               : IM_COL32(255, 255, 255, 26);
            lines(faded(color, line.strength), line.axis >= 0 ? 1.5f : 1.0f)(line.from, line.to);
        });

    // A parent is outlined with everything below it.
    std::unordered_set<std::uint32_t> below;
    for (const EntityKey key : doc().selection()) {
        std::vector<Entity> open{doc().entity(key)};
        while (!open.empty()) {
            const Entity e = open.back();
            open.pop_back();
            if (!registry.valid(e) || !below.insert(e.index).second) continue;
            const std::vector<Entity>& children = registry.children(e);
            open.insert(open.end(), children.begin(), children.end());
        }
    }
    bool screen_things = false;
    for (const Entity e : registry.view<Transform>().entities()) {
        const EntityKey key = doc().key_of(e);
        const bool selected = doc().selected(key), marked = selected || below.contains(e.index);
        if (lies_on_screen(registry, e)) {
            screen_things = true;
            if (!selected) continue;
            const Rect box = pick_bounds(assets, registry, e, 18.0f, engine.default_font());
            const ImVec2 a = window({box.x, box.y}), b = window({box.x + box.w, box.y + box.h});
            list->AddRect({a.x - 2.0f, a.y - 2.0f}, {b.x + 2.0f, b.y + 2.0f}, kSelectedColor, 0.0f, 0, 2.0f);
            continue;
        }
        if (selected) queries_->helper_lines(registry, e, aspect, lines(kHelperColor, 1.3f));
        if (show_colliders_3d_ || marked)
            queries_->collider_lines(registry, e,
                                     lines(queries_->is_sensor(registry, e) ? kSensorColor : kColliderColor, 1.3f));
        if (Aabb box = marked ? queries_->mesh_bounds(registry, e) : Aabb{}; !box.empty()) {
            const Transform place = doc().world(key);
            // A little larger, so that the outline of the collider does not hide it.
            const float margin = world_size(camera_3d_.view(), place.position, 3.0f * pixels);
            const auto wider = [&](float scale) { return margin / std::max(std::abs(scale), 1e-4f); };
            const Vec3 more{wider(place.scale.x), wider(place.scale.y), wider(place.scale.z)};
            box = {box.min - more, box.max + more};
            const ImU32 color = selected ? kSelectedColor : faded(kSelectedColor, 0.45f);
            box_lines({place.position, Quat::from_euler(place.rotation), place.scale}, box,
                      lines(color, key == doc().primary() ? 2.0f : 1.3f));
        }
    }

    const Vec2 mouse = (Vec2{ImGui::GetMousePos().x, ImGui::GetMousePos().y} - origin) * pixels;
    const float scale = std::max(ImGui::GetFontSize() / 15.0f, 1.0f);
    for (const Icon& icon : icons()) {
        const EntityKey key = doc().key_of(icon.entity);
        const IconStyle style = icon_style(icon.kind);
        const ImVec2 at = window(icon.place);
        const float radius = icon.radius * scale;
        const bool selected = doc().selected(key);
        const bool plain = icon.kind == Icon3D::Entity;  // often only a group: do not cover its children
        if (!plain) list->AddCircleFilled(at, radius, IM_COL32(24, 28, 36, 205));
        if (selected || !plain)
            list->AddCircle(at, radius, selected ? kSelectedColor : faded(style.color, 0.55f), 0,
                            selected ? 2.5f : 1.0f);
        draw_sign(list, icon.kind, at, radius * (plain ? 0.45f : 0.62f), style.color);
        const bool hovered = drag_ == Drag::None && length(icon.place - mouse) <= icon.radius * pixels;
        if (selected || hovered) {
            const std::string name = doc().name(key);
            label(list, {at.x + radius + 6.0f, at.y - ImGui::GetFontSize() / 2.0f}, IM_COL32(226, 232, 242, 255),
                  name.empty() ? style.name : name.c_str());
        }
    }

    if (screen_things) {
        // Text and pictures on top are drawn from the view's top left corner, so show where the screen ends.
        const ImVec2 end = window(screen);
        list->AddRect(im(origin), end, IM_COL32(220, 130, 220, 150));
        label(list, {end.x - 58.0f, end.y - ImGui::GetFontSize() - 4.0f}, IM_COL32(235, 150, 235, 255), "screen");
    }
    if (drag_ != Drag::Look) draw_gizmo(list, origin, pixels);
    draw_camera_preview(list, origin, size, pixels);
    draw_axis_buttons(list, origin, pixels);

    // Under the axis buttons.
    const std::string projection = camera_3d_.orthographic() ? "Without perspective" : "Perspective";
    const ImVec2 text = ImGui::CalcTextSize(projection.c_str());
    ImGui::SetCursorScreenPos(
        {origin.x + size.x - std::max(text.x + 14.0f, 100.0f * scale) - 4.0f, origin.y + 100.0f * scale});
    ImGui::PushStyleColor(ImGuiCol_Button, {0.08f, 0.09f, 0.11f, 0.6f});
    if (ImGui::SmallButton((projection + "###projection").c_str()))
        camera_3d_.set_orthographic(!camera_3d_.orthographic());
    ImGui::PopStyleColor();
    ImGui::SetItemTooltip("Switch between a view with and without perspective");

    std::string status = mouse_text_;
    flight_seconds_ = std::max(0.0f, flight_seconds_ - ImGui::GetIO().DeltaTime);
    if (flight_seconds_ > 0.0f) status = std::format("speed {:.1f} m/s", camera_3d_.speed());
    label(list, {origin.x + 8.0f, origin.y + size.y - ImGui::GetFontSize() - 7.0f}, IM_COL32(220, 225, 235, 255),
          status.c_str());
    if (drag_ == Drag::Select) {
        const Vec2 low{std::min(mouse.x, drag_start_.x), std::min(mouse.y, drag_start_.y)};
        const Vec2 high{std::max(mouse.x, drag_start_.x), std::max(mouse.y, drag_start_.y)};
        list->AddRectFilled(window(low), window(high), IM_COL32(106, 165, 245, 40));
        list->AddRect(window(low), window(high), IM_COL32(106, 165, 245, 200));
    }
}

}  // namespace maze::editor

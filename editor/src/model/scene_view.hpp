#pragma once
// Geometry of the scene view: camera, grid, picking, outlines. No drawing.
#include <vector>

#include "maze/core/math.hpp"
#include "maze/ecs/entity.hpp"
#include "maze/render2d/renderer.hpp"

namespace maze {
class AssetManager;
class Registry;
}  // namespace maze

namespace maze::editor {

struct GridSettings {
    float size = 16.0f;
    bool visible = true;
    bool snap = true;
};

float snap(float value, float grid);
Vec2 snap(Vec2 value, float grid);

// Pan and zoom. Positions named `panel` are pixels from the top left corner of the view.
class ViewCamera {
public:
    static constexpr float kMinZoom = 0.05f;
    static constexpr float kMaxZoom = 32.0f;

    void set_viewport(Vec2 size) { view_.viewport = size; }
    const CameraView& view() const { return view_; }
    void pan(Vec2 panel_delta);                    // the world follows the mouse
    void zoom_at(Vec2 panel, float factor);        // the world position under the mouse stays there
    void set_zoom(float zoom);
    void look_at(Vec2 center) { view_.center = center; }
    void frame(const Rect& world);                 // shows all of it
    Vec2 to_world(Vec2 panel) const { return view_.screen_to_world(panel); }
    Vec2 to_panel(Vec2 world) const { return view_.world_to_screen(world); }

private:
    CameraView view_;
};

// Distance between grid lines to draw, so that they are never closer than min_pixels: a multiple of `grid`.
float visible_grid_step(float grid, float zoom, float min_pixels = 8.0f);

bool in_screen_space(const Registry& registry, Entity e);
// Size of the marker of an entity without picture: 18 pixels, in the units of the entity's space.
float marker_size(const Registry& registry, Entity e, const ViewCamera& camera);
// Area that selects the entity: what it draws, else its collider, else a square of `marker` units around its
// position. `default_font`: Engine::default_font(), for texts without a font. Empty without a Transform. In screen units for entities in screen space.
Rect pick_bounds(AssetManager& assets, const Registry& registry, Entity e, float marker,
                 const Font* default_font = nullptr);

// The entity drawn on top at this place, or kNullEntity. `panel` is used for entities in screen space.
// Tilemaps are only picked when nothing else is there.
Entity pick(AssetManager& assets, const Registry& registry, const ViewCamera& camera, Vec2 panel,
            const Font* default_font = nullptr);
// Entities whose bounds touch the rectangle; tilemaps only when it contains them completely.
std::vector<Entity> pick_rect(AssetManager& assets, const Registry& registry, const ViewCamera& camera, Vec2 from,
                              Vec2 to, const Font* default_font = nullptr);

// Closed outline of the entity's collider in world positions; empty without one.
std::vector<Vec2> collider_outline(const Registry& registry, Entity e);
// Solid tiles of a tilemap inside `area`, joined to one rectangle per run in a row.
std::vector<Rect> solid_tiles(AssetManager& assets, const Registry& registry, Entity e, const Rect& area);

}  // namespace maze::editor

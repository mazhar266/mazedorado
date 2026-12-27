#pragma once
// Draws all entities that have 2D render components.
#include "maze/ecs/entity.hpp"
#include "maze/render2d/components.hpp"
#include "maze/render2d/renderer.hpp"

namespace maze {

class Registry;

// Moves cameras with `follow` set. Once per step, after physics.
void update_cameras(Registry& registry, Vec2 viewport, float dt);

// View of the active camera. Without a camera, world and screen coordinates are the same.
CameraView active_camera_view(const Registry& registry, Vec2 viewport, float alpha);

// Sorts, skips what is outside the view, and draws to the current target. alpha is FixedTimestep::alpha().
// Assets that are not loaded yet are skipped. Texts without a font use `default_font`, or are not drawn without it.
// `more_screen`: how much larger the screen is than the size in the project (ScreenFit::Expand). Elements in screen
// space move by this times their `anchor`.
void render_scene(Renderer2D& renderer, AssetManager& assets, const Registry& registry, const CameraView& view,
                  float alpha, const Font* default_font = nullptr, Vec2 more_screen = {});

// Upright world bounds of what the entity draws, tilemap included; empty when nothing. For picking in the editor.
// In screen units for entities in screen space.
Rect entity_bounds(AssetManager& assets, const Registry& registry, Entity e, const Font* default_font = nullptr);

}  // namespace maze

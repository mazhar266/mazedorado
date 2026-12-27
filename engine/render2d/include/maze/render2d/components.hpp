#pragma once
// Components of the 2D renderer. JSON names and units are listed in docs/components.md.
// Draw order: world space first, then screen space; inside each, by layer, then position z, then entity index.
#include <string>

#include "maze/core/asset_id.hpp"
#include "maze/core/math.hpp"
#include "maze/render2d/renderer.hpp"

namespace maze {

enum class Space { World, Screen };

struct Sprite {
    AssetId texture;
    Rect region;                 // pixels; empty: whole texture. Set by SpriteAnimation when present
    Vec2 size;                   // 0, 0: size of the region
    Vec2 pivot{0.5f, 0.5f};
    Color color;
    bool flip_x = false;
    bool flip_y = false;
    int layer = 0;
    bool visible = true;
    Space space = Space::World;
    Vec2 anchor;                 // only in screen space, see render_scene
    bool operator==(const Sprite&) const = default;
};

struct SpriteAnimation {
    AssetId animation;
    std::string clip;
    float speed = 1.0f;
    bool playing = true;
    // Not saved.
    float time = 0.0f;           // seconds into the clip
    std::string current;         // clip that `time` belongs to; the system restarts when it differs from `clip`
};

enum class ShapeKind { Rect, Circle };

// A plain rectangle or circle: health bars, panels, placeholders.
struct Shape {
    ShapeKind shape = ShapeKind::Rect;
    Vec2 size{32.0f, 32.0f};     // a circle uses size.x as its diameter
    Vec2 pivot{0.5f, 0.5f};
    Color color;
    bool filled = true;
    int layer = 0;
    bool visible = true;
    Space space = Space::World;
    Vec2 anchor;                 // only in screen space, see render_scene
    bool operator==(const Shape&) const = default;
};

struct Text {
    std::string text;
    AssetId font;
    float size = 16.0f;
    Vec2 pivot;                  // 0, 0: the position is the top left corner
    float wrap_width = 0.0f;     // 0: no wrapping
    TextDirection direction = TextDirection::Auto;
    TextAlign align = TextAlign::Start;
    Color color;
    int layer = 0;
    bool visible = true;
    Space space = Space::World;
    Vec2 anchor;                 // only in screen space, see render_scene
    bool operator==(const Text&) const = default;
};

// The entity's position is the centre of the view. The active camera with the lowest entity index is used.
struct Camera {
    bool active = true;
    float zoom = 1.0f;
    std::string follow;          // name of an entity; empty: do not follow
    float smoothing = 0.0f;      // seconds to cover about 63% of the distance; 0: stay on the target
    Vec2 offset;                 // added to the view centre; not limited by bounds (camera shake)
    Rect bounds;                 // the view stays inside; empty: no limit
    bool operator==(const Camera&) const = default;
};

// The entity's position is the top left corner of the map. Rotation is ignored.
struct Tilemap {
    AssetId map;
    int layer = 0;
    bool visible = true;
    bool collision = true;               // solid tiles become static colliders
    std::string collision_layer = "default";
    bool operator==(const Tilemap&) const = default;
};

class AssetManager;
class ComponentRegistry;
void register_render_components(ComponentRegistry& components);
// Types "texture" (Texture), "font" (Font), "animation" (AnimationSet) and "tilemap" (TilemapData, which also
// loads its tileset textures). The renderer must outlive the asset manager.
void register_render_assets(AssetManager& assets, Renderer2D& renderer);

}  // namespace maze

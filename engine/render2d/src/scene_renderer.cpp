#include "maze/render2d/scene_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

#include "affine.hpp"
#include "font.hpp"
#include "maze/assets/asset_manager.hpp"
#include "maze/core/profiler.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/render2d/tilemap.hpp"

namespace maze {

namespace {

float clamp_axis(float center, float view, float low, float length) {
    if (view >= length) return low + length * 0.5f;
    return std::clamp(center, low + view * 0.5f, low + length - view * 0.5f);
}

// Center of the view after `bounds` is applied.
Vec2 inside_bounds(const Camera& camera, Vec2 center, Vec2 viewport) {
    if (camera.bounds.empty() || !(camera.zoom > 0.0f)) return center;
    const Vec2 view = viewport / camera.zoom;
    return {clamp_axis(center.x, view.x, camera.bounds.x, camera.bounds.w),
            clamp_axis(center.y, view.y, camera.bounds.y, camera.bounds.h)};
}

Vec2 absolute(Vec2 v) { return {std::abs(v.x), std::abs(v.y)}; }

// --- From components to draw calls -------------------------------------------

bool make_sprite(AssetManager& assets, const Sprite& s, const Transform& t, SpriteDraw& out) {
    if (!s.visible || s.texture.empty()) return false;
    const AssetHandle<Texture> texture = assets.load<Texture>(s.texture);
    if (!texture) return false;
    out.texture = texture.get();                      // the asset manager keeps it until its next update
    out.region = s.region;
    if (out.region.empty()) {
        out.region = {0.0f, 0.0f, static_cast<float>(texture->width()), static_cast<float>(texture->height())};
    }
    const Vec2 size{s.size.x > 0.0f ? s.size.x : out.region.w, s.size.y > 0.0f ? s.size.y : out.region.h};
    out.size = size * t.scale.xy();                   // negative: mirrored about the pivot
    out.position = t.position.xy();
    out.pivot = s.pivot;
    out.rotation = t.rotation.z;
    out.flip_x = s.flip_x;
    out.flip_y = s.flip_y;
    out.color = s.color;
    return true;
}

bool make_text(AssetManager& assets, const Text& s, const Transform& t, const Font* default_font, TextDraw& out,
               Vec2& size) {
    if (!s.visible || s.text.empty()) return false;
    const Font* font = s.font.empty() ? default_font : assets.load<Font>(s.font).get();
    if (!font || font_is_loading(*font)) return false;
    out.font = font;
    out.text = s.text;
    out.size = s.size;
    out.position = t.position.xy();
    out.pivot = s.pivot;
    out.rotation = t.rotation.z;
    out.scale = t.scale.xy();
    out.wrap_width = s.wrap_width;
    out.color = s.color;
    out.direction = s.direction;
    out.align = s.align;
    size = measure_font_text(*font, s.text, s.size, s.wrap_width, s.direction, s.align);
    return true;
}

struct ShapeDraw {
    ShapeKind shape;
    Rect rect;                    // before rotation
    float rotation = 0.0f;
    Color color;
    bool filled = true;
};

bool make_shape(const Shape& s, const Transform& t, ShapeDraw& out) {
    if (!s.visible) return false;
    Vec2 size = s.size;
    if (s.shape == ShapeKind::Circle) size.y = size.x;
    const Vec2 signed_size =
        s.shape == ShapeKind::Circle ? Vec2{size.x * t.scale.x, size.x * t.scale.x} : size * t.scale.xy();
    size = absolute(signed_size);
    if (!(size.x > 0.0f && size.y > 0.0f)) return false;
    // Drawn about its centre: turn the vector from the pivot to the centre.
    const Vec2 center = t.position.xy() + turn((Vec2{0.5f, 0.5f} - s.pivot) * signed_size, sin_cos(t.rotation.z));
    out = {
        s.shape, {center.x - size.x * 0.5f, center.y - size.y * 0.5f, size.x, size.y}, t.rotation.z, s.color, s.filled};
    return true;
}

Rect shape_bounds(const ShapeDraw& s) {
    if (s.shape == ShapeKind::Circle) return s.rect;
    return turned_bounds(s.rect.center(), {s.rect.w, s.rect.h}, {0.5f, 0.5f}, s.rotation);
}

// Largest size of a tile, which can be more than a cell. Tiles start at the bottom left corner of their cell.
Vec2 largest_tile(const TilemapData& map) {
    Vec2 out = map.tile_size;
    for (const Tileset& t : map.tilesets) {
        const float side = std::max(t.tile_size.x, t.tile_size.y);      // a diagonal flip swaps width and height
        out = {std::max(out.x, side), std::max(out.y, side)};
    }
    return out;
}

// Everything a layer can cover, in map units.
Rect layer_bounds(const TilemapData& map, const TileLayer& layer) {
    const Vec2 size = map.size(), over = largest_tile(map) - map.tile_size;
    return {layer.offset.x, layer.offset.y - over.y, size.x + over.x, size.y + over.y};
}

struct MapPlace {
    Vec2 position;
    Vec2 scale;
};

MapPlace map_place(const Transform& t) { return {t.position.xy(), absolute(t.scale.xy())}; }

Rect to_world(const MapPlace& place, const Rect& r) {
    return {place.position.x + r.x * place.scale.x, place.position.y + r.y * place.scale.y, r.w * place.scale.x,
            r.h * place.scale.y};
}

void draw_tile_layer(Renderer2D& renderer, const TilemapData& map, const TileLayer& layer, const MapPlace& place,
                     const Rect& visible) {
    if (!(place.scale.x > 0.0f && place.scale.y > 0.0f)) return;
    // Visible cells.
    const Vec2 over = largest_tile(map) - map.tile_size;
    const Vec2 low =
        (Vec2{visible.x, visible.y} - place.position) * Vec2{1.0f / place.scale.x, 1.0f / place.scale.y} - layer.offset;
    const Vec2 high = low + Vec2{visible.w / place.scale.x, visible.h / place.scale.y};
    const auto cell = [](float v, int limit) {
        return static_cast<int>(std::clamp(std::floor(v), -1.0f, static_cast<float>(limit)));
    };
    const int first_column = std::max(0, cell((low.x - over.x) / map.tile_size.x, map.width));
    const int last_column = std::min(map.width - 1, cell(high.x / map.tile_size.x, map.width));
    const int first_row = std::max(0, cell(low.y / map.tile_size.y, map.height));
    const int last_row = std::min(map.height - 1, cell((high.y + over.y) / map.tile_size.y, map.height));

    std::vector<const Texture*> textures;
    for (const Tileset& t : map.tilesets)
        textures.push_back(AssetHandle<Texture>(t.texture_slot).get());

    SpriteDraw draw;
    draw.color.a = static_cast<std::uint8_t>(std::lround(std::clamp(layer.opacity, 0.0f, 1.0f) * 255.0f));
    for (int row = first_row; row <= last_row; ++row) {
        for (int column = first_column; column <= last_column; ++column) {
            const Tile tile = map.tile(layer, column, row);
            if (tile.id == 0) continue;
            const Tileset* set = map.tileset_for(tile.id);
            if (!set) continue;
            draw.texture = textures[static_cast<std::size_t>(set - map.tilesets.data())];
            if (!draw.texture) continue;
            draw.region = set->region(tile.id);
            Vec2 size = set->tile_size;
            if (tile.flip_diagonal) {
                // Swapping x and y is the same as mirroring top to bottom and then turning by 90 degrees.
                draw.rotation = 90.0f;
                draw.flip_x = tile.flip_y;
                draw.flip_y = !tile.flip_x;
                size = {size.y, size.x};
            } else {
                draw.rotation = 0.0f;
                draw.flip_x = tile.flip_x;
                draw.flip_y = tile.flip_y;
            }
            const Vec2 bottom_left{static_cast<float>(column) * map.tile_size.x + layer.offset.x,
                                   static_cast<float>(row + 1) * map.tile_size.y + layer.offset.y};
            const Vec2 center = bottom_left + Vec2{size.x * 0.5f, -size.y * 0.5f};
            draw.position = place.position + center * place.scale;
            const Vec2 scale = tile.flip_diagonal ? Vec2{place.scale.y, place.scale.x} : place.scale;
            draw.size = set->tile_size * scale;
            renderer.draw_sprite(draw);
        }
    }
}

// --- Draw list ---------------------------------------------------------------

enum class Kind : std::uint8_t { Tiles, Shape, Sprite, Text };  // order inside one entity

struct TilesDraw {
    std::shared_ptr<const TilemapData> map;
    const TileLayer* layer = nullptr;
    MapPlace place;
};

struct Item {
    Space space = Space::World;
    int layer = 0;
    float z = 0.0f;
    std::uint32_t entity = 0;
    Kind kind = Kind::Sprite;
    std::uint32_t index = 0;  // into the list of its kind

    auto key() const { return std::tuple(space, layer, z, entity, kind, index); }
};

}  // namespace

// --- Camera ------------------------------------------------------------------

// Both are the component itself for an entity without a parent.
static Transform previous_place(const Registry& registry, Entity e, const Transform& before) {
    return registry.parent(e) ? interpolated_transform(registry, e, 0.0f) : before;
}

static bool is_below(const Registry& registry, Entity e, Entity above) {
    for (Entity up = registry.parent(e); up; up = registry.parent(up)) {
        if (up == above) return true;
    }
    return false;
}

void update_cameras(Registry& registry, Vec2 viewport, float dt) {
    for (const Entity e : registry.view<Camera, Transform>().entities()) {
        const Camera& camera = registry.get<Camera>(e);
        if (camera.follow.empty()) continue;
        const Entity target = find_by_name(registry, camera.follow);
        if (!target || target == e || !registry.has<Transform>(target)) continue;
        if (is_below(registry, target, e)) continue;  // it moves with the camera, which would never arrive
        Transform own = world_transform(registry, e);
        const Vec2 goal = world_transform(registry, target).position.xy();
        if (camera.smoothing > 0.0f) {
            const float part = 1.0f - std::exp(-dt / camera.smoothing);
            const Vec2 p = inside_bounds(camera, lerp(own.position.xy(), goal, part), viewport);
            own.position.x = p.x;
            own.position.y = p.y;
            set_world_transform(registry, e, own);
            continue;
        }
        const Vec2 p = inside_bounds(camera, goal, viewport);
        own.position.x = p.x;
        own.position.y = p.y;
        set_world_transform(registry, e, own);
        // Copy the target's whole movement, so that it does not shake against the view between two steps.
        const PreviousTransform* before = registry.try_get<PreviousTransform>(target);
        PreviousTransform* own_before = registry.try_get<PreviousTransform>(e);
        if (own_before) {
            const Vec2 q =
                before ? inside_bounds(camera, previous_place(registry, target, before->value).position.xy(), viewport)
                       : p;
            const Entity parent = registry.parent(e);
            Transform place = previous_place(registry, e, own_before->value);
            place.position.x = q.x;
            place.position.y = q.y;
            own_before->value = parent ? relative(interpolated_transform(registry, parent, 0.0f), place) : place;
        }
    }
}

CameraView active_camera_view(const Registry& registry, Vec2 viewport, float alpha) {
    CameraView view;
    view.viewport = viewport;
    view.center = viewport * 0.5f;
    Entity best;
    registry.view<Camera, Transform>().each([&](Entity e, const Camera& camera, const Transform&) {
        if (camera.active && camera.zoom > 0.0f && e.index < best.index) best = e;
    });
    if (!best) return view;
    const Camera& camera = registry.get<Camera>(best);
    view.zoom = camera.zoom;
    view.center =
        inside_bounds(camera, interpolated_transform(registry, best, alpha).position.xy(), viewport) + camera.offset;
    return view;
}

// --- Scene -------------------------------------------------------------------

void render_scene(Renderer2D& renderer, AssetManager& assets, const Registry& registry, const CameraView& view,
                  float alpha, const Font* default_font, Vec2 more_screen) {
    MAZE_PROFILE_SCOPE("render_scene");
    std::vector<Item> items;
    std::vector<SpriteDraw> sprites;
    std::vector<ShapeDraw> shapes;
    std::vector<TextDraw> texts;
    std::vector<TilesDraw> tiles;

    const Rect world = view.visible_bounds();
    const Rect screen{0.0f, 0.0f, view.viewport.x, view.viewport.y};
    int culled = 0;
    const auto seen = [&](const Rect& bounds, Space space) {
        const Rect& area = space == Space::World ? world : screen;
        // Not Rect::overlaps: a line of zero width can still be drawn.
        const bool inside = bounds.x <= area.x + area.w && bounds.x + bounds.w >= area.x &&
                            bounds.y <= area.y + area.h && bounds.y + bounds.h >= area.y;
        if (!inside) ++culled;
        return inside;
    };
    // Where the entity is drawn.
    const auto place = [&](Entity e, Space space, Vec2 anchor) {
        Transform t = interpolated_transform(registry, e, alpha);
        if (space == Space::Screen) {
            t.position.x += more_screen.x * anchor.x;
            t.position.y += more_screen.y * anchor.y;
        }
        return t;
    };
    const auto add = [&](Entity e, const Transform& t, Space space, int layer, Kind kind, std::size_t index) {
        const float z = std::isnan(t.position.z) ? 0.0f : t.position.z;  // NaN would break sorting
        items.push_back({space, layer, z, e.index, kind, static_cast<std::uint32_t>(index)});
    };

    registry.view<Tilemap, Transform>().each([&](Entity e, const Tilemap& map, const Transform&) {
        if (!map.visible || map.map.empty()) return;
        const AssetHandle<TilemapData> data = assets.load<TilemapData>(map.map);
        if (!data) return;
        const Transform t = interpolated_transform(registry, e, alpha);
        const MapPlace on_map = map_place(t);
        for (const TileLayer& layer : data->layers) {
            if (!layer.visible || layer.opacity <= 0.0f) continue;
            if (!seen(to_world(on_map, layer_bounds(*data, layer)), Space::World)) continue;
            add(e, t, Space::World, map.layer + layer.layer, Kind::Tiles, tiles.size());
            tiles.push_back({data.share(), &layer, on_map});
        }
    });
    registry.view<Shape, Transform>().each([&](Entity e, const Shape& shape, const Transform&) {
        const Transform t = place(e, shape.space, shape.anchor);
        ShapeDraw draw;
        if (!make_shape(shape, t, draw) || !seen(shape_bounds(draw), shape.space)) return;
        add(e, t, shape.space, shape.layer, Kind::Shape, shapes.size());
        shapes.push_back(draw);
    });
    registry.view<Sprite, Transform>().each([&](Entity e, const Sprite& sprite, const Transform&) {
        const Transform t = place(e, sprite.space, sprite.anchor);
        SpriteDraw draw;
        if (!make_sprite(assets, sprite, t, draw)) return;
        if (!seen(turned_bounds(draw.position, draw.size, draw.pivot, draw.rotation), sprite.space)) return;
        add(e, t, sprite.space, sprite.layer, Kind::Sprite, sprites.size());
        sprites.push_back(draw);
    });
    registry.view<Text, Transform>().each([&](Entity e, const Text& text, const Transform&) {
        const Transform t = place(e, text.space, text.anchor);
        TextDraw draw;
        Vec2 size;
        if (!make_text(assets, text, t, default_font, draw, size)) return;
        if (!seen(turned_bounds(draw.position, size * draw.scale, draw.pivot, draw.rotation), text.space)) return;
        add(e, t, text.space, text.layer, Kind::Text, texts.size());
        texts.push_back(draw);
    });

    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.key() < b.key(); });

    renderer.set_view(view);
    bool in_world = true;
    for (const Item& item : items) {
        if (in_world && item.space == Space::Screen) {
            renderer.set_screen_space();
            in_world = false;
        }
        switch (item.kind) {
        case Kind::Tiles: {
            const TilesDraw& d = tiles[item.index];
            draw_tile_layer(renderer, *d.map, *d.layer, d.place, world);
            break;
        }
        case Kind::Shape: {
            const ShapeDraw& d = shapes[item.index];
            if (d.shape == ShapeKind::Rect) {
                if (d.filled)
                    renderer.fill_rect(d.rect, d.rotation, d.color);
                else
                    renderer.outline_rect(d.rect, d.rotation, d.color);
            } else {
                if (d.filled)
                    renderer.fill_circle(d.rect.center(), d.rect.w * 0.5f, d.color);
                else
                    renderer.outline_circle(d.rect.center(), d.rect.w * 0.5f, d.color);
            }
            break;
        }
        case Kind::Sprite: renderer.draw_sprite(sprites[item.index]); break;
        case Kind::Text: renderer.draw_text(texts[item.index]); break;
        }
    }
    renderer.set_view(view);
    renderer.stats().culled += culled;
}

Rect entity_bounds(AssetManager& assets, const Registry& registry, Entity e, const Font* default_font) {
    if (!registry.has<Transform>(e)) return {};
    const Transform t = world_transform(registry, e);
    Rect out;
    const auto include = [&](const Rect& r) {
        if (r.empty()) return;
        if (out.empty()) {
            out = r;
            return;
        }
        const Vec2 points[4] = {{out.x, out.y}, {out.x + out.w, out.y + out.h}, {r.x, r.y}, {r.x + r.w, r.y + r.h}};
        out = bounds_of(points, 4);
    };
    if (const Sprite* s = registry.try_get<Sprite>(e)) {
        SpriteDraw d;
        if (make_sprite(assets, *s, t, d)) include(turned_bounds(d.position, d.size, d.pivot, d.rotation));
    }
    if (const Shape* s = registry.try_get<Shape>(e)) {
        ShapeDraw d;
        if (make_shape(*s, t, d)) include(shape_bounds(d));
    }
    if (const Text* s = registry.try_get<Text>(e)) {
        TextDraw d;
        Vec2 size;
        if (make_text(assets, *s, t, default_font, d, size))
            include(turned_bounds(d.position, size * d.scale, d.pivot, d.rotation));
    }
    if (const Tilemap* s = registry.try_get<Tilemap>(e); s && s->visible && !s->map.empty()) {
        if (const AssetHandle<TilemapData> map = assets.load<TilemapData>(s->map)) {
            const Vec2 size = map->size();
            include(to_world(map_place(t), {0.0f, 0.0f, size.x, size.y}));
        }
    }
    return out;
}

}  // namespace maze

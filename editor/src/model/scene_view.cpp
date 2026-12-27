#include "model/scene_view.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/physics2d/components.hpp"
#include "maze/render2d/components.hpp"
#include "maze/render2d/scene_renderer.hpp"
#include "maze/render2d/tilemap.hpp"

namespace maze::editor {

float snap(float value, float grid) { return grid > 0.0f ? std::round(value / grid) * grid : value; }
Vec2 snap(Vec2 value, float grid) { return {snap(value.x, grid), snap(value.y, grid)}; }

void ViewCamera::pan(Vec2 panel_delta) { view_.center -= panel_delta / view_.zoom; }

void ViewCamera::zoom_at(Vec2 panel, float factor) {
    const Vec2 before = to_world(panel);
    set_zoom(view_.zoom * factor);
    view_.center += before - to_world(panel);
}

void ViewCamera::set_zoom(float zoom) { view_.zoom = std::clamp(zoom, kMinZoom, kMaxZoom); }

void ViewCamera::frame(const Rect& world) {
    view_.center = world.center();
    if (world.empty() || view_.viewport.x <= 0.0f || view_.viewport.y <= 0.0f) return;
    const float fit = std::min(view_.viewport.x / world.w, view_.viewport.y / world.h) * 0.9f;
    set_zoom(std::min(fit, std::max(4.0f, view_.zoom)));  // do not fill the view with one small sprite
}

float visible_grid_step(float grid, float zoom, float min_pixels) {
    if (grid <= 0.0f || zoom <= 0.0f) return 0.0f;
    float step = grid;
    while (step * zoom < min_pixels)
        step *= 2.0f;
    return step;
}

namespace {

struct DrawKey {
    bool drawn = false;
    Space space = Space::World;
    int layer = 0;
};

// What the entity draws on top.
DrawKey draw_key(const Registry& registry, Entity e) {
    DrawKey key;
    const auto add = [&](const auto* component) {
        if (!component || !component->visible) return;
        if (!key.drawn || std::tie(component->space, component->layer) > std::tie(key.space, key.layer))
            key = {true, component->space, component->layer};
    };
    add(registry.try_get<Sprite>(e));
    add(registry.try_get<Shape>(e));
    add(registry.try_get<Text>(e));
    return key;
}

}  // namespace

bool in_screen_space(const Registry& registry, Entity e) {
    const DrawKey key = draw_key(registry, e);
    return key.drawn && key.space == Space::Screen;
}

float marker_size(const Registry& registry, Entity e, const ViewCamera& camera) {
    return in_screen_space(registry, e) ? 18.0f : 18.0f / camera.view().zoom;
}

Rect pick_bounds(AssetManager& assets, const Registry& registry, Entity e, float marker, const Font* default_font) {
    const Transform* transform = registry.try_get<Transform>(e);
    if (!transform) return {};
    if (const Rect drawn = entity_bounds(assets, registry, e, default_font); !drawn.empty()) return drawn;
    const std::vector<Vec2> outline = collider_outline(registry, e);
    if (!outline.empty()) {
        Vec2 low = outline.front(), high = outline.front();
        for (const Vec2 p : outline) {
            low = {std::min(low.x, p.x), std::min(low.y, p.y)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y)};
        }
        if (high.x > low.x && high.y > low.y) return {low.x, low.y, high.x - low.x, high.y - low.y};
    }
    const Vec2 place = world_transform(registry, e).position.xy();
    return {place.x - marker / 2.0f, place.y - marker / 2.0f, marker, marker};
}

Entity pick(AssetManager& assets, const Registry& registry, const ViewCamera& camera, Vec2 panel,
            const Font* default_font) {
    const Vec2 world = camera.to_world(panel);
    using Order = std::tuple<bool, bool, int, float, std::uint32_t>;  // same order as drawing, tilemaps lowest
    Entity best;
    Order best_order{};
    for (const Entity e : registry.view<Transform>().entities()) {
        const DrawKey key = draw_key(registry, e);
        const bool screen = key.drawn && key.space == Space::Screen;
        if (!pick_bounds(assets, registry, e, marker_size(registry, e, camera), default_font)
                 .contains(screen ? panel : world))
            continue;
        const bool map_only = !key.drawn && registry.has<Tilemap>(e);
        const Order order{!map_only, screen, key.layer, world_transform(registry, e).position.z, e.index};
        if (best && order <= best_order) continue;
        best = e;
        best_order = order;
    }
    return best;
}

std::vector<Entity> pick_rect(AssetManager& assets, const Registry& registry, const ViewCamera& camera, Vec2 from,
                              Vec2 to, const Font* default_font) {
    const auto rect = [](Vec2 a, Vec2 b) {
        return Rect{std::min(a.x, b.x), std::min(a.y, b.y), std::abs(a.x - b.x), std::abs(a.y - b.y)};
    };
    const Rect panel = rect(from, to), world = rect(camera.to_world(from), camera.to_world(to));
    std::vector<Entity> found;
    for (const Entity e : registry.view<Transform>().entities()) {
        const Rect& area = in_screen_space(registry, e) ? panel : world;
        const Rect bounds = pick_bounds(assets, registry, e, 1.0f, default_font);
        if (!area.overlaps(bounds)) continue;
        const bool inside =
            area.contains({bounds.x, bounds.y}) && area.contains({bounds.x + bounds.w, bounds.y + bounds.h});
        if (registry.has<Tilemap>(e) && !inside) continue;
        found.push_back(e);
    }
    return found;
}

std::vector<Vec2> collider_outline(const Registry& registry, Entity e) {
    const Collider* collider = registry.try_get<Collider>(e);
    if (!registry.has<Transform>(e) || !collider) return {};
    const Transform transform = world_transform(registry, e);
    const Vec2 scale{transform.scale.x, transform.scale.y};
    const Vec2 size{std::abs(collider->size.x * scale.x), std::abs(collider->size.y * scale.y)};
    const Vec2 half = size * 0.5f;
    std::vector<Vec2> points;
    const auto arc = [&](Vec2 center, float radius, float start, float degrees) {
        constexpr int kSteps = 12;
        for (int i = 0; i <= kSteps; ++i)
            points.push_back(center + rotate({radius, 0.0f}, start + degrees * static_cast<float>(i) / kSteps));
    };
    switch (collider->shape) {
    case ColliderShape::Box:
        points = {{-half.x, -half.y}, {half.x, -half.y}, {half.x, half.y}, {-half.x, half.y}};
        break;
    case ColliderShape::Circle:
        arc({}, half.x, 0.0f, 180.0f);
        arc({}, half.x, 180.0f, 180.0f);
        break;
    case ColliderShape::Capsule: {
        const float radius = std::min(half.x, half.y), straight = half.y - radius;
        arc({0.0f, straight}, radius, 0.0f, 180.0f);
        arc({0.0f, -straight}, radius, 180.0f, 180.0f);
        break;
    }
    }
    for (Vec2& p : points)
        p = rotate(p + collider->offset * scale, transform.rotation.z) + transform.position.xy();
    return points;
}

std::vector<Rect> solid_tiles(AssetManager& assets, const Registry& registry, Entity e, const Rect& area) {
    const Tilemap* tilemap = registry.try_get<Tilemap>(e);
    if (!registry.has<Transform>(e) || !tilemap || !tilemap->collision || tilemap->map.empty()) return {};
    const AssetHandle<TilemapData> map = assets.load<TilemapData>(tilemap->map);
    if (!map) return {};
    const Transform place = world_transform(registry, e);
    const Vec2 tile = map->tile_size * Vec2{place.scale.x, place.scale.y};
    if (tile.x <= 0.0f || tile.y <= 0.0f) return {};
    const Vec2 origin = place.position.xy();
    const auto range = [](float from, float to, float size, int count) {
        return std::pair{std::clamp(static_cast<int>(std::floor(from / size)), 0, count),
                         std::clamp(static_cast<int>(std::ceil(to / size)), 0, count)};
    };
    const auto [left, right] = range(area.x - origin.x, area.x + area.w - origin.x, tile.x, map->width);
    const auto [top, bottom] = range(area.y - origin.y, area.y + area.h - origin.y, tile.y, map->height);
    std::vector<Rect> runs;
    for (int row = top; row < bottom; ++row) {
        for (int column = left; column < right; ++column) {
            if (!map->solid(column, row)) continue;
            const int start = column;
            while (column + 1 < right && map->solid(column + 1, row))
                ++column;
            runs.push_back({origin.x + static_cast<float>(start) * tile.x, origin.y + static_cast<float>(row) * tile.y,
                            static_cast<float>(column - start + 1) * tile.x, tile.y});
        }
    }
    return runs;
}

}  // namespace maze::editor

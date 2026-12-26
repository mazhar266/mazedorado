// maze, maze.scene, maze.camera, maze.physics and maze.tilemap.
#include <algorithm>
#include <cmath>

#include "api_entity.hpp"
#include "convert.hpp"
#include "maze/ecs/components.hpp"
#include "maze/physics2d/physics_world.hpp"
#include "maze/render2d/components.hpp"
#include "maze/render2d/tilemap.hpp"
#include "maze/scene/scene_manager.hpp"

namespace maze::script {
namespace {

// --- maze ---

int find(Args& a) {
    const std::string_view name = a.text(1, "name");
    Entity best;
    a.host.registry().view<Name>().each([&](Entity e, const Name& n) {
        if (n.value == name && (!best || e.index < best.index) && a.host.findable(e)) best = e;
    });
    return best ? a.push(best) : a.nil();
}

int find_all(Args& a) {
    std::vector<Entity> found = find_by_tag(a.host.registry(), a.text(1, "tag"));
    std::erase_if(found, [&](Entity e) { return !a.host.findable(e); });
    return a.push(found);
}

int quit(Args& a) {
    a.host.services.state.quit = true;
    return a.none();
}

// --- maze.scene ---

int load(Args& a) {
    a.host.services.scenes.request(a.asset(1, "scene", "scene"));
    return a.none();
}
int loading(Args& a) { return a.push(a.host.services.scenes.loading()); }
int current(Args& a) { return a.push(a.host.services.scenes.current().str()); }
int set_paused(Args& a) {
    a.host.services.state.paused = a.boolean(1, "paused");
    return a.none();
}
int paused(Args& a) { return a.push(a.host.services.state.paused); }

// --- maze.camera ---

// In 3D scenes maze.camera is about the Camera3D.

int to_world(Args& a) {
    a.need_2d("use maze.camera.to_ray");
    return a.push(a.host.services.state.view.screen_to_world(a.vec2(1, "x", "y")));
}
int to_screen(Args& a) {
    if (a.host.in_3d()) {
        const Vec3 world = a.vec3(1, "x", "y", "z");
        const std::optional<View3D>& view = a.host.services.state.view_3d;
        const std::optional<Vec2> screen = view ? view->world_to_screen(world) : std::nullopt;
        return screen ? a.push(*screen) : a.nil();
    }
    return a.push(a.host.services.state.view.world_to_screen(a.vec2(1, "x", "y")));
}
int to_ray(Args& a) {
    a.need_3d();
    const Vec2 screen = a.vec2(1, "x", "y");
    const std::optional<View3D>& view = a.host.services.state.view_3d;
    if (!view) return a.nil();
    const Ray ray = view->screen_to_ray(screen);
    a.push(ray.origin);
    a.push(ray.direction);
    return 6;
}
int bounds(Args& a) {
    a.need_2d("the screen has the size of maze.camera.screen_size");
    const Rect r = a.host.services.state.view.visible_bounds();
    a.push(Vec2{r.x, r.y});
    a.push(Vec2{r.w, r.h});
    return 4;
}
int screen_size(Args& a) { return a.push(a.host.services.renderer.virtual_size()); }

// --- maze.physics ---

QueryFilter filter(const Args& a, int index) {
    const Options options(a, index, "filter", {"layers", "ignore", "sensors"});
    QueryFilter result;
    result.layers = options.text_list("layers");
    result.ignore = options.entity("ignore");
    result.sensors = options.boolean("sensors", false);
    return result;
}

int raycast(Args& a) {
    if (a.host.in_3d()) return raycast_3d(a);
    const Vec2 from = a.vec2(1, "x1", "y1");
    const Vec2 to = a.vec2(3, "x2", "y2");
    const QueryFilter query = filter(a, 5);
    const float total = length(to - from);
    if (total <= 0.0f) return a.nil();
    const Vec2 direction = (to - from) / total;

    // Entities destroyed in this step are still in the physics world: look behind them.
    constexpr float kStep = 0.05f;
    Vec2 start = from;
    while (true) {
        a.host.check_time();
        const std::optional<RayHit> hit = a.host.services.physics.raycast(start, to, query);
        if (!hit) return a.nil();
        const float distance = length(hit->point - from);
        if (a.host.findable(hit->entity)) {
            lua_createtable(a.L, 0, 6);
            a.push(hit->entity);
            lua_setfield(a.L, -2, "entity");
            for (const auto& [key, value] :
                 {std::pair{"x", hit->point.x}, std::pair{"y", hit->point.y}, std::pair{"normal_x", hit->normal.x},
                  std::pair{"normal_y", hit->normal.y}, std::pair{"distance", distance}}) {
                a.push(value);
                lua_setfield(a.L, -2, key);
            }
            return 1;
        }
        const float next = std::max(distance, dot(start - from, direction)) + kStep;
        if (next >= total) return a.nil();
        start = from + direction * next;
    }
}

int push_found(Args& a, std::vector<Entity> found) {
    std::erase_if(found, [&](Entity e) { return !a.host.findable(e); });
    std::sort(found.begin(), found.end(), [](Entity l, Entity r) { return l.index < r.index; });
    return a.push(found);
}

int overlap_box(Args& a) {
    if (a.host.in_3d()) return overlap_box_3d(a);
    const Vec2 center = a.vec2(1, "x", "y");
    const Vec2 size = a.vec2(3, "width", "height");
    if (size.x < 0.0f || size.y < 0.0f) a.fail("width and height must not be negative");
    return push_found(a, a.host.services.physics.overlap_box(center, size, filter(a, 5)));
}

int overlap_circle(Args& a) {
    a.need_2d("use maze.physics.overlap_sphere");
    const Vec2 center = a.vec2(1, "x", "y");
    const float radius = a.number(3, "radius");
    if (radius < 0.0f) a.fail("radius must not be negative");
    return push_found(a, a.host.services.physics.overlap_circle(center, radius, filter(a, 4)));
}

int sphere_cast(Args& a) {
    a.need_3d();
    return sphere_cast_3d(a);
}
int overlap_sphere(Args& a) {
    a.need_3d();
    return overlap_sphere_3d(a);
}

int set_gravity(Args& a) {
    if (a.host.in_3d()) return set_gravity_3d(a);
    // In a 3D project, for example in the startup script, three numbers are not meant for the 2D world.
    if (a.host.project_3d() && !a.absent(3)) a.fail("no 3D scene is running, and 2D gravity has only x and y");
    a.host.services.physics.set_gravity(a.vec2(1, "x", "y"));
    return a.none();
}
int gravity(Args& a) {
    if (a.host.in_3d()) return gravity_3d(a);
    return a.push(a.host.services.physics.gravity());
}

// --- maze.tilemap ---

struct Map {
    std::shared_ptr<const TilemapData> data;
    Vec2 origin;
    Vec2 scale{1.0f, 1.0f};

    // Tile at a world position.
    std::pair<int, int> cell(Vec2 world, Vec2 layer_offset) const {
        if (scale.x == 0.0f || scale.y == 0.0f) return {-1, -1};
        const double x =
            std::floor((static_cast<double>(world.x - origin.x) / scale.x - layer_offset.x) / data->tile_size.x);
        const double y =
            std::floor((static_cast<double>(world.y - origin.y) / scale.y - layer_offset.y) / data->tile_size.y);
        if (x < 0.0 || y < 0.0 || x >= data->width || y >= data->height) return {-1, -1};
        return {static_cast<int>(x), static_cast<int>(y)};
    }
};

Map map_of(const Args& a, int index) {
    const Entity e = a.entity(index, "entity");
    const Registry& registry = a.host.registry();
    const Tilemap* component = registry.try_get<Tilemap>(e);
    if (component == nullptr) a.fail("entity \"" + a.host.label(e) + "\" has no Tilemap");
    Map map;
    if (!component->map.empty()) {
        const AssetId id = component->map;
        map.data = a.host.uncounted([&] { return a.host.services.assets.load_now<TilemapData>(id); }).share();
    }
    if (map.data == nullptr) a.fail("the map \"" + component->map.str() + "\" could not be loaded");
    if (const Transform* t = registry.try_get<Transform>(e)) {
        map.origin = t->position.xy();
        map.scale = {std::abs(t->scale.x), std::abs(t->scale.y)};   // maps are never mirrored
    }
    return map;
}

int size(Args& a) {
    const Map map = map_of(a, 1);
    return a.push(map.data->size() * map.scale);
}

int objects(Args& a) {
    const Map map = map_of(a, 1);
    const ObjectLayer* layer = map.data->find_objects(a.text(2, "layer"));
    lua_newtable(a.L);
    if (layer == nullptr) return 1;
    lua_Integer i = 0;
    for (const MapObject& object : layer->objects) {
        const Vec2 position = map.origin + object.position * map.scale;
        const Vec2 extent = object.size * map.scale;
        const Json item = {{"id", object.id},
                           {"name", object.name},
                           {"type", object.type},
                           {"x", position.x},
                           {"y", position.y},
                           {"width", extent.x},
                           {"height", extent.y},
                           {"rotation", object.rotation},
                           {"properties", object.properties}};
        push_json(a.L, item);
        lua_rawseti(a.L, -2, ++i);
    }
    return 1;
}

int tile(Args& a) {
    const Map map = map_of(a, 1);
    const std::string_view name = a.text(2, "layer");
    const Vec2 position = a.vec2(3, "x", "y");
    const TileLayer* layer = map.data->find_layer(name);
    if (layer == nullptr) return a.push(std::int64_t{0});
    const auto [column, row] = map.cell(position, layer->offset);
    return a.push(static_cast<std::int64_t>(map.data->tile(*layer, column, row).id));
}

int solid(Args& a) {
    const Map map = map_of(a, 1);
    const auto [column, row] = map.cell(a.vec2(2, "x", "y"), {});
    return a.push(map.data->solid(column, row));
}

constexpr Binding kMaze[] = {
    {"maze.spawn", spawn},       {"maze.create", create}, {"maze.find", find},
    {"maze.find_all", find_all}, {"maze.quit", quit},
};
constexpr Binding kScene[] = {
    {"maze.scene.load", load},       {"maze.scene.loading", loading},
    {"maze.scene.current", current}, {"maze.scene.set_paused", set_paused},
    {"maze.scene.paused", paused},
};
constexpr Binding kCamera[] = {
    {"maze.camera.to_world", to_world}, {"maze.camera.to_screen", to_screen},     {"maze.camera.to_ray", to_ray},
    {"maze.camera.bounds", bounds},     {"maze.camera.screen_size", screen_size},
};
constexpr Binding kPhysics[] = {
    {"maze.physics.raycast", raycast},
    {"maze.physics.overlap_box", overlap_box},
    {"maze.physics.overlap_circle", overlap_circle},
    {"maze.physics.sphere_cast", sphere_cast},
    {"maze.physics.overlap_sphere", overlap_sphere},
    {"maze.physics.set_gravity", set_gravity},
    {"maze.physics.gravity", gravity},
};
constexpr Binding kTilemap[] = {
    {"maze.tilemap.size", size},
    {"maze.tilemap.objects", objects},
    {"maze.tilemap.tile", tile},
    {"maze.tilemap.solid", solid},
};

}  // namespace

void add_world_api(sol::state&, sol::table& maze) {
    add_bindings(maze, kMaze);
    maze.create_named("state");
    const auto add = [&](const char* name, std::span<const Binding> bindings) {
        sol::table table = maze.create_named(name);
        add_bindings(table, bindings);
    };
    add("scene", kScene);
    add("camera", kCamera);
    add("physics", kPhysics);
    add("tilemap", kTilemap);
}

}  // namespace maze::script

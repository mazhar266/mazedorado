#include "maze/render2d/components.hpp"
#include "model/scene_view.hpp"
#include "test_support.hpp"

using namespace maze;
using namespace maze::editor;

namespace {

struct Scene {
    JobSystem jobs{1};
    EventBus events;
    AssetManager assets{jobs, events};
    Registry registry;
    ViewCamera camera;

    Scene() {
        camera.set_viewport({200.0f, 100.0f});
        camera.look_at({0.0f, 0.0f});
    }
    Entity box(Vec2 position, float size, int layer = 0, Space space = Space::World) {
        const Entity e = registry.create();
        registry.add<Transform>(e, {{position.x, position.y, 0.0f}, {}, {1.0f, 1.0f, 1.0f}});
        Shape shape;
        shape.size = {size, size};
        shape.layer = layer;
        shape.space = space;
        registry.add<Shape>(e, shape);
        return e;
    }
};

}  // namespace

TEST_CASE("snapping") {
    CHECK(snap(23.0f, 16.0f) == 16.0f);
    CHECK(snap(24.5f, 16.0f) == 32.0f);
    CHECK(snap(-23.0f, 16.0f) == -16.0f);
    CHECK(snap(23.0f, 0.0f) == 23.0f);
}

TEST_CASE("zooming keeps the place under the mouse") {
    ViewCamera camera;
    camera.set_viewport({200.0f, 100.0f});
    camera.look_at({50.0f, 50.0f});
    const Vec2 before = camera.to_world({180.0f, 10.0f});
    camera.zoom_at({180.0f, 10.0f}, 3.0f);
    const Vec2 after = camera.to_world({180.0f, 10.0f});
    CHECK(camera.view().zoom == doctest::Approx(3.0f));
    CHECK(after.x == doctest::Approx(before.x));
    CHECK(after.y == doctest::Approx(before.y));
    camera.zoom_at({}, 1000.0f);
    CHECK(camera.view().zoom == ViewCamera::kMaxZoom);

    camera.set_zoom(2.0f);
    const Vec2 center = camera.view().center;
    camera.pan({10.0f, 0.0f});
    CHECK(camera.view().center.x == doctest::Approx(center.x - 5.0f));
}

TEST_CASE("grid lines are never too close") {
    CHECK(visible_grid_step(16.0f, 1.0f) == 16.0f);
    CHECK(visible_grid_step(16.0f, 0.1f) == 128.0f);
    CHECK(visible_grid_step(0.0f, 1.0f) == 0.0f);
}

TEST_CASE("picking takes what is drawn on top") {
    Scene s;
    const Entity low = s.box({0.0f, 0.0f}, 40.0f, 1);
    const Entity high = s.box({10.0f, 0.0f}, 40.0f, 2);
    const Entity same_layer = s.box({10.0f, 0.0f}, 10.0f, 2);
    CHECK(pick(s.assets, s.registry, s.camera, s.camera.to_panel({10.0f, 0.0f})) == same_layer);
    CHECK(pick(s.assets, s.registry, s.camera, s.camera.to_panel({25.0f, 0.0f})) == high);
    CHECK(pick(s.assets, s.registry, s.camera, s.camera.to_panel({-15.0f, 0.0f})) == low);
    CHECK(pick(s.assets, s.registry, s.camera, s.camera.to_panel({80.0f, 40.0f})) == kNullEntity);
}

TEST_CASE("things in screen space are picked at their place in the view") {
    Scene s;
    s.camera.look_at({5000.0f, 0.0f});
    const Entity label = s.box({20.0f, 20.0f}, 20.0f, 0, Space::Screen);
    CHECK(pick(s.assets, s.registry, s.camera, {20.0f, 20.0f}) == label);
    CHECK(pick_rect(s.assets, s.registry, s.camera, {0.0f, 0.0f}, {50.0f, 50.0f}) == std::vector<Entity>{label});
}

TEST_CASE("an entity without a picture can be picked at its marker") {
    Scene s;
    const Entity e = s.registry.create();
    s.registry.add<Transform>(e, {{30.0f, 0.0f, 0.0f}, {}, {1.0f, 1.0f, 1.0f}});
    CHECK(pick(s.assets, s.registry, s.camera, s.camera.to_panel({33.0f, 3.0f})) == e);
    CHECK(pick_rect(s.assets, s.registry, s.camera, {0.0f, 0.0f}, {200.0f, 100.0f}).size() == 1);
}

TEST_CASE("collider outlines follow scale, offset and rotation") {
    Scene s;
    const Entity e = s.registry.create();
    s.registry.add<Transform>(e, {{100.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 90.0f}, {2.0f, 1.0f, 1.0f}});
    Collider collider;
    collider.size = {10.0f, 10.0f};
    collider.offset = {5.0f, 0.0f};
    s.registry.add<Collider>(e, collider);
    const std::vector<Vec2> box = collider_outline(s.registry, e);
    REQUIRE(box.size() == 4);
    // Top left (-10, -5) + offset (10, 0), rotated by 90 degrees clockwise.
    CHECK(box[0].x == doctest::Approx(105.0f));
    CHECK(box[0].y == doctest::Approx(0.0f).epsilon(0.001));

    collider.shape = ColliderShape::Circle;
    collider.offset = {};
    s.registry.add<Collider>(e, collider);
    for (const Vec2 p : collider_outline(s.registry, e))
        CHECK(length(p - Vec2{100.0f, 0.0f}) == doctest::Approx(10.0f));
}

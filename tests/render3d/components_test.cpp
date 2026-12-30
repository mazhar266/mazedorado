#include "maze/render3d/components.hpp"

#include <doctest/doctest.h>

#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/render3d/camera.hpp"

using namespace maze;

namespace {
struct Fixture {
    ComponentRegistry components;
    Registry registry;
    Entity e = registry.create();
    Fixture() { register_render3d_components(components); }
    std::string set(const char* name, const char* fields) {
        const ComponentInfo* info = components.find(name);
        REQUIRE(info);
        return components.apply(registry, e, *info, Json::parse(fields)).error();
    }
};
}  // namespace

TEST_CASE_FIXTURE(Fixture, "all components are for 3D scenes, and keep their values as JSON") {
    CHECK(components.all().size() == 13);
    for (const ComponentInfo* info : components.all()) {
        CAPTURE(info->name);
        CHECK(info->only_in == Dimension::Three);
        CHECK(info->since == 2);
        info->add_default(registry, e);
        const Json saved = components.save(registry, e, *info);
        CHECK(components.apply(registry, e, *info, saved).ok());  // every default is allowed
        CHECK(components.save(registry, e, *info) == saved);
    }
    CHECK(set("MeshRenderer", R"({"model": "models/tree", "materials": ["materials/bark", ""]})").empty());
    const Json saved = components.save(registry, e, *components.find("MeshRenderer"));
    CHECK(saved["materials"] == Json::parse(R"(["materials/bark", ""])"));
    CHECK(saved["shape"] == "model");
}

TEST_CASE_FIXTURE(Fixture, "limits") {
    CHECK(set("Camera3D", R"({"fov": 0})").starts_with("Camera3D.fov: must be at least 1"));
    CHECK(set("Camera3D", R"({"near": 0})").starts_with("Camera3D.near: must be at least"));
    CHECK(set("PointLight", R"({"intensity": -1})").starts_with("PointLight.intensity: must be at least 0"));
    CHECK(set("SpotLight", R"({"outer_angle": 90})").starts_with("SpotLight.outer_angle: must be at most 89"));
    CHECK(set("Environment", R"({"sky": "blue"})").starts_with("Environment.sky: \"blue\" is not one of \"color\""));
}

TEST_CASE_FIXTURE(Fixture, "the view of the active camera") {
    CHECK_FALSE(active_camera_view_3d(registry, {200, 100}, 1));
    const Entity body = e, head = registry.create(), spare = registry.create();
    registry.add(body, Transform{{10, 0, 0}, {0, 90, 0}, {1, 1, 1}});
    registry.add(head, Transform{{0, 2, 0}, {}, {1, 1, 1}});
    registry.add(spare, Transform{});
    registry.add(head, Camera3D{});
    registry.add(spare, Camera3D{});
    REQUIRE(registry.set_parent(head, body).ok());

    std::optional<View3D> view = active_camera_view_3d(registry, {200, 100}, 1);
    REQUIRE(view);
    CHECK(view->position == Vec3{10, 2, 0});
    std::optional<Vec2> seen = view->world_to_screen({0, 2, 0});  // it looks along -x
    REQUIRE(seen);
    CHECK(seen->x == doctest::Approx(100));
    CHECK(seen->y == doctest::Approx(50));

    registry.get<Camera3D>(head).projection = Projection::Orthographic;
    seen = active_camera_view_3d(registry, {200, 100}, 1)->world_to_screen({0, 7, 0});
    REQUIRE(seen);
    CHECK(seen->y == doctest::Approx(0));  // 5 metres above the middle is the upper edge
    registry.get<Camera3D>(head).active = false;
    CHECK(active_camera_view_3d(registry, {200, 100}, 1)->position == Vec3{});
    CHECK_FALSE(active_camera_view_3d(registry, {0, 0}, 1));
}

TEST_CASE_FIXTURE(Fixture, "a camera shows at least the planned screen in every window") {
    registry.add(e, Transform{});
    registry.add(e, Camera3D{});
    const Vec2 least{160, 90};
    for (const Projection projection : {Projection::Perspective, Projection::Orthographic}) {
        registry.get<Camera3D>(e).projection = projection;
        const View3D plan = *active_camera_view_3d(registry, least, 1);
        for (const Vec2 size : {least, Vec2{210, 90}, Vec2{160, 120}, Vec2{160, 640}}) {
            CAPTURE(size.y);
            const View3D view = *active_camera_view_3d(registry, size, 1, least);
            CHECK(view.viewport == size);
            for (const Vec3 point : {Vec3{0, 0, -10}, Vec3{2, 1, -10}, Vec3{-3, -2, -8}}) {
                const std::optional<Vec2> a = plan.world_to_screen(point), b = view.world_to_screen(point);
                REQUIRE(a);
                REQUIRE(b);
                // The same place, counted from the middle of the screen.
                CHECK(b->x - size.x / 2 == doctest::Approx(a->x - least.x / 2).epsilon(0.001));
                CHECK(b->y - size.y / 2 == doctest::Approx(a->y - least.y / 2).epsilon(0.001));
            }
        }
        CHECK(active_camera_view_3d(registry, {1, 5000}, 1, least)->world_to_screen({0, 0, -5}));
    }
}

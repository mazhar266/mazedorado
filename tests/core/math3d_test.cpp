#include "maze/core/math3d.hpp"

#include <doctest/doctest.h>

#include <vector>

using namespace maze;

namespace {

bool near(float a, float b, float tolerance = 1e-5f) { return std::abs(a - b) <= tolerance; }
bool near(Vec3 a, Vec3 b, float tolerance = 1e-5f) {
    return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance);
}
bool near(const Mat4& a, const Mat4& b, float tolerance = 1e-5f) {
    for (std::size_t i = 0; i < 16; ++i)
        if (!near(a.m[i], b.m[i], tolerance)) return false;
    return true;
}
bool same_rotation(Quat a, Quat b, float tolerance = 1e-5f) { return std::abs(dot(a, b)) >= 1.0f - tolerance; }

const Vec3 kX{1, 0, 0}, kY{0, 1, 0}, kZ{0, 0, 1};

}  // namespace

TEST_CASE("vectors") {
    CHECK(cross(kX, kY) == kZ);  // right-handed
    CHECK(dot(Vec3{1, 2, 3}, Vec3{4, 5, 6}) == 32);
    CHECK(length(Vec3{2, 3, 6}) == 7);
    CHECK(near(normalize(Vec3{0, 3, 4}), {0, 0.6f, 0.8f}));
    CHECK(normalize(Vec3{}, kY) == kY);
    CHECK(near(normalize(Vec3{1e30f, 0, 0}), kX));
    CHECK(near(normalize(Vec3{0, 1e-25f, 0}), kY));
}

TEST_CASE("turning by the right-hand rule") {
    CHECK(near(rotate(Quat::from_axis_angle(kX, 90), kY), kZ));
    CHECK(near(rotate(Quat::from_axis_angle(kY, 90), kZ), kX));
    CHECK(near(rotate(Quat::from_axis_angle(kZ, 90), kX), kY));
    // Yaw to the left, pitch up: what a camera that looks along -z does.
    CHECK(near(rotate(Quat::from_euler({0, 90, 0}), {0, 0, -1}), {-1, 0, 0}));
    CHECK(near(rotate(Quat::from_euler({90, 0, 0}), {0, 0, -1}), {0, 1, 0}));
    // The product turns by the right one first.
    const Quat q = Quat::from_axis_angle(kY, 90) * Quat::from_axis_angle(kX, 90);
    CHECK(near(rotate(q, kY), kX));
    CHECK(near(rotate(conjugate(q), kX), kY));
}

TEST_CASE("three angles mean Ry * Rx * Rz") {
    const Vec3 angles{20, -130, 75};
    const Mat4 expected = Mat4::rotation(Quat::from_axis_angle(kY, angles.y)) *
                          Mat4::rotation(Quat::from_axis_angle(kX, angles.x)) *
                          Mat4::rotation(Quat::from_axis_angle(kZ, angles.z));
    CHECK(near(Mat4::rotation(Quat::from_euler(angles)), expected));
    // First roll: x becomes y. Then pitch: y becomes z. Then yaw: z becomes x.
    CHECK(near(rotate(Quat::from_euler({90, 90, 90}), kX), kX));
    CHECK(near(rotate(Quat::from_euler({90, 0, 90}), kX), kZ));
}

TEST_CASE("angles from a rotation") {
    for (float x : {-89.0f, -45.0f, 0.0f, 30.0f, 89.9f})
        for (float y : {-179.0f, -90.0f, 0.0f, 10.0f, 135.0f})
            for (float z : {-120.0f, 0.0f, 45.0f, 179.0f}) {
                CAPTURE(x);
                CAPTURE(y);
                CAPTURE(z);
                const Vec3 angles = Quat::from_euler({x, y, z}).to_euler();
                CHECK(near(angles, {x, y, z}, x > 89 ? 0.1f : 0.001f));
            }
    // Outside of the range: other numbers, the same rotation.
    const Quat q = Quat::from_euler({120, 400, -200});
    CHECK(same_rotation(Quat::from_euler(q.to_euler()), q));
    CHECK(Quat{}.to_euler() == Vec3{});
    CHECK(Quat{0, 0, 0, 0}.to_euler() == Vec3{});
}

TEST_CASE("gimbal lock keeps the rotation") {
    for (float x : {90.0f, -90.0f}) {
        const Quat q = Quat::from_euler({x, 50, 20});
        const Vec3 angles = q.to_euler();
        CHECK(near(angles.x, x, 0.05f));
        CHECK(same_rotation(Quat::from_euler(angles), q, 1e-6f));
    }
    CHECK(near(Quat::from_euler({90, 30, 0}).to_euler(), {90, 30, 0}, 0.05f));
    // Close to it, where the angles alone would be imprecise.
    for (float off : {1e-4f, 1e-3f, 1e-2f, 0.1f}) {
        const Quat q = Quat::from_euler({90 - off, 50, 20});
        const Quat again = Quat::from_euler(q.to_euler());
        for (Vec3 axis : {kX, kY, kZ})
            CHECK(near(rotate(q, axis), rotate(again, axis), 1e-4f));
    }
}

TEST_CASE("slerp") {
    const Quat a = Quat::from_axis_angle(kY, 10), b = Quat::from_axis_angle(kY, 100);
    CHECK(same_rotation(slerp(a, b, 0), a));
    CHECK(same_rotation(slerp(a, b, 1), b));
    CHECK(near(slerp(a, b, 1.0f / 3).to_euler().y, 40, 0.001f));
    // The short way, also through the change of sign.
    const Quat c = Quat::from_axis_angle(kY, 170), d = Quat::from_axis_angle(kY, -170);
    CHECK(near(std::abs(slerp(c, d, 0.5f).to_euler().y), 180, 0.001f));
    CHECK(same_rotation(slerp(c, {-d.x, -d.y, -d.z, -d.w}, 0.5f), slerp(c, d, 0.5f)));
    CHECK(near(slerp(a, Quat::from_axis_angle(kY, 10.01f), 0.5f).to_euler().y, 10.005f, 0.001f));
}

TEST_CASE("matrices are stored by columns") {
    const Mat4 t = Mat4::translation({1, 2, 3});
    CHECK(t.m[12] == 1);
    CHECK(t.m[13] == 2);
    CHECK(t.m[14] == 3);
    CHECK(t.at(0, 3) == 1);
    CHECK(transform_point(t, {1, 1, 1}) == Vec3{2, 3, 4});
    CHECK(transform_vector(t, {1, 1, 1}) == Vec3{1, 1, 1});
    const Mat4 m = Mat4::trs({1, 2, 3}, Quat::from_axis_angle(kZ, 90), {2, 3, 4});
    CHECK(near(transform_point(m, kX), {1, 4, 3}));  // scaled, turned, moved
    CHECK(near(m, t * Mat4::rotation(Quat::from_axis_angle(kZ, 90)) * Mat4::scaling({2, 3, 4})));
    CHECK(transpose(transpose(m)) == m);
    REQUIRE(inverse(m));
    CHECK(near(m * *inverse(m), Mat4{}));
    CHECK(near(*inverse(m) * m, Mat4{}));
    CHECK_FALSE(inverse(Mat4::scaling({1, 0, 1})));
}

TEST_CASE("projection has a reversed depth from 1 to 0") {
    const Mat4 p = Mat4::perspective(90, 2, 0.5f);
    const auto project = [&](const Mat4& m, Vec3 v) {
        const Vec4 c = m * Vec4{v.x, v.y, v.z, 1};
        return c.xyz() / c.w;
    };
    CHECK(near(project(p, {0, 0, -0.5f}), {0, 0, 1}));
    CHECK(near(project(p, {0, 0, -1}), {0, 0, 0.5f}));
    CHECK(project(p, {0, 0, -1e9f}).z < 1e-8f);
    CHECK(project(p, {0, 0, -1e9f}).z > 0);
    CHECK(near(project(p, {0, 10, -10}), {0, 1, 0.05f}));  // 45 degrees up is the upper edge
    CHECK(near(project(p, {20, 0, -10}), {1, 0, 0.05f}));  // twice as wide
    const Mat4 o = Mat4::orthographic(20, 10, 1, 101);
    CHECK(near(project(o, {10, 5, -1}), {1, 1, 1}));
    CHECK(near(project(o, {-10, -5, -101}), {-1, -1, 0}));
    CHECK(near(project(o, {0, 0, -51}), {0, 0, 0.5f}));
}

TEST_CASE("looking at a point") {
    const Mat4 v = Mat4::look_at({0, 0, 10}, {0, 0, 0});
    CHECK(near(v, Mat4::translation({0, 0, -10})));
    CHECK(near(transform_point(Mat4::look_at({5, 0, 0}, {0, 0, 0}), {0, 0, -1}), {1, 0, -5}));
    for (Vec3 forward : {Vec3{1, 2, 3}, Vec3{-1, 0, 0}, Vec3{0, 0, 1}, Vec3{0, 1, 0}, Vec3{0, -5, 0}}) {
        const Quat q = Quat::look_rotation(forward);
        CHECK(near(rotate(q, {0, 0, -1}), normalize(forward)));
        CHECK(near(rotate(q, kX).y, 0));  // no roll
        CHECK(near(Mat4::look_at({}, forward), Mat4::rotation(conjugate(q))));
    }
    CHECK(near(rotate(Quat::look_rotation({0, 0, -1}, kX), kY), kX));
}

TEST_CASE("poses below poses") {
    const Pose parent{{1, 2, 3}, Quat::from_euler({10, 20, 30}), {2, 2, 2}};
    const Pose local{{4, 5, 6}, Quat::from_euler({-40, 50, 60}), {1, 3, 0.5f}};
    CHECK(near(combine(parent, local).matrix(), parent.matrix() * local.matrix(), 1e-4f));

    SUBCASE("mirrored parents") {
        for (Vec3 scale : {Vec3{-1, 1, 1}, Vec3{1, -2, 2}, Vec3{-1, -1, 1}, Vec3{-1, -1, -1}}) {
            Pose p = parent;
            p.scale = scale.y == -2 ? Vec3{2, -2, 2} : scale;
            CHECK(near(combine(p, local).matrix(), p.matrix() * local.matrix(), 1e-4f));
        }
    }
    SUBCASE("relative undoes combine, also with different scales per axis") {
        for (Vec3 scale : {Vec3{1, 1, 1}, Vec3{1, 5, 0.1f}, Vec3{-3, 2, 1}}) {
            const Pose p{parent.position, parent.rotation, scale};
            const Pose back = relative(p, combine(p, local));
            CHECK(near(back.position, local.position, 1e-4f));
            CHECK(near(back.scale, local.scale));
            CHECK(same_rotation(back.rotation, local.rotation));
        }
    }
    const Pose flat{{}, {}, {1, 0, 1}};
    CHECK(std::isfinite(relative(flat, local).position.y));
}

TEST_CASE("boxes") {
    Aabb box;
    CHECK(box.empty());
    CHECK(transform(Mat4::translation(kX), box).empty());
    box.include(Vec3{-1, -2, -3});
    box.include(Vec3{1, 2, 3});
    box.include(Aabb{});
    CHECK(box.center() == Vec3{});
    CHECK(box.half_size() == Vec3{1, 2, 3});
    CHECK(box.contains({1, 0, 0}));
    CHECK_FALSE(box.contains({1.1f, 0, 0}));
    CHECK(box.overlaps({{1, 2, 3}, {4, 4, 4}}));
    CHECK_FALSE(box.overlaps({{1.1f, 2, 3}, {4, 4, 4}}));
    const Aabb turned = transform(Mat4::trs({10, 0, 0}, Quat::from_axis_angle(kZ, 90), {1, 1, 2}), box);
    CHECK(near(turned.min, {8, -1, -6}));
    CHECK(near(turned.max, {12, 1, 6}));
}

TEST_CASE("frustum") {
    const Mat4 view = Mat4::look_at({0, 0, 10}, {});
    const auto box_at = [](Vec3 p) { return Aabb{p - Vec3{1, 1, 1}, p + Vec3{1, 1, 1}}; };
    const Frustum f = Frustum::from_matrix(Mat4::perspective(90, 1, 1) * view);
    CHECK(near(f.planes[Frustum::Near].signed_distance({0, 0, 9}), 0));
    CHECK(near(f.planes[Frustum::Near].normal, {0, 0, -1}));
    CHECK(near(f.planes[Frustum::Left].normal, normalize(Vec3{1, 0, -1})));
    CHECK(f.intersects(box_at({0, 0, 0})));
    CHECK(f.intersects(box_at({0, 0, -1e6f})));  // no far plane
    CHECK(f.intersects(box_at({10.5f, 0, 0})));
    CHECK_FALSE(f.intersects(box_at({13, 0, 0})));
    CHECK_FALSE(f.intersects(box_at({0, -13, 0})));
    CHECK_FALSE(f.intersects(box_at({0, 0, 12})));
    CHECK_FALSE(f.intersects(Aabb{}));
    CHECK(f.intersects_sphere({0, 0, 9.5f}, 1));
    CHECK_FALSE(f.intersects_sphere({0, 0, 11}, 1));
    const Frustum o = Frustum::from_matrix(Mat4::orthographic(4, 4, 1, 20) * view);
    CHECK(o.intersects(box_at({0, 0, -9})));
    CHECK_FALSE(o.intersects(box_at({0, 0, -12})));
    CHECK_FALSE(o.intersects(box_at({4, 0, 0})));
}

TEST_CASE("rays") {
    const Ray ray{{0, 0, 10}, {0, 0, -2}};
    CHECK(intersect(ray, Plane::from_point({0, 0, 4}, kZ)) == 3.0f);
    CHECK(intersect(ray, Plane::from_point({0, 0, 4}, -kZ)) == 3.0f);
    CHECK_FALSE(intersect(ray, Plane::from_point({0, 0, 14}, kZ)));
    CHECK_FALSE(intersect(ray, Plane{}));
    CHECK(intersect(ray, Aabb{{-1, -1, -1}, {1, 1, 2}}) == 4.0f);
    CHECK(intersect(ray, Aabb{{-1, -1, 9}, {1, 1, 11}}) == 0.0f);
    CHECK_FALSE(intersect(ray, Aabb{{1, 1, -1}, {2, 2, 2}}));
    CHECK_FALSE(intersect(ray, Aabb{{-1, -1, 11}, {1, 1, 12}}));
    CHECK(intersect_sphere(ray, {}, 2) == 4.0f);
    CHECK(intersect_sphere(ray, {0, 0, 9}, 2) == 0.0f);
    CHECK_FALSE(intersect_sphere(ray, {3, 0, 0}, 2));
    CHECK_FALSE(intersect_sphere(ray, {0, 0, 20}, 2));
    CHECK(intersect_triangle(ray, {-1, -1, 0}, {1, -1, 0}, {0, 1, 0}) == 5.0f);
    CHECK(intersect_triangle(ray, {-1, -1, 0}, {0, 1, 0}, {1, -1, 0}) == 5.0f);
    CHECK_FALSE(intersect_triangle(ray, {1, 1, 0}, {2, 1, 0}, {1, 2, 0}));
    CHECK_FALSE(intersect_triangle(ray, {-1, -1, 20}, {1, -1, 20}, {0, 1, 20}));
}

TEST_CASE("from the world to the screen and back") {
    const Vec2 size{800, 400};
    const Pose pose{{100, 50, -30}, Quat::from_euler({-20, 70, 0}), {3, 3, 3}};
    for (const View3D& view :
         {View3D::perspective(pose, 60, 0.1f, size), View3D::orthographic(pose, 20, 0.1f, 100, size)}) {
        const Vec3 forward = rotate(pose.rotation, {0, 0, -1}), up = rotate(pose.rotation, kY);
        const auto center = view.world_to_screen(pose.position + forward * 5);
        REQUIRE(center);
        CHECK(near(center->x, 400, 0.01f));
        CHECK(near(center->y, 200, 0.01f));
        CHECK(view.world_to_screen(pose.position + forward * 5 + up)->y < 199);  // up is a smaller y
        CHECK_FALSE(view.world_to_screen(pose.position - forward * 5));
        for (Vec2 p : {Vec2{400, 200}, Vec2{0, 0}, Vec2{790, 13}}) {
            const Ray ray = view.screen_to_ray(p);
            CHECK(near(length(ray.direction), 1));
            const auto back = view.world_to_screen(ray.at(20));
            REQUIRE(back);
            CHECK(near(back->x, p.x, 0.05f));
            CHECK(near(back->y, p.y, 0.05f));
        }
    }
    const View3D simple = View3D::perspective({}, 90, 0.1f, {100, 100});
    const Vec2 upper_right = simple.world_to_screen({5, 5, -10}).value_or(Vec2{});
    CHECK(near(upper_right.x, 75));
    CHECK(near(upper_right.y, 25));
}

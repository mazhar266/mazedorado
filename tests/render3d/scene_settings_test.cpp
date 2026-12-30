#include <doctest/doctest.h>

#include "maze/render3d/scene_renderer.hpp"

using namespace maze;

TEST_CASE("graphics settings from JSON") {
    const auto parse = [](const char* text) { return parse_render_settings_3d(Json::parse(text)); };
    CHECK(parse("{}").value() == RenderSettings3D{});
    CHECK(RenderSettings3D::preset(Quality3D::High) == RenderSettings3D{});
    CHECK(parse(R"({"quality": "low"})").value() == RenderSettings3D::preset(Quality3D::Low));
    for (const Quality3D q : {Quality3D::Low, Quality3D::Medium, Quality3D::High, Quality3D::Ultra})
        CHECK(RenderSettings3D::preset(q).texture_detail == 1.0f);  // finished games keep their pictures
    const RenderSettings3D s =
        parse(R"({"shadow_size": 512, "anti_aliasing": "none", "bloom": 0.1, "quality": "medium", "vsync": false})")
            .value();
    CHECK(s.shadow_size == 512);  // whatever the order of the keys
    CHECK(s.anti_aliasing == AntiAliasing3D::None);
    CHECK(s.bloom == 0.1f);
    CHECK_FALSE(s.vsync);
    CHECK(s.shadow_cascades == RenderSettings3D::preset(Quality3D::Medium).shadow_cascades);

    CHECK(parse(R"({"quality": "ultra"})").value() == RenderSettings3D::preset(Quality3D::Ultra));
    CHECK(parse(R"({"quality": "best"})").error() == R"(quality: must be one of "low", "medium", "high", "ultra")");
    CHECK(parse(R"({"shadows": 1})").error() == "shadows: unknown key");
    CHECK(parse(R"({"shadow_size": 100})").error() == "shadow_size: must be 0 or a multiple of 256");
    CHECK(parse(R"({"shadow_filter": 1.5})").error() == "shadow_filter: must be a whole number");
    CHECK(parse(R"({"render_scale": 9})").error() == "render_scale: must be from 0.25 to 2");
    CHECK(parse(R"({"ambient_occlusion": 1})").error() == "ambient_occlusion: must be true or false");
    CHECK(parse("[]").error() == "must be an object");
}

TEST_CASE("graphics settings of the effects") {
    const auto parse = [](const char* text) { return parse_render_settings_3d(Json::parse(text)); };
    const RenderSettings3D s = parse(R"({"quality": "low", "volumetric_fog": 2, "volumetric_fog_distance": 60,
        "reflections": 1, "contact_shadows": true, "bounce_light": true, "depth_of_field": 3, "motion_blur": true,
        "upscaling": "temporal", "sharpness": 0.5})")
                                   .value();
    CHECK(s.volumetric_fog == 2);
    CHECK(s.volumetric_fog_distance == 60.0f);
    CHECK(s.reflections == 1);
    CHECK(s.contact_shadows);
    CHECK(s.bounce_light);
    CHECK(s.depth_of_field == 3);
    CHECK(s.motion_blur);
    CHECK(s.upscaling == Upscaling3D::Temporal);
    CHECK(s.sharpness == 0.5f);
    CHECK(s.render_scale == RenderSettings3D::preset(Quality3D::Low).render_scale);

    CHECK(parse(R"({"volumetric_fog": 4})").error() == "volumetric_fog: must be from 0 to 3");
    CHECK(parse(R"({"reflections": true})").error() == "reflections: must be a whole number");
    CHECK(parse(R"({"contact_shadows": 1})").error() == "contact_shadows: must be true or false");
    CHECK(parse(R"({"upscaling": "best"})").error() == R"(upscaling: must be one of "simple", "temporal")");
    CHECK(parse(R"({"sharpness": 3})").error() == "sharpness: must be from 0 to 2");
}

TEST_CASE("the effects of a quality level cost no more than those of the next") {
    const auto level = [](Quality3D q) { return RenderSettings3D::preset(q); };
    const RenderSettings3D levels[] = {level(Quality3D::Low), level(Quality3D::Medium), level(Quality3D::High),
                                       level(Quality3D::Ultra)};
    // What reads the depth of the picture again is off on the lowest level.
    CHECK(levels[0].volumetric_fog == 0);
    CHECK(levels[0].reflections == 0);
    CHECK_FALSE(levels[0].contact_shadows);
    CHECK_FALSE(levels[0].bounce_light);
    CHECK_FALSE(levels[0].motion_blur);
    for (int i = 1; i < 4; ++i) {
        CHECK(levels[i].volumetric_fog >= levels[i - 1].volumetric_fog);
        CHECK(levels[i].reflections >= levels[i - 1].reflections);
        CHECK(levels[i].depth_of_field >= levels[i - 1].depth_of_field);
        CHECK(levels[i].bounce_light >= levels[i - 1].bounce_light);
        CHECK(levels[i].contact_shadows >= levels[i - 1].contact_shadows);
        CHECK(levels[i].shadow_size >= levels[i - 1].shadow_size);
        CHECK(levels[i].lod_pixels <= levels[i - 1].lod_pixels);
    }
}

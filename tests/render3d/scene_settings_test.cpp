#include <doctest/doctest.h>

#include "maze/render3d/scene_renderer.hpp"

using namespace maze;

TEST_CASE("graphics settings from JSON") {
    const auto parse = [](const char* text) { return parse_render_settings_3d(Json::parse(text)); };
    CHECK(parse("{}").value() == RenderSettings3D{});
    CHECK(RenderSettings3D::preset(Quality3D::High) == RenderSettings3D{});
    CHECK(parse(R"({"quality": "low"})").value() == RenderSettings3D::preset(Quality3D::Low));
    const RenderSettings3D s =
        parse(R"({"shadow_size": 512, "anti_aliasing": "none", "bloom": 0.1, "quality": "medium", "vsync": false})")
            .value();
    CHECK(s.shadow_size == 512);  // whatever the order of the keys
    CHECK(s.anti_aliasing == AntiAliasing3D::None);
    CHECK(s.bloom == 0.1f);
    CHECK_FALSE(s.vsync);
    CHECK(s.shadow_cascades == RenderSettings3D::preset(Quality3D::Medium).shadow_cascades);

    CHECK(parse(R"({"quality": "ultra"})").error() == R"(quality: must be one of "low", "medium", "high")");
    CHECK(parse(R"({"shadows": 1})").error() == "shadows: unknown key");
    CHECK(parse(R"({"shadow_size": 100})").error() == "shadow_size: must be 0 or a multiple of 256");
    CHECK(parse(R"({"shadow_filter": 1.5})").error() == "shadow_filter: must be a whole number");
    CHECK(parse(R"({"render_scale": 9})").error() == "render_scale: must be from 0.25 to 2");
    CHECK(parse(R"({"ambient_occlusion": 1})").error() == "ambient_occlusion: must be true or false");
    CHECK(parse("[]").error() == "must be an object");
}

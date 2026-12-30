#include <array>
#include <cmath>
#include <format>

#include "maze/render3d/scene_renderer.hpp"

namespace maze {

RenderSettings3D RenderSettings3D::preset(Quality3D quality) {
    RenderSettings3D s;
    switch (quality) {
    case Quality3D::High: break;
    case Quality3D::Ultra:
        s.upscaling = Upscaling3D::Temporal;
        s.shadow_size = 4096;
        s.shadow_distance = 150.0f;
        s.local_shadow_size = 8192;
        s.volumetric_fog = 3;
        s.volumetric_fog_distance = 150.0f;
        s.reflections = 3;
        s.depth_of_field = 3;
        s.anisotropy = 16;
        s.lod_pixels = 0.7f;
        s.min_pixels = 0.5f;
        break;
    case Quality3D::Medium:
        s.volumetric_fog = 1;
        s.volumetric_fog_distance = 80.0f;
        s.material_detail = 1;
        s.wind_shadows = false;
        s.reflections = 1;
        s.bounce_light = false;
        s.depth_of_field = 1;
        s.shadow_size = 1536;
        s.shadow_cascades = 3;
        s.shadow_distance = 80.0f;
        s.local_shadow_size = 2048;
        s.shadow_filter = 1;
        s.anisotropy = 4;
        s.lod_pixels = 1.5f;
        s.min_pixels = 1.5f;
        s.max_particles = 20000;
        s.max_lights = 512;
        break;
    case Quality3D::Low:
        s.anti_aliasing = AntiAliasing3D::Fast;
        s.render_scale = 0.75f;
        s.shadow_size = 1024;
        s.shadow_cascades = 2;
        s.shadow_distance = 50.0f;
        s.local_shadow_size = 1024;
        s.shadow_filter = 0;
        s.ambient_occlusion = false;
        s.volumetric_fog = 0;
        s.volumetric_fog_distance = 50.0f;
        s.material_detail = 0;
        s.wind_shadows = false;
        s.reflections = 0;
        s.contact_shadows = false;
        s.bounce_light = false;
        s.depth_of_field = 1;
        s.motion_blur = false;
        s.bloom = 0.0f;
        s.anisotropy = 2;
        s.lod_pixels = 2.5f;
        s.min_pixels = 3.0f;
        s.max_particles = 5000;
        s.max_lights = 128;
        break;
    }
    return s;
}

namespace {

Result<void> read(const Json& value, bool& target) {
    if (!value.is_boolean()) return Error{"must be true or false"};
    target = value.get<bool>();
    return {};
}
template <class T> Result<void> read(const Json& value, T& target, double low, double high) {
    if (!value.is_number() || (std::is_integral_v<T> && !value.is_number_integer()))
        return Error{std::is_integral_v<T> ? "must be a whole number" : "must be a number"};
    const double number = value.get<double>();
    if (!(number >= low && number <= high)) return Error{std::format("must be from {} to {}", low, high)};
    target = static_cast<T>(number);
    return {};
}
template <class E, std::size_t N>
Result<void> read(const Json& value, E& target, const std::array<std::pair<const char*, E>, N>& names) {
    std::string known;
    for (const auto& [name, e] : names) {
        if (value == name) {
            target = e;
            return {};
        }
        known += std::format("{}\"{}\"", known.empty() ? "" : ", ", name);
    }
    return Error{"must be one of " + known};
}

constexpr std::array<std::pair<const char*, Quality3D>, 4> kQualities{{{"low", Quality3D::Low},
                                                                       {"medium", Quality3D::Medium},
                                                                       {"high", Quality3D::High},
                                                                       {"ultra", Quality3D::Ultra}}};
constexpr std::array<std::pair<const char*, Upscaling3D>, 2> kUpscaling{
    {{"simple", Upscaling3D::Simple}, {"temporal", Upscaling3D::Temporal}}};
constexpr std::array<std::pair<const char*, AntiAliasing3D>, 3> kAntiAliasing{
    {{"none", AntiAliasing3D::None}, {"fast", AntiAliasing3D::Fast}, {"temporal", AntiAliasing3D::Temporal}}};

// 0, or a size that every graphics card has.
Result<void> read_map_size(const Json& value, int& target, int high) {
    int size = 0;
    if (Result<void> r = read(value, size, 0, high); !r) return r;
    if (size != 0 && (size < 256 || size % 256 != 0)) return Error{"must be 0 or a multiple of 256"};
    target = size;
    return {};
}

Result<void> read_field(const std::string& key, const Json& value, RenderSettings3D& s) {
    if (key == "vsync") return read(value, s.vsync);
    if (key == "render_scale") return read(value, s.render_scale, 0.25, 2);
    if (key == "anti_aliasing") return read(value, s.anti_aliasing, kAntiAliasing);
    if (key == "upscaling") return read(value, s.upscaling, kUpscaling);
    if (key == "sharpness") return read(value, s.sharpness, 0, 2);
    if (key == "shadow_size") return read_map_size(value, s.shadow_size, 8192);
    if (key == "shadow_cascades") return read(value, s.shadow_cascades, 1, 4);
    if (key == "shadow_distance") return read(value, s.shadow_distance, 1, 10000);
    if (key == "local_shadow_size") return read_map_size(value, s.local_shadow_size, 8192);
    if (key == "shadow_filter") return read(value, s.shadow_filter, 0, 2);
    if (key == "ambient_occlusion") return read(value, s.ambient_occlusion);
    if (key == "ambient_occlusion_radius") return read(value, s.ambient_occlusion_radius, 0.01, 100);
    if (key == "bloom") return read(value, s.bloom, 0, 1);
    if (key == "volumetric_fog") return read(value, s.volumetric_fog, 0, 3);
    if (key == "volumetric_fog_distance") return read(value, s.volumetric_fog_distance, 1, 10000);
    if (key == "detail_distance") return read(value, s.detail_distance, 0.1, 4);
    if (key == "material_detail") return read(value, s.material_detail, 0, 2);
    if (key == "wind_shadows") return read(value, s.wind_shadows);
    if (key == "reflections") return read(value, s.reflections, 0, 3);
    if (key == "contact_shadows") return read(value, s.contact_shadows);
    if (key == "bounce_light") return read(value, s.bounce_light);
    if (key == "depth_of_field") return read(value, s.depth_of_field, 0, 3);
    if (key == "motion_blur") return read(value, s.motion_blur);
    if (key == "anisotropy") return read(value, s.anisotropy, 1, 16);
    if (key == "lod_pixels") return read(value, s.lod_pixels, 0, 100);
    if (key == "gpu_culling") return read(value, s.gpu_culling);
    if (key == "min_pixels") return read(value, s.min_pixels, 0, 100);
    if (key == "max_particles") return read(value, s.max_particles, 0, 200000);
    if (key == "max_lights") return read(value, s.max_lights, 0, 4096);
    return Error{"unknown key"};
}

}  // namespace

Result<RenderSettings3D> parse_render_settings_3d(const Json& json) {
    if (!json.is_object()) return Error{"must be an object"};
    RenderSettings3D settings;
    if (const auto quality = json.find("quality"); quality != json.end()) {
        Quality3D q = Quality3D::High;
        if (const Result<void> r = read(*quality, q, kQualities); !r) return Error{"quality: " + r.error()};
        settings = RenderSettings3D::preset(q);
    }
    for (const auto& [key, value] : json.items()) {
        if (key == "quality") continue;
        if (const Result<void> r = read_field(key, value, settings); !r) return Error{key + ": " + r.error()};
    }
    return settings;
}

}  // namespace maze

#include <algorithm>
#include <cmath>
#include <format>
#include <initializer_list>
#include <utility>

#include "maze/model/model.hpp"
#include "srgb.hpp"

namespace maze {
namespace {

// Reads one key after the other; throws std::runtime_error with the name of the key.
class Reader {
public:
    explicit Reader(const Json& json, std::string what = "the material file") : json_(json), what_(std::move(what)) {}

    void number(std::string_view key, float& value, double min, double max) const {
        const Json* j = find(key);
        if (!j) return;
        const double v = j->is_number() ? j->get<double>() : std::nan("");
        if (!(v >= min && v <= max)) {
            wrong(key, max < 1e9 ? std::format("a number from {} to {}", min, max)
                                 : std::format("a number of at least {}", min));
        }
        value = static_cast<float>(v);
    }
    void flag(std::string_view key, bool& value) const {
        if (const Json* j = find(key)) {
            if (!j->is_boolean()) wrong(key, "true or false");
            value = j->get<bool>();
        }
    }
    void color(std::string_view key, Color& value) const {
        if (const Json* j = find(key)) convert(key, *j, value, "[r, g, b] or [r, g, b, a] with integers from 0 to 255");
    }
    void vec2(std::string_view key, Vec2& value) const {
        const Json* j = find(key);
        if (!j) return;
        convert(key, *j, value, "[x, y]");
        if (!(std::abs(value.x) <= 1e6f && std::abs(value.y) <= 1e6f)) wrong(key, "two numbers up to 1000000");
    }
    void image(std::string_view key, ImageRef& value) const {
        if (const Json* j = find(key)) convert(key, *j, value.asset, "the ID of an image, or \"\"");
    }
    // One of a few names.
    template <class E>
    void name(std::string_view key, E& value, std::initializer_list<std::pair<const char*, E>> names) const {
        const Json* j = find(key);
        if (!j) return;
        std::string known;
        std::size_t n = 0;
        for (const auto& [text, e] : names) {
            if (*j == text) {
                value = e;
                return;
            }
            known += std::format("{}\"{}\"", n == 0 ? "" : n + 1 == names.size() ? " or " : ", ", text);
            ++n;
        }
        wrong(key, known);
    }
    // sRGB in the file, linear in memory.
    void linear_color(std::string_view key, Vec3& value) const {
        if (!find(key)) return;
        Color c;
        color(key, c);
        value = {srgb_to_linear(c.r), srgb_to_linear(c.g), srgb_to_linear(c.b)};
    }

    void finish() const {  // every known key was asked for by now
        for (const auto& [key, value] : json_.items())
            if (std::find(known_.begin(), known_.end(), key) == known_.end())
                throw std::runtime_error("unknown key '" + key + "' in " + what_);
    }
    const Json* find(std::string_view key) const {
        known_.emplace_back(key);
        const auto it = json_.find(key);
        return it == json_.end() ? nullptr : &*it;
    }

private:
    [[noreturn]] static void wrong(std::string_view key, const std::string& expected) {
        throw std::runtime_error(std::format("\"{}\" must be {}", key, expected));
    }
    template <class T> static void convert(std::string_view key, const Json& j, T& value, const std::string& expected) {
        try {
            j.get_to(value);
        } catch (const std::exception&) { wrong(key, expected); }
    }
    const Json& json_;
    std::string what_;
    mutable std::vector<std::string> known_;
};

GroundLayer read_layer(const Json& json, std::size_t number) {
    const std::string what = std::format("layer {} of the material file", number);
    if (!json.is_object()) throw std::runtime_error(what + " must be an object");
    const Reader read(json, what);
    GroundLayer layer;
    read.image("image", layer.image);
    read.image("normal_image", layer.normal_image);
    read.image("packed_image", layer.packed_image);
    read.linear_color("color", layer.color);
    read.number("roughness", layer.roughness, 0, 1);
    read.number("normal_scale", layer.normal_scale, 0, 1e9);
    read.vec2("uv_scale", layer.uv_scale);
    read.finish();
    return layer;
}

// Everything that glTF does not have.
void read_more(const Reader& read, MaterialData& m) {
    constexpr double kNoLimit = 1e9;
    read.name("kind", m.kind,
              {{"standard", MaterialKind::Standard},
               {"skin", MaterialKind::Skin},
               {"hair", MaterialKind::Hair},
               {"eye", MaterialKind::Eye},
               {"cloth", MaterialKind::Cloth},
               {"foliage", MaterialKind::Foliage},
               {"ground", MaterialKind::Ground}});
    if (m.kind == MaterialKind::Skin) m.scatter_color = {srgb_to_linear(255), srgb_to_linear(80), srgb_to_linear(45)};
    read.linear_color("scatter_color", m.scatter_color);
    read.number("scatter", m.scatter, 0, 1);
    read.number("translucency", m.translucency, 0, 1);
    read.image("translucency_image", m.translucency_image);
    read.linear_color("sheen_color", m.sheen_color);
    read.number("sheen_roughness", m.sheen_roughness, 0, 1);
    read.number("clear_coat", m.clear_coat, 0, 1);
    read.number("clear_coat_roughness", m.clear_coat_roughness, 0, 1);
    read.name("strand_direction", m.strands_along_u, {{"v", false}, {"u", true}});
    read.number("strand_shift", m.strand_shift, -1, 1);
    read.vec2("iris_center", m.iris_center);
    read.number("iris_radius", m.iris_radius, 0.001, 1000);
    read.number("iris_depth", m.iris_depth, 0, 1);
    read.number("iris_rim", m.iris_rim, 0, 1);
    read.number("pupil", m.pupil, 0.5, 2);
    read.number("normal_up", m.normal_up, 0, 1);

    read.image("detail_image", m.detail_image);
    read.image("detail_normal_image", m.detail_normal_image);
    read.number("detail_normal_scale", m.detail_normal_scale, 0, kNoLimit);
    read.vec2("detail_uv_scale", m.detail_uv_scale);

    if (const Json* layers = read.find("layers")) {
        if (!layers->is_array() || layers->empty() || layers->size() > kMaxGroundLayers)
            throw std::runtime_error(std::format("\"layers\" must be a list of 1 to {} layers", kMaxGroundLayers));
        if (m.kind != MaterialKind::Ground) throw std::runtime_error("\"layers\" needs \"kind\": \"ground\"");
        for (const Json& layer : *layers)
            m.layers.push_back(read_layer(layer, m.layers.size() + 1));
    } else if (m.kind == MaterialKind::Ground) {
        throw std::runtime_error("\"kind\": \"ground\" needs \"layers\"");
    }
    read.image("mask_image", m.mask_image);
    read.name("layer_weights", m.layers_from_color, {{"mask", false}, {"color", true}});
    read.number("layer_sharpness", m.layer_sharpness, 0, 1);
    read.number("layer_variation", m.layer_variation, 0, 1);

    read.image("height_image", m.height_image);
    read.number("height_scale", m.height_scale, 0, 10);
    read.number("porosity", m.porosity, 0, 1);
    read.number("puddles", m.puddles, 0, 1);

    read.name(
        "wind", m.wind,
        {{"none", WindKind::None}, {"grass", WindKind::Grass}, {"tree", WindKind::Tree}, {"cloth", WindKind::Cloth}});
    read.name("wind_data", m.wind_data,
              {{"height", WindData::Height}, {"alpha", WindData::Alpha}, {"color", WindData::Color}});
    read.number("wind_strength", m.wind_strength, 0, 100);
    read.number("wind_height", m.wind_height, -1000, 1000);
    if (std::abs(m.wind_height) < 1e-3f) throw std::runtime_error("\"wind_height\" must not be 0");
}

MaterialData read_material(const Json& json) {
    if (!json.is_object()) throw std::runtime_error("the material file must be an object");
    constexpr double kNoLimit = 1e9;
    const Reader read(json);
    const Json* version = read.find("version");
    if (!version || *version != 1) throw std::runtime_error("the material file needs \"version\": 1");

    MaterialData m;
    Color base, emissive{0, 0, 0, 255};
    float strength = 1.0f;
    read.color("base_color", base);
    read.image("base_color_image", m.base_color_image);
    read.number("metallic", m.metallic, 0, 1);
    read.number("roughness", m.roughness, 0, 1);
    read.image("metallic_roughness_image", m.metallic_roughness_image);
    read.image("normal_image", m.normal_image);
    read.number("normal_scale", m.normal_scale, 0, kNoLimit);
    read.image("occlusion_image", m.occlusion_image);
    read.number("occlusion_strength", m.occlusion_strength, 0, 1);
    read.color("emissive", emissive);
    read.number("emissive_strength", strength, 0, kNoLimit);
    read.image("emissive_image", m.emissive_image);
    read.name("alpha_mode", m.alpha_mode,
              {{"opaque", AlphaMode::Opaque},
               {"mask", AlphaMode::Mask},
               {"blend", AlphaMode::Blend},
               {"hashed", AlphaMode::Hashed}});
    read.number("alpha_cutoff", m.alpha_cutoff, 0, 1);
    read.flag("double_sided", m.double_sided);
    read.vec2("uv_scale", m.uv_scale);
    read.vec2("uv_offset", m.uv_offset);
    read.number("uv_rotation", m.uv_rotation, -360, 360);
    read_more(read, m);
    read.finish();
    m.base_color = {srgb_to_linear(base.r), srgb_to_linear(base.g), srgb_to_linear(base.b),
                    static_cast<float>(base.a) / 255.0f};
    m.emissive = Vec3{srgb_to_linear(emissive.r), srgb_to_linear(emissive.g), srgb_to_linear(emissive.b)} * strength;
    return m;
}

}  // namespace

float srgb_to_linear(std::uint8_t value) {
    const float v = static_cast<float>(value) / 255.0f;
    return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}

Result<MaterialData> parse_material(const Json& json) {
    try {
        return read_material(json);
    } catch (const std::exception& e) { return Error{e.what()}; }
}

bool MaterialData::rich() const {
    return kind != MaterialKind::Standard || alpha_mode == AlphaMode::Hashed || translucency > 0.0f ||
           clear_coat > 0.0f || !detail_image.empty() || !detail_normal_image.empty() ||
           (height_scale > 0.0f && !height_image.empty());
}

std::vector<MaterialImage> material_images(const MaterialData& m) {
    std::vector<MaterialImage> images{{"base_color_image", &m.base_color_image, ImageUsage::Color},
                                      {"metallic_roughness_image", &m.metallic_roughness_image, ImageUsage::Data},
                                      {"normal_image", &m.normal_image, ImageUsage::Normal},
                                      {"occlusion_image", &m.occlusion_image, ImageUsage::Data},
                                      {"emissive_image", &m.emissive_image, ImageUsage::Color},
                                      {"translucency_image", &m.translucency_image, ImageUsage::Data},
                                      {"detail_image", &m.detail_image, ImageUsage::Color},
                                      {"detail_normal_image", &m.detail_normal_image, ImageUsage::Normal},
                                      {"mask_image", &m.mask_image, ImageUsage::Data},
                                      {"height_image", &m.height_image, ImageUsage::Data}};
    for (std::size_t i = 0; i < m.layers.size(); ++i) {
        const auto key = [&](const char* name) { return std::format("layer {}: {}", i + 1, name); };
        images.push_back({key("image"), &m.layers[i].image, ImageUsage::Color});
        images.push_back({key("normal_image"), &m.layers[i].normal_image, ImageUsage::Normal});
        images.push_back({key("packed_image"), &m.layers[i].packed_image, ImageUsage::Data});
    }
    return images;
}

// Counter-clockwise for a person who looks at the picture, where v points down: as in KHR_texture_transform.
Vec2 transform_uv(const MaterialData& material, Vec2 uv) {
    const float angle = to_radians(material.uv_rotation), c = std::cos(angle), s = std::sin(angle);
    const Vec2 v = uv * material.uv_scale;
    return material.uv_offset + Vec2{c * v.x + s * v.y, c * v.y - s * v.x};
}

}  // namespace maze

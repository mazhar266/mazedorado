#include <cmath>
#include <format>

#include "maze/model/model.hpp"
#include "srgb.hpp"

namespace maze {
namespace {

// Reads one key after the other; throws std::runtime_error with the name of the key.
class Reader {
public:
    explicit Reader(const Json& json) : json_(json) {}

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
    void alpha_mode(std::string_view key, AlphaMode& value) const {
        const Json* j = find(key);
        if (!j) return;
        if (*j == "opaque")
            value = AlphaMode::Opaque;
        else if (*j == "mask")
            value = AlphaMode::Mask;
        else if (*j == "blend")
            value = AlphaMode::Blend;
        else
            wrong(key, "\"opaque\", \"mask\" or \"blend\"");
    }

    void finish() const {  // every known key was asked for by now
        for (const auto& [key, value] : json_.items())
            if (std::find(known_.begin(), known_.end(), key) == known_.end())
                throw std::runtime_error("unknown key '" + key + "' in the material file");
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
    mutable std::vector<std::string> known_;
};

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
    read.alpha_mode("alpha_mode", m.alpha_mode);
    read.number("alpha_cutoff", m.alpha_cutoff, 0, 1);
    read.flag("double_sided", m.double_sided);
    read.vec2("uv_scale", m.uv_scale);
    read.vec2("uv_offset", m.uv_offset);
    read.number("uv_rotation", m.uv_rotation, -360, 360);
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

// Counter-clockwise for a person who looks at the picture, where v points down: as in KHR_texture_transform.
Vec2 transform_uv(const MaterialData& material, Vec2 uv) {
    const float angle = to_radians(material.uv_rotation), c = std::cos(angle), s = std::sin(angle);
    const Vec2 v = uv * material.uv_scale;
    return material.uv_offset + Vec2{c * v.x + s * v.y, c * v.y - s * v.x};
}

}  // namespace maze

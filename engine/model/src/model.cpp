#include "maze/model/model.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <set>

#include "prepare.hpp"

namespace maze {
namespace {

template <class T> int find_named(const std::vector<T>& list, std::string_view name) {
    if (name.empty()) return -1;
    const auto it = std::find_if(list.begin(), list.end(), [&](const T& item) { return item.name == name; });
    return it == list.end() ? -1 : static_cast<int>(it - list.begin());
}

struct ImageOptions {
    ImageUsage usage = ImageUsage::Color;
    ImageFilter filter = ImageFilter::Linear;
    ImageWrap wrap = ImageWrap::Repeat;
    bool compress = true;
};

template <class E> bool read_name(const Json& value, std::initializer_list<std::pair<const char*, E>> names, E& out) {
    for (const auto& [name, e] : names) {
        if (value != name) continue;
        out = e;
        return true;
    }
    return false;
}

Result<ImageOptions> read_image_options(const Json& json) {
    ImageOptions out;
    if (!json.is_object()) return out;
    for (const auto& [key, value] : json.items()) {
        if (key == "usage") {
            if (!read_name(value,
                           {{"color", ImageUsage::Color},
                            {"data", ImageUsage::Data},
                            {"normal", ImageUsage::Normal},
                            {"hdr", ImageUsage::Hdr}},
                           out.usage))
                return Error{"image option \"usage\" must be \"color\", \"data\", \"normal\" or \"hdr\""};
        } else if (key == "filter") {
            if (!read_name(value, {{"linear", ImageFilter::Linear}, {"nearest", ImageFilter::Nearest}}, out.filter))
                return Error{"image option \"filter\" must be \"linear\" or \"nearest\""};
        } else if (key == "wrap") {
            if (!read_name(value, {{"repeat", ImageWrap::Repeat}, {"clamp", ImageWrap::Clamp}}, out.wrap))
                return Error{"image option \"wrap\" must be \"repeat\" or \"clamp\""};
        } else if (key == "compress") {
            if (!value.is_boolean()) return Error{"image option \"compress\" must be true or false"};
            out.compress = value.get<bool>();
        } else {
            return Error{"unknown image option '" + key + "'"};
        }
    }
    return out;
}

// Main thread. Checks that the image fits its purpose, and starts to load it.
Result<void> connect(AssetManager& assets, const std::string& key, ImageRef& image, ImageUsage usage) {
    constexpr std::array kNames{"color", "data", "normal", "hdr"};
    const char* name = kNames[static_cast<std::size_t>(usage)];
    if (image.asset.empty()) return {};
    const AssetInfo* info = assets.info(image.asset);
    if (!info || info->type != "image")
        return Error{std::format("\"{}\": '{}' is not an image of the asset manifest", key, image.asset.str())};
    const Result<ImageOptions> options = read_image_options(info->options);
    if (!options) return Error{std::format("\"{}\": {}", key, options.error())};
    if (options.value().usage != usage)
        return Error{
            std::format("\"{}\" needs an image with the usage \"{}\"; add \"options\": {{ \"usage\": \"{}\" }} "
                        "to '{}' in the asset manifest",
                        key, name, name, image.asset.str())};
    image.handle = assets.load<ImageData>(image.asset);
    return {};
}

}  // namespace

int ModelData::find_node(std::string_view name) const { return find_named(nodes, name); }
int ModelData::find_animation(std::string_view name) const { return find_named(animations, name); }

std::vector<Mat4> node_matrices(const ModelData& model, std::span<const Pose> local) {
    std::vector<Mat4> result;
    node_matrices(model, local, result);
    return result;
}

void node_matrices(const ModelData& model, std::span<const Pose> local, std::vector<Mat4>& result) {
    result.resize(model.nodes.size());
    for (std::size_t i = 0; i < model.nodes.size(); ++i) {
        const ModelNode& node = model.nodes[i];
        const Mat4 matrix = (i < local.size() ? local[i] : node.local).matrix();
        result[i] = node.parent < 0 ? matrix : result[static_cast<std::size_t>(node.parent)] * matrix;
    }
}

Pose pose_from_matrix(const Mat4& matrix) {
    const auto& m = matrix.m;
    Vec3 x{m[0], m[1], m[2]}, y{m[4], m[5], m[6]}, z{m[8], m[9], m[10]};
    Pose pose;
    pose.position = {m[12], m[13], m[14]};
    pose.scale = {length(x), length(y), length(z)};
    if (dot(cross(x, y), z) < 0.0f) {  // mirrored
        pose.scale.x = -pose.scale.x;
        x = -x;
    }
    // Where a scale is 0, the axis follows from the other two.
    if (dot(y, y) == 0.0f) y = cross(z, x);
    if (dot(z, z) == 0.0f) z = cross(x, y);
    pose.rotation = Quat::look_rotation(-z, y);
    return pose;
}

void register_model_assets(AssetManager& assets, ImagePrepare prepare, ImageFinish finish) {
    assets.register_type<ImageData>(
        "image", [prepare, finish](const AssetSource& source) -> Result<AssetFinish<ImageData>> {
            const Result<ImageOptions> options = read_image_options(source.info.options);
            if (!options) return Error{options.error()};
            Result<ImageData> image = decode_image_data(source.data, options.value().usage);
            if (!image) return Error{image.error()};
            auto shared = std::make_shared<ImageData>(std::move(image).value());
            shared->filter = options.value().filter;
            shared->wrap = options.value().wrap;
            shared->compress = options.value().compress;
            if (Result<void> prepared = prepare_image(*shared, prepare); !prepared) return Error{prepared.error()};
            return AssetFinish<ImageData>([shared, finish]() -> Result<std::shared_ptr<const ImageData>> {
                if (finish) finish(shared);
                return std::shared_ptr<const ImageData>(shared);
            });
        });

    assets.register_type<MaterialData>(
        "material", [&assets](const AssetSource& source) -> Result<AssetFinish<MaterialData>> {
            if (!source.info.options.empty())
                return Error{"unknown material option '" + source.info.options.items().begin().key() + "'"};
            const Result<Json> json =
                parse_json({reinterpret_cast<const char*>(source.data.data()), source.data.size()}, source.info.path);
            if (!json) return Error{json.error()};
            Result<MaterialData> material = parse_material(json.value());
            if (!material) return Error{material.error()};
            auto shared = std::make_shared<MaterialData>(std::move(material).value());
            return AssetFinish<MaterialData>([&assets, shared]() -> Result<std::shared_ptr<const MaterialData>> {
                for (const MaterialImage& slot : material_images(*shared)) {
                    // The list points into `shared`, which nobody else has yet.
                    if (Result<void> r = connect(assets, slot.key, const_cast<ImageRef&>(*slot.image), slot.usage); !r)
                        return Error{r.error()};
                }
                return std::shared_ptr<const MaterialData>(shared);
            });
        });

    assets.register_type<ModelData>(
        "model",
        [prepare = std::move(prepare),
         finish = std::move(finish)](const AssetSource& source) -> Result<AssetFinish<ModelData>> {
            Result<ModelData> model = parse_model(source, prepare);
            if (!model) return Error{model.error()};
            auto shared = std::make_shared<const ModelData>(std::move(model).value());
            return AssetFinish<ModelData>([shared, finish]() -> Result<std::shared_ptr<const ModelData>> {
                std::set<const ImageData*> done;  // several materials can use one picture
                for (const MaterialData& material : shared->materials) {
                    for (const MaterialImage& slot : material_images(material)) {
                        const std::shared_ptr<const ImageData>& image = slot.image->embedded;
                        // Nobody else has the model yet.
                        if (finish && image && done.insert(image.get()).second)
                            finish(std::const_pointer_cast<ImageData>(image));
                    }
                }
                return shared;
            });
        });
}

}  // namespace maze

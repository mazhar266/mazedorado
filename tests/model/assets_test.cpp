#include <chrono>
#include <fstream>
#include <random>
#include <thread>

#include "../support/temp_dir.hpp"
#include "maze/core/log.hpp"
#include "support.hpp"

using namespace maze;

namespace {

std::string error_of(std::string_view json) {
    const Result<MaterialData> material = parse_material(Json::parse(json));
    return material ? "" : material.error();
}

struct Project {
    TempDir dir;
    JobSystem jobs;
    EventBus events;
    AssetManager assets{jobs, events};
    std::string list;

    explicit Project(unsigned threads = 2) : jobs(threads) { register_model_assets(assets); }
    void write(const std::string& name, const Bytes& data) const {
        std::ofstream(dir / name, std::ios::binary)
            .write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    void add(const std::string& id, const std::string& type, const std::string& path,
             const std::string& options = "{}") {
        list += (list.empty() ? "" : ",") +
                Json{{"id", id}, {"type", type}, {"path", path}, {"options", Json::parse(options)}}.dump();
    }
    void open() {
        dir.write("assets.json", R"({"version": 1, "assets": [)" + list + "]}");
        const Result<void> opened = assets.open_manifest(dir.path(), "assets.json");
        REQUIRE_MESSAGE(opened.ok(), opened.error());
    }
    template <class T> std::string load_error(const std::string& id) {
        assets.load_now<T>(AssetId(id));
        return assets.preload(AssetId(id))->error;
    }
    void wait_for_reload(const std::function<bool()>& done) {
        assets.set_hot_reload(true);
        for (int i = 0; i < 500 && !done(); ++i) {
            assets.update();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        CHECK(done());
    }
};

}  // namespace

TEST_CASE("images") {
    const Result<ImageData> image = decode_image_data(make_png(2, 1, {10, 20, 30, 40, 50, 60}), ImageUsage::Normal);
    REQUIRE(image.ok());
    CHECK(image.value().width == 2);
    CHECK(image.value().height == 1);
    CHECK(image.value().usage == ImageUsage::Normal);
    const std::vector<std::byte> expected{std::byte{10}, std::byte{20}, std::byte{30}, std::byte{255},
                                          std::byte{40}, std::byte{50}, std::byte{60}, std::byte{255}};
    CHECK(image.value().pixels == expected);

    const Bytes hdr_file = make_hdr(1, 2, {128, 64, 0, 130, 0, 0, 0, 0});
    const Result<ImageData> hdr = decode_image_data(hdr_file, ImageUsage::Hdr);
    REQUIRE_MESSAGE(hdr.ok(), (hdr.ok() ? "" : hdr.error()));
    CHECK(hdr.value().is_float);
    REQUIRE(hdr.value().pixels.size() == 32);
    float pixel[4];
    std::memcpy(pixel, hdr.value().pixels.data(), sizeof pixel);
    CHECK(pixel[0] == doctest::Approx(2).epsilon(0.01));  // more than white
    CHECK(pixel[1] == doctest::Approx(1).epsilon(0.01));
    CHECK(pixel[3] == 1);

    CHECK(decode_image_data(hdr_file, ImageUsage::Color).error() == "an HDR image needs the usage \"hdr\"");
    CHECK(decode_image_data(make_png(1, 1, {1, 2, 3}), ImageUsage::Hdr).error() ==
          "the usage \"hdr\" needs an .hdr file");
    CHECK(decode_image_data({}, ImageUsage::Color).error() == "the image file is empty");
}

TEST_CASE("broken images") {
    std::vector<std::uint8_t> pixels(64 * 64 * 4);
    for (std::size_t i = 0; i < pixels.size(); ++i)
        pixels[i] = static_cast<std::uint8_t>(i * 7);
    const Bytes png = make_png(64, 64, pixels), hdr = make_hdr(4, 4, std::vector<std::uint8_t>(64, 130));
    CHECK_FALSE(decode_image_data(Bytes(png.begin(), png.begin() + 500), ImageUsage::Color).ok());

    Bytes large = png;
    large[18] = std::byte{0x3f};  // the header says 16192 x 16192 pixels
    large[22] = std::byte{0x3f};
    CHECK(decode_image_data(large, ImageUsage::Color).error() ==
          "cannot read the image: the file is too short for its size in pixels");
    large[17] = std::byte{1};
    CHECK_FALSE(decode_image_data(large, ImageUsage::Color).ok());

    std::mt19937 random(7);
    for (int i = 0; i < 2000; ++i) {
        const bool is_hdr = i % 4 == 0;
        Bytes file = is_hdr ? hdr : png;
        for (int n = 0; n < 4; ++n)
            file[random() % file.size()] = static_cast<std::byte>(random() % 256);
        const Result<ImageData> image = decode_image_data(file, is_hdr ? ImageUsage::Hdr : ImageUsage::Color);
        if (!image) continue;
        const auto size =
            static_cast<std::size_t>(image.value().width) * static_cast<std::size_t>(image.value().height);
        CHECK(image.value().pixels.size() == size * (is_hdr ? 16 : 4));
    }
}

TEST_CASE("material files") {
    const MaterialData plain = parse_material(Json::parse(R"({"version": 1})")).value();
    CHECK(plain.base_color == Vec4{1, 1, 1, 1});
    CHECK(plain.metallic == 0);
    CHECK(plain.roughness == 1);
    CHECK(plain.emissive == Vec3{});
    CHECK(plain.base_color_image.empty());

    const Result<MaterialData> full = parse_material(Json::parse(R"({
        "version": 1, "base_color": [188, 0, 255, 128], "base_color_image": "images/a", "metallic": 0.5,
        "roughness": 0.25, "metallic_roughness_image": "images/b", "normal_image": "images/c", "normal_scale": 2,
        "occlusion_image": "images/d", "occlusion_strength": 0.5, "emissive": [255, 0, 0], "emissive_strength": 3,
        "emissive_image": "images/e", "alpha_mode": "blend", "alpha_cutoff": 0.1, "double_sided": true,
        "uv_scale": [2, 3], "uv_offset": [0.5, 0], "uv_rotation": 90 })"));
    REQUIRE_MESSAGE(full.ok(), (full.ok() ? "" : full.error()));
    const MaterialData& m = full.value();
    CHECK(m.base_color.x == doctest::Approx(0.5).epsilon(0.01));  // sRGB to linear
    CHECK(m.base_color.w == doctest::Approx(128 / 255.0));
    CHECK(m.emissive == Vec3{3, 0, 0});
    CHECK(m.normal_image.asset == AssetId("images/c"));
    CHECK(m.alpha_mode == AlphaMode::Blend);
    CHECK(m.uv_scale == Vec2{2, 3});
    CHECK(length(transform_uv(m, {1, 0}) - Vec2{0.5f, -2}) < 1e-5f);

    CHECK(error_of("[]") == "the material file must be an object");
    CHECK(error_of("{}") == "the material file needs \"version\": 1");
    CHECK(error_of(R"({"version": 1, "colour": 1})") == "unknown key 'colour' in the material file");
    CHECK(error_of(R"({"version": 1, "metallic": 2})") == "\"metallic\" must be a number from 0 to 1");
    CHECK(error_of(R"({"version": 1, "emissive_strength": -1})") ==
          "\"emissive_strength\" must be a number of at least 0");
    CHECK(error_of(R"({"version": 1, "base_color": [300, 0, 0]})") ==
          "\"base_color\" must be [r, g, b] or [r, g, b, a] with integers from 0 to 255");
    CHECK(error_of(R"({"version": 1, "alpha_mode": "glass"})") ==
          "\"alpha_mode\" must be \"opaque\", \"mask\", \"blend\" or \"hashed\"");
    CHECK(error_of(R"({"version": 1, "normal_image": "Not An ID"})") ==
          "\"normal_image\" must be the ID of an image, or \"\"");
    CHECK(error_of(R"({"version": 1, "double_sided": 1})") == "\"double_sided\" must be true or false");
}

TEST_CASE("material files: skin, hair, eyes, cloth, leaves, ground, wind") {
    const auto parse = [](const char* json) { return parse_material(Json::parse(json)); };
    const MaterialData plain = parse(R"({"version": 1})").value();
    CHECK(plain.kind == MaterialKind::Standard);
    CHECK(plain.wind == WindKind::None);
    CHECK_FALSE(plain.rich());

    const Result<MaterialData> skin = parse(R"({ "version": 1, "kind": "skin", "scatter": 0.5, "translucency": 0.25,
        "translucency_image": "images/ears", "detail_normal_image": "images/pores", "detail_normal_scale": 0.5,
        "detail_uv_scale": [40, 30], "clear_coat": 0.125, "clear_coat_roughness": 0.25 })");
    REQUIRE_MESSAGE(skin.ok(), (skin.ok() ? "" : skin.error()));
    CHECK(skin.value().kind == MaterialKind::Skin);
    CHECK(skin.value().scatter == 0.5f);
    CHECK(skin.value().scatter_color.x == 1.0f);  // red goes furthest
    CHECK(skin.value().scatter_color.z < 0.1f);
    CHECK(skin.value().detail_uv_scale == Vec2{40, 30});
    CHECK(skin.value().rich());

    const Result<MaterialData> hair =
        parse(R"({ "version": 1, "kind": "hair", "alpha_mode": "hashed", "strand_direction": "u" })");
    REQUIRE_MESSAGE(hair.ok(), (hair.ok() ? "" : hair.error()));
    CHECK(hair.value().alpha_mode == AlphaMode::Hashed);
    CHECK(hair.value().strands_along_u);

    const Result<MaterialData> ground = parse(R"({ "version": 1, "kind": "ground", "mask_image": "images/mask",
        "layers": [ { "image": "images/mud", "uv_scale": [10, 20] }, { "packed_image": "images/grass", "roughness": 0.5 } ],
        "puddles": 1, "porosity": 0.5 })");
    REQUIRE_MESSAGE(ground.ok(), (ground.ok() ? "" : ground.error()));
    REQUIRE(ground.value().layers.size() == 2);
    CHECK(ground.value().layers[0].uv_scale == Vec2{10, 20});
    CHECK(ground.value().layers[1].roughness == 0.5f);
    const std::vector<MaterialImage> images = material_images(ground.value());
    CHECK(std::ranges::count_if(images, [](const MaterialImage& i) { return !i.image->empty(); }) == 3);

    const Result<MaterialData> cloth = parse(R"({ "version": 1, "wind": "cloth", "wind_data": "alpha",
        "wind_strength": 2, "wind_height": -1.5 })");
    REQUIRE_MESSAGE(cloth.ok(), (cloth.ok() ? "" : cloth.error()));
    CHECK(cloth.value().wind == WindKind::Cloth);
    CHECK(cloth.value().wind_data == WindData::Alpha);
    CHECK(cloth.value().wind_height == -1.5f);
    CHECK_FALSE(cloth.value().rich());  // the light on it is the usual one

    CHECK(error_of(R"({"version": 1, "kind": "glass"})").starts_with("\"kind\" must be \"standard\", \"skin\""));
    CHECK(error_of(R"({"version": 1, "kind": "ground"})") == "\"kind\": \"ground\" needs \"layers\"");
    CHECK(error_of(R"({"version": 1, "layers": [{}]})") == "\"layers\" needs \"kind\": \"ground\"");
    CHECK(error_of(R"({"version": 1, "kind": "ground", "layers": []})") ==
          "\"layers\" must be a list of 1 to 4 layers");
    CHECK(error_of(R"({"version": 1, "kind": "ground", "layers": [{}, {"scale": 1}]})") ==
          "unknown key 'scale' in layer 2 of the material file");
    CHECK(error_of(R"({"version": 1, "wind_height": 0})") == "\"wind_height\" must not be 0");
    CHECK(error_of(R"({"version": 1, "pupil": 3})") == "\"pupil\" must be a number from 0.5 to 2");
}

TEST_CASE("materials load their images and check the usage") {
    Project p;
    p.write("bark.png", make_png(1, 1, {1, 2, 3}));
    p.dir.write("good.json", R"({"version": 1, "base_color_image": "images/bark"})");
    p.dir.write("wrong_usage.json", R"({"version": 1, "normal_image": "images/bark"})");
    p.dir.write("missing.json", R"({"version": 1, "normal_image": "images/none"})");
    p.add("images/bark", "image", "bark.png", R"({"wrap": "clamp"})");
    p.add("images/wrong", "image", "bark.png", R"({"usage": "colour"})");
    p.add("images/key", "image", "bark.png", R"({"mipmaps": true})");
    p.add("materials/good", "material", "good.json");
    p.add("materials/usage", "material", "wrong_usage.json");
    p.add("materials/missing", "material", "missing.json");
    p.open();

    const auto material = p.assets.load<MaterialData>(AssetId("materials/good"));
    p.assets.wait_all();
    REQUIRE(material);
    REQUIRE(material->base_color_image.get());
    CHECK(material->base_color_image.get()->wrap == ImageWrap::Clamp);
    p.assets.unload_unused();
    CHECK(material->base_color_image.get());  // the material keeps it

    CHECK(p.load_error<MaterialData>("materials/usage") ==
          "\"normal_image\" needs an image with the usage \"normal\"; add \"options\": { \"usage\": \"normal\" } to "
          "'images/bark' in the asset manifest");
    CHECK(p.load_error<MaterialData>("materials/missing") ==
          "\"normal_image\": 'images/none' is not an image of the asset manifest");
    CHECK(p.load_error<ImageData>("images/wrong").starts_with("image option \"usage\" must be"));
    CHECK(p.load_error<ImageData>("images/key") == "unknown image option 'mipmaps'");
}

TEST_CASE("a .gltf file with its data next to it is loaded, and again when any of them changes") {
    Project p;
    GlbWriter w;
    int indices = 0;
    const Json square = add_square(w, indices);
    w.mesh(square, indices, {{"material", 0}});
    w.add("images", {{"uri", "my%20picture.png"}});
    w.add("textures", {{"source", 0}});
    w.add("materials", {{"pbrMetallicRoughness", {{"baseColorTexture", {{"index", 0}}}}}});
    p.dir.write("models/square.gltf", w.gltf("square.bin"));
    p.write("models/square.bin", w.bin);
    p.write("models/my picture.png", make_png(1, 1, {9, 9, 9}));
    p.add("models/square", "model", "models/square.gltf");
    p.open();
    const auto model = p.assets.load_now<ModelData>(AssetId("models/square"));
    REQUIRE(model);
    CHECK(model->bounds.max == Vec3{1, 1, 0});
    CHECK(model->materials[0].base_color_image.get()->pixels[0] == std::byte{9});

    const std::shared_ptr<const ModelData> old = model.share();
    const float far = 5;
    std::memcpy(w.bin.data() + w.json["bufferViews"][1]["byteOffset"].get<std::size_t>() + 12, &far, 4);
    w.bin.push_back(std::byte{0});  // another size, for file systems with coarse times
    p.write("models/square.bin", w.bin);
    p.wait_for_reload([&] { return model.version() == 1; });
    CHECK(model->bounds.max.x == 5);
    CHECK(old->bounds.max.x == 1);

    // A broken file keeps the old data.
    p.dir.write("models/square.gltf", "{ broken");
    const std::uint64_t before = log::recent().back().sequence;
    p.wait_for_reload([&] { return !log::recent(before).empty(); });
    CHECK(model->bounds.max.x == 5);
}

TEST_CASE("the number of threads does not change the result") {
    GlbWriter w = rich_model();
    int indices = 0;
    const Json grid = add_grid(w, 40, indices);
    w.mesh(grid, indices);
    w.json.erase("scenes");
    w.json.erase("scene");
    const auto load = [&](unsigned threads) {
        Project p(threads);
        p.write("a.glb", w.glb());
        for (int i = 0; i < 8; ++i)
            p.add("models/m" + std::to_string(i), "model", "a.glb");
        p.open();
        std::vector<AssetHandle<ModelData>> handles;
        for (int i = 0; i < 8; ++i)
            handles.push_back(p.assets.load<ModelData>(AssetId("models/m" + std::to_string(i))));
        p.assets.wait_all();
        for (const auto& handle : handles) {
            REQUIRE(handle);
            CHECK(same_model(*handle, *handles[0]));
        }
        return handles[0].share();
    };
    CHECK(same_model(*load(1), *load(6)));
}

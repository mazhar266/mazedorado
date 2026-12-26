// The hook that works on pictures while they load.
#include <algorithm>
#include <atomic>
#include <fstream>
#include <stdexcept>

#include "../support/temp_dir.hpp"
#include "support.hpp"

using namespace maze;

namespace {

struct Project {
    TempDir dir;
    JobSystem jobs{3};
    EventBus events;
    AssetManager assets{jobs, events};

    explicit Project(ImagePrepare prepare) {
        register_model_assets(assets, std::move(prepare));
        write("picture.png", make_png(2, 1, {10, 20, 30, 40, 50, 60}));
        write("rich.glb", rich_model().glb());
        dir.write("assets.json", R"({"version": 1, "assets": [
            {"id": "picture", "type": "image", "path": "picture.png", "options": {"usage": "normal", "wrap": "clamp"}},
            {"id": "rich", "type": "model", "path": "rich.glb"}]})");
        REQUIRE(assets.open_manifest(dir.path(), "assets.json").ok());
    }
    void write(const std::string& name, const Bytes& data) const {
        std::ofstream(dir / name, std::ios::binary)
            .write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    std::string error(const char* id) { return assets.preload(AssetId(id))->error; }
};

std::vector<const ImageData*> pictures_of(const ModelData& model) {
    std::vector<const ImageData*> result;
    for (const MaterialData& m : model.materials) {
        for (const ImageRef* ref :
             {&m.base_color_image, &m.metallic_roughness_image, &m.normal_image, &m.occlusion_image, &m.emissive_image})
            if (ref->embedded) result.push_back(ref->embedded.get());
    }
    return result;
}

}  // namespace

TEST_CASE("pictures are prepared while they load, also inside of models, and again after a change") {
    std::atomic<int> calls = 0;
    Project p([&](ImageData& image) -> Result<void> {
        ++calls;
        auto prepared = std::make_shared<PreparedImage>();
        prepared->width = image.width;
        prepared->levels = {{image.pixels[0]}};
        image.prepared = prepared;
        return {};
    });
    const AssetHandle<ImageData> picture = p.assets.load<ImageData>(AssetId("picture"));
    const AssetHandle<ModelData> model = p.assets.load<ModelData>(AssetId("rich"));
    p.assets.wait_all();
    REQUIRE(picture);
    REQUIRE(picture->prepared);
    CHECK(picture->usage == ImageUsage::Normal);
    CHECK(picture->prepared->width == 2);
    CHECK(picture->pixels.size() == 8);  // still there
    REQUIRE(model);
    const std::vector<const ImageData*> inside = pictures_of(*model);
    REQUIRE_FALSE(inside.empty());
    for (const ImageData* image : inside) {
        REQUIRE(image->prepared);
        CHECK(image->prepared->levels[0][0] == image->pixels[0]);
    }
    // Once for each picture, even if several materials use it.
    std::vector<const ImageData*> different = inside;
    std::ranges::sort(different);
    different.erase(std::ranges::unique(different).begin(), different.end());
    CHECK(calls == static_cast<int>(different.size()) + 1);

    const std::shared_ptr<const ImageData> old = picture.share();
    p.write("picture.png", make_png(1, 1, {99, 20, 30}));
    p.assets.reload(AssetId("picture"));
    p.assets.wait_all();
    CHECK(picture->prepared->levels[0][0] == std::byte{99});
    CHECK(old->prepared->levels[0][0] == std::byte{10});
}

TEST_CASE("without the hook there is nothing prepared") {
    Project p({});
    const AssetHandle<ImageData> picture = p.assets.load_now<ImageData>(AssetId("picture"));
    REQUIRE(picture);
    CHECK_FALSE(picture->prepared);
}

TEST_CASE("a mistake in the hook is an error of the asset") {
    Project fails([](ImageData&) -> Result<void> { return Error{"no room"}; });
    CHECK_FALSE(fails.assets.load_now<ImageData>(AssetId("picture")));
    CHECK(fails.error("picture") == "no room");
    CHECK_FALSE(fails.assets.load_now<ModelData>(AssetId("rich")));
    CHECK(fails.error("rich").ends_with("no room"));

    Project throws([](ImageData&) -> Result<void> { throw std::runtime_error("bang"); });
    CHECK_FALSE(throws.assets.load_now<ImageData>(AssetId("picture")));
    CHECK(throws.error("picture") == "preparing the picture failed: bang");
    CHECK_FALSE(throws.assets.load_now<ModelData>(AssetId("rich")));
    CHECK(throws.error("rich").ends_with("preparing the picture failed: bang"));
}

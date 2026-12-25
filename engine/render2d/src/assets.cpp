#include "maze/assets/asset_manager.hpp"
#include "maze/render2d/animation.hpp"
#include "maze/render2d/components.hpp"
#include "maze/render2d/renderer.hpp"
#include "maze/render2d/tilemap.hpp"

namespace maze {

namespace {

Result<TextureFilter> read_filter(const Json& options) {
    TextureFilter filter = TextureFilter::Nearest;
    if (!options.is_object()) return filter;
    for (const auto& [key, value] : options.items()) {
        if (key != "filter") return Error{"unknown texture option '" + key + "'"};
        if (value == "nearest")
            filter = TextureFilter::Nearest;
        else if (value == "linear")
            filter = TextureFilter::Linear;
        else
            return Error{"texture option \"filter\" must be \"nearest\" or \"linear\""};
    }
    return filter;
}

}  // namespace

void register_render_assets(AssetManager& assets, Renderer2D& renderer) {
    assets.register_type<Texture>("texture", [&renderer](const AssetSource& source) -> Result<AssetFinish<Texture>> {
        const Result<TextureFilter> filter = read_filter(source.info.options);
        if (!filter) return Error{filter.error()};
        Result<Image> image = decode_image(source.data.data(), source.data.size());
        if (!image) return Error{image.error()};
        auto pixels = std::make_shared<Image>(std::move(image).value());
        return AssetFinish<Texture>(
            [&renderer, pixels, f = filter.value()]() -> Result<std::shared_ptr<const Texture>> {
                auto texture = renderer.create_texture(*pixels, f);
                if (!texture) return Error{texture.error()};
                return std::shared_ptr<const Texture>(std::move(texture).value());
            });
    });

    assets.register_type<Font>("font", [&renderer](const AssetSource& source) -> Result<AssetFinish<Font>> {
        return AssetFinish<Font>([&renderer, data = source.data]() -> Result<std::shared_ptr<const Font>> {
            auto font = renderer.create_font(data);
            if (!font) return Error{font.error()};
            return std::shared_ptr<const Font>(std::move(font).value());
        });
    });

    assets.register_type<AnimationSet>("animation", [](const AssetSource& source) -> Result<AssetFinish<AnimationSet>> {
        const Result<Json> json =
            parse_json({reinterpret_cast<const char*>(source.data.data()), source.data.size()}, source.info.path);
        if (!json) return Error{json.error()};
        Result<AnimationSet> set = AnimationSet::from_json(json.value());
        if (!set) return Error{set.error()};
        auto shared = std::make_shared<const AnimationSet>(std::move(set).value());
        return AssetFinish<AnimationSet>([shared]() -> Result<std::shared_ptr<const AnimationSet>> { return shared; });
    });

    assets.register_type<TilemapData>(
        "tilemap", [&assets](const AssetSource& source) -> Result<AssetFinish<TilemapData>> {
            Result<TilemapData> map = parse_tilemap(source);
            if (!map) return Error{map.error()};
            auto shared = std::make_shared<TilemapData>(std::move(map).value());
            return AssetFinish<TilemapData>([&assets, shared]() -> Result<std::shared_ptr<const TilemapData>> {
                for (Tileset& tileset : shared->tilesets) {
                    const AssetInfo* info = assets.info(tileset.texture);
                    if (!info || info->type != "texture") {
                        return Error{"the tileset image '" + tileset.texture.str() +
                                     "' must have the type \"texture\""};
                    }
                    tileset.texture_slot = assets.preload(tileset.texture);
                }
                return std::shared_ptr<const TilemapData>(shared);
            });
        });
}

}  // namespace maze

#include <algorithm>

#include "font.hpp"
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

Result<std::vector<AssetId>> read_fallbacks(const Json& options) {
    std::vector<AssetId> out;
    if (!options.is_object()) return out;
    for (const auto& [key, value] : options.items()) {
        if (key != "fallbacks") return Error{"unknown font option '" + key + "'"};
        const Error wrong{"font option \"fallbacks\" must be a list of asset IDs"};
        if (!value.is_array()) return wrong;
        for (const Json& id : value) {
            if (!id.is_string()) return wrong;
            out.emplace_back(id.get<std::string>());
        }
    }
    return out;
}

// Fonts keep their fallbacks loaded, so a circle would never be unloaded.
bool leads_to(const AssetManager& assets, AssetId from, AssetId wanted, std::vector<AssetId>& seen) {
    if (from == wanted) return true;
    if (std::find(seen.begin(), seen.end(), from) != seen.end()) return false;
    seen.push_back(from);
    const AssetInfo* info = assets.info(from);
    const auto next = info ? read_fallbacks(info->options) : Result<std::vector<AssetId>>(std::vector<AssetId>{});
    if (!next) return false;
    return std::any_of(next.value().begin(), next.value().end(),
                       [&](const AssetId& id) { return leads_to(assets, id, wanted, seen); });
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

    assets.register_type<Font>("font", [&renderer, &assets](const AssetSource& source) -> Result<AssetFinish<Font>> {
        Result<std::vector<AssetId>> fallbacks = read_fallbacks(source.info.options);
        if (!fallbacks) return Error{fallbacks.error()};
        return AssetFinish<Font>([&renderer, &assets, data = source.data, self = source.info.id,
                                  ids = std::move(fallbacks).value()]() -> Result<std::shared_ptr<const Font>> {
            auto font = renderer.create_font(data);
            if (!font) return Error{font.error()};
            std::vector<AssetHandle<Font>> handles;
            for (const AssetId& id : ids) {
                const AssetInfo* info = assets.info(id);
                if (!info || info->type != "font") {
                    return Error{"the fallback font '" + id.str() + "' is not a font of the asset manifest"};
                }
                std::vector<AssetId> seen;
                if (leads_to(assets, id, self, seen)) {
                    return Error{"the fallback font '" + id.str() + "' leads back to this font"};
                }
                handles.emplace_back(assets.preload(id));
            }
            if (auto* file = dynamic_cast<FontFile*>(font.value().get())) file->set_fallbacks(std::move(handles));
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

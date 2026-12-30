#pragma once
// Prepares pictures for the graphics card while they load: levels of detail, and compression to a quarter of the size.
//
//   register_model_assets(assets, make_texture_preparer(device, default_texture_cache()), make_texture_uploader(device));
//
// Without the first, the renderer makes the levels when it first draws a picture, on the main thread. Without the second,
// it uploads them at that time, and they stay in main memory as well.
#include <cstdint>
#include <filesystem>

#include "maze/model/model.hpp"

namespace maze {
namespace gpu {
class Device;
}

inline constexpr std::uint64_t kTextureCacheLimit = std::uint64_t{2} << 30;  // bytes

// Moves ImageData::pixels into ImageData::prepared.
//
// With a `cache` folder, colours, data (both BC7) and normal maps (BC5) are compressed, if the card can read that. That
// takes a while for many pictures, so the result is kept in that folder; when the folder is larger than `limit`, the
// files that were not used for the longest time are deleted. Without a folder nothing is compressed or written.
//
// Not compressed: "hdr" pictures, those with "compress": false or the filter "nearest", with sides that are not multiples
// of 4, and small ones. The result does not depend on threads or on the cache. The device is only asked now.
ImagePrepare make_texture_preparer(const gpu::Device& device, std::filesystem::path cache = {},
                                   std::uint64_t limit = kTextureCacheLimit);

// Puts every prepared picture on the card when it is loaded, for all SceneRenderer3D of this device, and frees it in main
// memory, except for the levels up to 128 pixels. What this returns must be gone before the device: it belongs to an
// AssetManager that is.
ImageFinish make_texture_uploader(gpu::Device& device);

// A copy with at most `size` pixels in each direction, up to 128, also when the picture is only on the card: `pixels`,
// `width`, `height`, `usage` and `is_float`. For lists of pictures.
ImageData small_picture(const ImageData& image, int size);

// A folder for all games in the user's folder for caches. Empty if there is none.
std::filesystem::path default_texture_cache();

}  // namespace maze

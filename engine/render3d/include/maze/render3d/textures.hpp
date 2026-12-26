#pragma once
// Prepares pictures for the graphics card while they load: levels of detail, and compression to a quarter of the size.
//
//   register_model_assets(assets, make_texture_preparer(device, default_texture_cache()));
//
// Without this, the renderer makes the levels when it first draws a picture, on the main thread.
#include <cstdint>
#include <filesystem>

#include "maze/model/model.hpp"

namespace maze {
namespace gpu {
class Device;
}

inline constexpr std::uint64_t kTextureCacheLimit = std::uint64_t{2} << 30;  // bytes

// With a `cache` folder, colours (BC7) and normal maps (BC5) are compressed, if the card can read that. It takes seconds
// for a large picture, so the result is kept in that folder; when the folder is larger than `limit`, the files that
// were not used for the longest time are deleted. Without a folder nothing is compressed or written.
//
// Not compressed: other pictures, those with the filter "nearest", with sides that are not multiples of 4, and small
// ones. The result does not depend on threads or on the cache. The device is only asked now.
ImagePrepare make_texture_preparer(const gpu::Device& device, std::filesystem::path cache = {},
                                   std::uint64_t limit = kTextureCacheLimit);

// A folder for all games in the user's folder for caches. Empty if there is none.
std::filesystem::path default_texture_cache();

}  // namespace maze

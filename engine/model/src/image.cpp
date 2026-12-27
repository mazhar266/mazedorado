#include <stb_image.h>

#include <cstdlib>
#include <cstring>
#include <limits>

#include "maze/model/model.hpp"

namespace {
// Largest block that the decoder may allocate on this thread. A few bytes of PNG can unpack to gigabytes.
thread_local std::size_t block_limit = 0;
}  // namespace

// Called by stb_image, see cmake/MazeModel.cmake.
extern "C" {
void* maze_stb_malloc(std::size_t size);
void* maze_stb_realloc(void* block, std::size_t size);
void* maze_stb_malloc(std::size_t size) { return size <= block_limit ? std::malloc(size) : nullptr; }
void* maze_stb_realloc(void* block, std::size_t size) {
    return size <= block_limit ? std::realloc(block, size) : nullptr;
}
}

namespace maze {

Result<ImageData> decode_image_data(std::span<const std::byte> file, ImageUsage usage) {
    if (file.empty()) return Error{"the image file is empty"};
    if (file.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return Error{"the image file is too large"};
    const auto* data = reinterpret_cast<const stbi_uc*>(file.data());
    const int size = static_cast<int>(file.size());
    const auto failed = [] {
        const char* reason = stbi_failure_reason();
        return Error{std::string("cannot read the image: ") + (reason ? reason : "unknown reason")};
    };

    block_limit = std::size_t{1} << 20;
    ImageData image;
    int channels = 0;
    image.is_float = stbi_is_hdr_from_memory(data, size) != 0;
    if (image.is_float != (usage == ImageUsage::Hdr))
        return Error{image.is_float ? "an HDR image needs the usage \"hdr\"" : "the usage \"hdr\" needs an .hdr file"};
    if (!stbi_info_from_memory(data, size, &image.width, &image.height, &channels)) return failed();
    if (image.width < 1 || image.height < 1 || image.width > kMaxImageSize || image.height > kMaxImageSize)
        return Error{"the image must have 1 to " + std::to_string(kMaxImageSize) + " pixels in each direction"};
    // The formats cannot store more pixels than this in one byte, except for tiny pictures.
    const std::size_t pixels = static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height);
    if (pixels > (std::size_t{1} << 20) + file.size() * (image.is_float ? 64 : 1100))
        return Error{"cannot read the image: the file is too short for its size in pixels"};

    // Up to 16 bit per channel, one byte per row for the PNG filter, and room for doubled buffers.
    block_limit = pixels * (image.is_float ? 16 : 8) * 2 + (std::size_t{1} << 20);
    const std::size_t bytes = pixels * (image.is_float ? 16 : 4);
    void* decoded =
        image.is_float
            ? static_cast<void*>(stbi_loadf_from_memory(data, size, &image.width, &image.height, &channels, 4))
            : stbi_load_from_memory(data, size, &image.width, &image.height, &channels, 4);
    if (!decoded) return failed();
    const std::unique_ptr<void, void (*)(void*)> owner(decoded, stbi_image_free);
    image.pixels.resize(bytes);
    std::memcpy(image.pixels.data(), decoded, bytes);
    image.usage = usage;
    return image;
}

}  // namespace maze

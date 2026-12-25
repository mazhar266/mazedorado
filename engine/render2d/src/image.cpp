#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include <cstring>
#include <memory>

#include "maze/render2d/renderer.hpp"
#include "surface.hpp"

namespace maze {

Image image_from_surface(const SDL_Surface& surface) {
    Image image;
    image.width = surface.w;
    image.height = surface.h;
    const std::size_t row = static_cast<std::size_t>(surface.w) * 4;
    image.rgba.resize(row * static_cast<std::size_t>(surface.h));
    for (int y = 0; y < surface.h; ++y) {
        std::memcpy(image.rgba.data() + row * static_cast<std::size_t>(y),
                    static_cast<const std::uint8_t*>(surface.pixels) + static_cast<std::ptrdiff_t>(y) * surface.pitch,
                    row);
    }
    return image;
}

bool valid_image(const Image& image) {
    return image.width > 0 && image.height > 0 &&
           image.rgba.size() == static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height) * 4;
}

// SDL keeps its error text per thread, and frees it by itself only for threads that SDL started.
static void free_sdl_data_at_thread_end() {
    struct Cleanup {
        ~Cleanup() { SDL_CleanupTLS(); }
    };
    static thread_local Cleanup cleanup;
    static_cast<void>(cleanup);
}

Result<Image> decode_image(const std::byte* data, std::size_t size) {
    free_sdl_data_at_thread_end();
    if (!data || size == 0) return Error{"the image file is empty"};
    SDL_IOStream* io = SDL_IOFromConstMem(data, size);
    if (!io) return Error{SDL_GetError()};
    SurfacePtr loaded(IMG_Load_IO(io, true));
    if (!loaded) return Error{std::string("cannot read the image: ") + SDL_GetError()};
    SurfacePtr rgba(SDL_ConvertSurface(loaded.get(), SDL_PIXELFORMAT_RGBA32));
    if (!rgba) return Error{std::string("cannot convert the image: ") + SDL_GetError()};
    return image_from_surface(*rgba);
}

Result<void> write_png(const Image& image, const std::string& path) {
    if (!valid_image(image)) return Error{"cannot write '" + path + "': the image has no valid size"};
    SurfacePtr surface(SDL_CreateSurfaceFrom(image.width, image.height, SDL_PIXELFORMAT_RGBA32,
                                             const_cast<std::uint8_t*>(image.rgba.data()), image.width * 4));
    if (!surface || !SDL_SavePNG(surface.get(), path.c_str())) {
        return Error{"cannot write '" + path + "': " + SDL_GetError()};
    }
    return {};
}

}  // namespace maze

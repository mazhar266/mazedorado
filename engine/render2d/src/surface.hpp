#pragma once
#include <SDL3/SDL.h>

#include <memory>

#include "maze/render2d/renderer.hpp"

namespace maze {

struct SurfaceDelete {
    void operator()(SDL_Surface* s) const { SDL_DestroySurface(s); }
};
using SurfacePtr = std::unique_ptr<SDL_Surface, SurfaceDelete>;

Image image_from_surface(const SDL_Surface& surface);   // surface must be RGBA32
bool valid_image(const Image& image);

}  // namespace maze

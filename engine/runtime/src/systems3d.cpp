#include "maze/runtime/systems3d.hpp"

#include <SDL3/SDL.h>

namespace maze {

namespace {

GraphicsInfo sdl_info(const Renderer2D& renderer) {
    GraphicsInfo info;
    auto* sdl = static_cast<SDL_Renderer*>(renderer.native());
    const char* name = sdl ? SDL_GetRendererName(sdl) : nullptr;
    if (!name) return info;
    info.backend = name;
    info.software = info.backend == SDL_SOFTWARE_RENDERER;
    SDL_GetRenderOutputSize(sdl, &info.width, &info.height);
    return info;
}

}  // namespace

Result<std::unique_ptr<Graphics3D>> create_graphics_3d(const Graphics3DConfig&) {
    return Error{"this version cannot draw 3D projects yet"};
}
bool graphics_working(const Renderer2D&) { return true; }
GraphicsInfo graphics_info(const Renderer2D& renderer) { return sdl_info(renderer); }
bool measure_graphics(Renderer2D&, bool) { return false; }
GraphicsTimings graphics_timings(const Renderer2D&) { return {}; }

}  // namespace maze

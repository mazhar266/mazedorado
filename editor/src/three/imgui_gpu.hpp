#pragma once
// Draws Dear ImGui with the graphics card, in 3D projects. In 2D projects its own backend for SDL_Renderer does it.
// An ImTextureID is what Texture::native() returns, as with SDL_Renderer.
#include <memory>

#include "maze/core/result.hpp"

struct ImDrawData;

namespace maze {
class Renderer2D;
}

namespace maze::editor {

class ImGuiGpu {
public:
    // `renderer` must be that of a 3D project. Needs a Dear ImGui context.
    static Result<std::unique_ptr<ImGuiGpu>> create(Renderer2D& renderer);
    virtual ~ImGuiGpu() = default;
    virtual void render(ImDrawData& data) = 0;  // in the overlay of the engine
};

// For tests: as if the driver stopped working in the next frame.
void lose_graphics(Renderer2D& renderer);

}  // namespace maze::editor

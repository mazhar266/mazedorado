#pragma once
// The second implementation of Renderer2D, on gpu::Device. It draws the same pictures as the one on SDL_Renderer, and
// lets other code draw into the same target with the graphics card: the 3D scene and the editor's Dear ImGui.
//
// Everything goes into a picture in memory with 8 bits per channel. present() copies it to the window, if there is one.
// So reading pixels, a hidden window and a minimised window all work the same way. Colours are mixed as they are stored
// (sRGB), as in SDL_Renderer; 2D drawing is never tone mapped.
//
// For the editor's Dear ImGui, between Engine's begin_overlay and present (Engine::set_overlay):
//
//   auto& renderer = *static_cast<GpuRenderer2D*>(engine.renderer().native());   // only in 3D projects
//   GpuTarget2D target = renderer.begin_foreign();
//   ...create and update ImGui's textures, transition nothing...
//   target.commands.begin_rendering({.colors = {{.view = {target.texture}, .load = gpu::Load::Keep}}});
//   ...pipeline for target.format with Blend::Alpha, scissor in pixels, draw; colours are not converted...
//   target.commands.end_rendering();
//
//   auto* picture = static_cast<const GpuTexture2D*>(texture.native());   // for ImTextureID: lives as long as texture
//
// native() is the same pointer for the life of the object. A texture that is destroyed before ImGui's draw data is
// used must not be in that data any more. tools/gpu_demo/overlay.cpp is a complete example of drawing ImGui.
#include <memory>

#include "maze/core/result.hpp"
#include "maze/gpu/device.hpp"
#include "maze/render2d/batch_renderer.hpp"

namespace maze {

// What Texture::native() points to, as long as the texture lives. Ready for reading in shaders; the texture of a render
// target after set_target has left it.
struct GpuTexture2D {
    gpu::Texture texture;
    TextureFilter filter = TextureFilter::Nearest;
};

// The current target, for code that draws by itself.
struct GpuTarget2D {
    gpu::CommandList& commands;
    // In state ColorTarget, usable as color target and for reading in shaders. To write linear colours, use a view with
    // `srgb_format`; the GPU then converts them.
    gpu::Texture texture;
    gpu::Format format = gpu::Format::RGBA8Unorm;
    gpu::Format srgb_format = gpu::Format::RGBA8Srgb;
    int width = 0;  // of the texture
    int height = 0;
    Rect area;  // pixels of the virtual screen. The rest of the window is black bars; other targets have none
};

// Renderer2D::native() of this implementation is a GpuRenderer2D*.
class GpuRenderer2D : public BatchRenderer2D {
public:
    virtual gpu::Device& device() const = 0;
    virtual Vec2 picture_size() const = 0;  // of the window's picture, in pixels
    // Sends what waits and ends the render pass. Then draw with own passes and Load::Keep; change the state of the
    // texture only with CommandList::transition. The next call of the 2D renderer takes over again, and expects no open
    // pass. Valid until then. Starts the frame if begin_frame was not called yet.
    virtual GpuTarget2D begin_foreign() = 0;
    // False once the graphics card stopped working. Nothing can be drawn any more, and the program should end.
    // Do not call begin_foreign then.
    virtual bool working() const = 0;

protected:
    using BatchRenderer2D::BatchRenderer2D;
};

// `screen` may be null: nothing is shown then. `window` gives the size of the picture in that case; without both it has
// the virtual size. Both must live longer than the renderer. The renderer calls begin_frame and end_frame of the device.
Result<std::unique_ptr<Renderer2D>> create_gpu_renderer_2d(gpu::Device& device, gpu::SwapChain* screen,
                                                           const RendererConfig& config,
                                                           const Window* window = nullptr);

}  // namespace maze

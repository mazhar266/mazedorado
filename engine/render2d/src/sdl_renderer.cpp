#include "sdl_renderer.hpp"

#include <cstddef>

#include "maze/core/log.hpp"
#include "maze/platform/window.hpp"
#include "surface.hpp"

namespace maze {

namespace {

bool is_software(SDL_Renderer* renderer) {
    const char* name = SDL_GetRendererName(renderer);
    return name && std::string_view(name) == SDL_SOFTWARE_RENDERER;
}

}  // namespace

// --- Resources ---------------------------------------------------------------

SdlTexture::SdlTexture(std::shared_ptr<SdlRenderer*> renderer, SDL_Texture* texture, TextureFilter filter)
    : renderer_(std::move(renderer)), texture_(texture), filter_(filter) {
    float w = 0.0f, h = 0.0f;
    SDL_GetTextureSize(texture, &w, &h);
    width_ = static_cast<int>(w);
    height_ = static_cast<int>(h);
}

SdlTexture::~SdlTexture() {
    if (!*renderer_) return;   // SDL_DestroyRenderer destroyed it
    (*renderer_)->forget(texture_);
    SDL_DestroyTexture(texture_);
}

// --- Renderer ----------------------------------------------------------------

Result<std::unique_ptr<Renderer2D>> create_renderer(Window& window, const RendererConfig& config) {
    if (config.virtual_width <= 0 || config.virtual_height <= 0) return Error{"the virtual size must be positive"};
    SDL_Renderer* sdl = SDL_CreateRenderer(window.native(), nullptr);
    if (!sdl) return Error{std::string("cannot create a renderer: ") + SDL_GetError()};
    if (!SDL_SetRenderVSync(sdl, config.vsync ? 1 : 0) && config.vsync) {
        log::debug("vsync is not available: {}", SDL_GetError());
    }
    const char* name = SDL_GetRendererName(sdl);
    log::info("renderer: {}", name ? name : "unknown");
    std::unique_ptr<Renderer2D> renderer = std::make_unique<SdlRenderer>(window, sdl, config);
    return renderer;
}

SdlRenderer::SdlRenderer(Window& window, SDL_Renderer* renderer, const RendererConfig& config)
    : BatchRenderer2D(config, is_software(renderer)), window_(window), sdl_(renderer),
      alive_(std::make_shared<SdlRenderer*>(this)) {
    SDL_SetRenderTextureAddressMode(sdl_, SDL_TEXTURE_ADDRESS_CLAMP, SDL_TEXTURE_ADDRESS_CLAMP);
    set_target(nullptr);
}

SdlRenderer::~SdlRenderer() {
    release_glyphs();
    *alive_ = nullptr;
    SDL_DestroyRenderer(sdl_);
}

Result<std::unique_ptr<Texture>> SdlRenderer::create_texture(const Image& image, TextureFilter filter) {
    if (!valid_image(image)) return Error{"the image has no valid size"};
    SDL_Texture* texture =
        SDL_CreateTexture(sdl_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, image.width, image.height);
    if (!texture) {
        return Error{std::format("cannot create a texture of {} x {}: {}", image.width, image.height, SDL_GetError())};
    }
    if (!SDL_UpdateTexture(texture, nullptr, image.rgba.data(), image.width * 4)) {
        const std::string error = SDL_GetError();
        SDL_DestroyTexture(texture);
        return Error{"cannot fill a texture: " + error};
    }
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture, filter == TextureFilter::Linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    std::unique_ptr<Texture> out = std::make_unique<SdlTexture>(alive_, texture, filter);
    return out;
}

Result<std::unique_ptr<RenderTarget>> SdlRenderer::create_target(int width, int height) {
    if (width <= 0 || height <= 0) return Error{"the size of a render target must be positive"};
    SDL_Texture* texture = SDL_CreateTexture(sdl_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, width, height);
    if (!texture)
        return Error{std::format("cannot create a render target of {} x {}: {}", width, height, SDL_GetError())};
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    std::unique_ptr<RenderTarget> out = std::make_unique<SdlRenderTarget>(alive_, texture);
    return out;
}

void SdlRenderer::forget(SDL_Texture* texture) {
    if (target_ && target_->texture().native() == texture) set_target(nullptr);
    texture_destroyed(texture);
}

Vec2 SdlRenderer::output_size() const {
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(sdl_, &w, &h);
    return {static_cast<float>(w), static_cast<float>(h)};
}

Vec2 SdlRenderer::window_size() const { return window_.size(); }

void SdlRenderer::begin_frame(Color color) {
    drop_batch();
    set_target(nullptr);
    // The bars beside the virtual screen are black.
    SDL_SetRenderClipRect(sdl_, nullptr);
    SDL_SetRenderDrawColor(sdl_, 0, 0, 0, 255);
    SDL_RenderClear(sdl_);
    set_target(nullptr);
    clear(color);
    stats() = {};
}

void SdlRenderer::set_target(RenderTarget* target) {
    flush();
    target_ = target;
    SDL_SetRenderTarget(sdl_, target ? static_cast<SDL_Texture*>(target->texture().native()) : nullptr);
    SDL_SetRenderViewport(sdl_, nullptr);
    SDL_SetRenderScale(sdl_, 1.0f, 1.0f);
    if (target) {
        SDL_SetRenderClipRect(sdl_, nullptr);
        use_pixels();
    } else {
        const ScreenRect screen = screen_rect();
        const SDL_Rect rect{screen.x, screen.y, screen.w, screen.h};
        SDL_SetRenderClipRect(sdl_, &rect);
        use_screen_units();
    }
}

void SdlRenderer::clear(Color color) {
    drop_batch();
    SDL_SetRenderDrawBlendMode(sdl_, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(sdl_, color.r, color.g, color.b, color.a);
    SDL_RenderFillRect(sdl_, nullptr);               // unlike SDL_RenderClear, keeps to the clip rectangle
}

void SdlRenderer::begin_overlay() {
    set_target(nullptr);
    SDL_SetRenderClipRect(sdl_, nullptr);
    use_pixels();
}

void SdlRenderer::draw_batch(void* texture, std::span<const BatchVertex> vertices, std::span<const int> indices) {
    // The same members in the same order.
    static_assert(sizeof(BatchVertex) == sizeof(SDL_Vertex));
    static_assert(offsetof(BatchVertex, color) == offsetof(SDL_Vertex, color));
    static_assert(offsetof(BatchVertex, uv) == offsetof(SDL_Vertex, tex_coord));
    SDL_SetRenderDrawBlendMode(sdl_, SDL_BLENDMODE_BLEND);
    if (!SDL_RenderGeometry(sdl_, static_cast<SDL_Texture*>(texture),
                            reinterpret_cast<const SDL_Vertex*>(vertices.data()), static_cast<int>(vertices.size()),
                            indices.data(), static_cast<int>(indices.size()))) {
        log::error("drawing failed: {}", SDL_GetError());
    }
}

void* SdlRenderer::create_glyph_page(int size) {
    SDL_Texture* texture = SDL_CreateTexture(sdl_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, size, size);
    if (!texture) return nullptr;
    // Transparent white, so that scaled glyphs get no dark edge.
    const std::vector<std::uint32_t> empty(static_cast<std::size_t>(size) * static_cast<std::size_t>(size),
                                           0x00FFFFFFu);
    SDL_UpdateTexture(texture, nullptr, empty.data(), size * 4);
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
    return texture;
}

bool SdlRenderer::update_glyph_page(void* page, int x, int y, int width, int height, const void* bgra, int row_bytes) {
    const SDL_Rect rect{x, y, width, height};
    return SDL_UpdateTexture(static_cast<SDL_Texture*>(page), &rect, bgra, row_bytes);
}

void SdlRenderer::destroy_glyph_page(void* page) { SDL_DestroyTexture(static_cast<SDL_Texture*>(page)); }

void SdlRenderer::present() {
    if (target_) set_target(nullptr);
    flush();
    SDL_RenderPresent(sdl_);
}

Result<Image> SdlRenderer::read_pixels() {
    flush();
    SurfacePtr surface(SDL_RenderReadPixels(sdl_, nullptr));
    if (surface) surface.reset(SDL_ConvertSurface(surface.get(), SDL_PIXELFORMAT_RGBA32));
    if (!surface) return Error{std::string("cannot read the picture: ") + SDL_GetError()};
    Image image = image_from_surface(*surface);
    if (!target_) {
        for (std::size_t i = 3; i < image.rgba.size(); i += 4)
            image.rgba[i] = 255;   // undefined for windows
    }
    return image;
}

}  // namespace maze

#pragma once
// Renderer2D on SDL_Renderer.
#include <SDL3/SDL.h>

#include <memory>
#include <vector>

#include "maze/render2d/batch_renderer.hpp"

namespace maze {

class SdlRenderer;

class SdlTexture final : public BatchTexture {
public:
    // `renderer` points to nullptr once the renderer is gone, so that both can be destroyed in any order.
    SdlTexture(std::shared_ptr<SdlRenderer*> renderer, SDL_Texture* texture, TextureFilter filter);
    ~SdlTexture() override;
    SdlTexture(const SdlTexture&) = delete;
    SdlTexture& operator=(const SdlTexture&) = delete;
    int width() const override { return width_; }
    int height() const override { return height_; }
    void* native() const override { return texture_; }
    TextureFilter filter() const override { return filter_; }

private:
    std::shared_ptr<SdlRenderer*> renderer_;
    SDL_Texture* texture_;
    int width_ = 0;
    int height_ = 0;
    TextureFilter filter_;
};

class SdlRenderTarget final : public RenderTarget {
public:
    SdlRenderTarget(std::shared_ptr<SdlRenderer*> renderer, SDL_Texture* texture)
        : texture_(std::move(renderer), texture, TextureFilter::Nearest) {}
    const Texture& texture() const override { return texture_; }

private:
    SdlTexture texture_;
};

class SdlRenderer final : public BatchRenderer2D {
public:
    SdlRenderer(Window& window, SDL_Renderer* renderer, const RendererConfig& config);
    ~SdlRenderer() override;

    Result<std::unique_ptr<Texture>> create_texture(const Image& image, TextureFilter filter) override;
    Result<std::unique_ptr<RenderTarget>> create_target(int width, int height) override;

    void begin_frame(Color clear) override;
    void set_target(RenderTarget* target) override;
    void clear(Color color) override;
    void begin_overlay() override;
    void present() override;
    Result<Image> read_pixels() override;
    void* native() const override { return sdl_; }

    void forget(SDL_Texture* texture);  // it is about to be destroyed

protected:
    Vec2 output_size() const override;
    Vec2 window_size() const override;
    void draw_batch(void* texture, std::span<const BatchVertex> vertices, std::span<const int> indices) override;
    void* create_glyph_page(int size) override;
    bool update_glyph_page(void* page, int x, int y, int width, int height, const void* bgra, int row_bytes) override;
    void destroy_glyph_page(void* page) override;

private:
    Window& window_;
    SDL_Renderer* sdl_;
    std::shared_ptr<SdlRenderer*> alive_;
    RenderTarget* target_ = nullptr;
};

}  // namespace maze

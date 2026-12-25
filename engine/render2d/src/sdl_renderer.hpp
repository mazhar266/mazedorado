#pragma once
// Renderer2D on SDL_Renderer. Positions are transformed here, so a new view does not end a batch.
#include <SDL3/SDL.h>

#include <memory>
#include <vector>

#include "affine.hpp"
#include "font.hpp"
#include "maze/render2d/renderer.hpp"
#include "shared.hpp"

namespace maze {

class SdlTexture final : public Texture {
public:
    SdlTexture(std::shared_ptr<RendererShared> shared, SDL_Texture* texture, TextureFilter filter);
    ~SdlTexture() override;
    SdlTexture(const SdlTexture&) = delete;
    SdlTexture& operator=(const SdlTexture&) = delete;
    int width() const override { return width_; }
    int height() const override { return height_; }
    void* native() const override { return texture_; }
    TextureFilter filter() const { return filter_; }

private:
    std::shared_ptr<RendererShared> shared_;
    SDL_Texture* texture_;
    int width_ = 0;
    int height_ = 0;
    TextureFilter filter_;
};

class SdlRenderTarget final : public RenderTarget {
public:
    SdlRenderTarget(std::shared_ptr<RendererShared> shared, SDL_Texture* texture)
        : texture_(std::move(shared), texture, TextureFilter::Nearest) {}
    const Texture& texture() const override { return texture_; }

private:
    SdlTexture texture_;
};

// Glyph pictures of all fonts, packed in rows on a few large textures.
class GlyphAtlas {
public:
    struct Slot {
        SDL_Texture* texture = nullptr;
        Rect region;
    };
    ~GlyphAtlas() { clear(); }
    // An empty slot (no texture) when all pages are full.
    Slot add(SDL_Renderer* renderer, const SDL_Surface& picture);
    void clear();
    static constexpr int kPageSize = 1024;

private:
    struct Page {
        SDL_Texture* texture = nullptr;
        int x = 0, y = 0, row = 0;
    };
    std::vector<Page> pages_;
};

class SdlRenderer final : public Renderer2D {
public:
    SdlRenderer(Window& window, SDL_Renderer* renderer, const RendererConfig& config);
    ~SdlRenderer() override;
    SdlRenderer(const SdlRenderer&) = delete;
    SdlRenderer& operator=(const SdlRenderer&) = delete;

    Result<std::unique_ptr<Texture>> create_texture(const Image& image, TextureFilter filter) override;
    Result<std::unique_ptr<RenderTarget>> create_target(int width, int height) override;
    Result<std::unique_ptr<Font>> create_font(std::vector<std::byte> file) override;

    void begin_frame(Color clear) override;
    void set_target(RenderTarget* target) override;
    void clear(Color color) override;
    void set_view(const CameraView& view) override;
    void set_screen_space() override;
    void begin_overlay() override;
    void flush() override;
    void present() override;

    void draw_sprite(const SpriteDraw& sprite) override;
    void draw_text(const TextDraw& text) override;
    void fill_rect(const Rect& rect, float rotation, Color color) override;
    void outline_rect(const Rect& rect, float rotation, Color color) override;
    void fill_circle(Vec2 center, float radius, Color color) override;
    void outline_circle(Vec2 center, float radius, Color color) override;
    void draw_line(Vec2 from, Vec2 to, Color color) override;

    Vec2 measure_text(const Font& font, std::string_view text, float size, float wrap_width) override;
    Vec2 virtual_size() const override { return virtual_size_; }
    Rect screen_rect_in_window() const override;
    RenderStats& stats() override { return stats_; }
    Result<Image> read_pixels() override;
    void* native() const override { return sdl_; }

    void texture_destroyed(SDL_Texture* texture);

private:
    struct ScreenRect {
        SDL_Rect rect{};
        float scale = 1.0f;          // pixels per screen unit
    };
    ScreenRect screen_rect() const;  // of the virtual screen, in window pixels
    void use_texture(SDL_Texture* texture);
    void add_vertex(Vec2 pixel, SDL_FColor color, SDL_FPoint uv);
    void add_quad(SDL_Texture* texture, const Vec2 (&corners)[4], const SDL_FPoint (&uv)[4], Color color);
    void add_ring(const std::vector<Vec2>& outer, const std::vector<Vec2>& inner, Color color);
    std::vector<Vec2> circle_points(Vec2 center, float radius) const;
    float pixels_per_unit() const;
    float line_width() const;        // in the current units
    const Glyph* glyph(FontFile& font, FontFace& face, std::uint32_t index, bool hinted, int shift);

    Window& window_;
    SDL_Renderer* sdl_;
    std::shared_ptr<RendererShared> shared_;
    GlyphAtlas atlas_;
    Vec2 virtual_size_;
    bool software_ = false;

    RenderTarget* target_ = nullptr;
    Affine base_;                    // screen units to pixels of the target
    Affine transform_;               // current units to pixels
    float screen_scale_ = 1.0f;

    SDL_Texture* batch_texture_ = nullptr;
    std::vector<SDL_Vertex> vertices_;
    std::vector<int> indices_;
    RenderStats stats_;
};

}  // namespace maze

#pragma once
// What all implementations of Renderer2D share: geometry, views, batches, fonts and text. Positions are transformed
// here, so a new view does not end a batch. An implementation only creates textures and draws triangles in pixels.
// Not for game code: it uses Renderer2D.
#include <cstddef>
#include <memory>
#include <span>

#include "maze/render2d/renderer.hpp"

namespace maze {

struct BatchVertex {
    Vec2 position;  // pixels of the target
    float color[4];
    Vec2 uv;
};

class BatchTexture : public Texture {
public:
    virtual TextureFilter filter() const = 0;
};

class BatchRenderer2D : public Renderer2D {
public:
    ~BatchRenderer2D() override;
    BatchRenderer2D(const BatchRenderer2D&) = delete;
    BatchRenderer2D& operator=(const BatchRenderer2D&) = delete;

    Result<std::unique_ptr<Font>> create_font(std::vector<std::byte> file) override;
    void set_view(const CameraView& view) override;
    void set_screen_space() override;
    void flush() override;

    void draw_sprite(const SpriteDraw& sprite) override;
    void draw_text(const TextDraw& text) override;
    void fill_rect(const Rect& rect, float rotation, Color color) override;
    void outline_rect(const Rect& rect, float rotation, Color color) override;
    void fill_circle(Vec2 center, float radius, Color color) override;
    void outline_circle(Vec2 center, float radius, Color color) override;
    void draw_line(Vec2 from, Vec2 to, Color color) override;

    Vec2 measure_text(const Font& font, std::string_view text, float size, float wrap_width) override;
    Vec2 virtual_size() const override;
    Rect screen_rect_in_window() const override;
    RenderStats& stats() override;

protected:
    // `whole_pixels`: the implementation cuts off fractions of positions, as SDL's software renderer does. Positions
    // and texture coordinates are then rounded, so that the picture is nearly that of a GPU.
    BatchRenderer2D(const RendererConfig& config, bool whole_pixels);

    // --- What an implementation provides. A texture is what its Texture::native() returns.

    virtual Vec2 output_size() const = 0;  // of the window's picture in pixels; 0 while minimised
    virtual Vec2 window_size() const = 0;  // in window coordinates
    // Triangles with alpha blending. `texture` is nullptr for plain colours.
    virtual void draw_batch(void* texture, std::span<const BatchVertex> vertices, std::span<const int> indices) = 0;
    // Square texture for pictures of glyphs, 4 bytes per pixel in the order b, g, r, a, linear filter, filled with
    // transparent white. nullptr if there is no memory.
    virtual void* create_glyph_page(int size) = 0;
    virtual bool update_glyph_page(void* page, int x, int y, int width, int height, const void* bgra,
                                   int row_bytes) = 0;
    virtual void destroy_glyph_page(void* page) = 0;

    // --- What an implementation uses.

    struct ScreenRect {
        int x = 0, y = 0, w = 0, h = 0;
        float scale = 1.0f;  // pixels per screen unit
    };
    ScreenRect screen_rect() const;  // of the virtual screen, in pixels of the window's picture
    // Following positions are screen units of the window, or pixels of the target.
    void use_screen_units();
    void use_pixels();
    void drop_batch();  // forgets what waits
    void texture_destroyed(const void* texture);  // before a texture ends: sends what waits for it
    // In the destructor of the implementation, while the functions above still work.
    void release_glyphs();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze

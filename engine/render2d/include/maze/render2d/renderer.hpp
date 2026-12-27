#pragma once
// Drawing interface. Engine and game code never call SDL drawing functions. Main thread only.
// The renderer draws in call order and joins neighbouring calls that use the same texture into one batch;
// sorting and culling are done by render_scene.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "maze/core/math.hpp"
#include "maze/core/result.hpp"

namespace maze {

class Window;

// Pixels in memory, 4 bytes per pixel (r, g, b, a), rows from top to bottom.
struct Image {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
};

enum class TextureFilter { Nearest, Linear };

class Texture {
public:
    virtual ~Texture() = default;
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual void* native() const = 0;      // SDL_Texture*, for the editor's ImGui panels only
};

class RenderTarget {
public:
    virtual ~RenderTarget() = default;
    virtual const Texture& texture() const = 0;
};

// Font file, any size. Glyphs are cached by the renderer per size. The asset option "fallbacks" names more fonts
// for characters that this one does not have.
class Font {
public:
    virtual ~Font() = default;
};

// What part of the world is visible.
struct CameraView {
    Vec2 center;
    float zoom = 1.0f;                     // 2 shows everything twice as large
    float rotation = 0.0f;                 // degrees
    Vec2 viewport{1280.0f, 720.0f};        // size of the output in screen units

    Vec2 world_to_screen(Vec2 world) const;
    Vec2 screen_to_world(Vec2 screen) const;
    Rect visible_bounds() const;           // smallest upright world rectangle around the view
};

struct SpriteDraw {
    const Texture* texture = nullptr;
    Rect region;                           // pixels in the texture; empty: all of it
    Vec2 position;                         // where the pivot goes
    Vec2 size;
    Vec2 pivot{0.5f, 0.5f};                // 0..1 inside the sprite; also the centre of rotation
    float rotation = 0.0f;                 // degrees
    bool flip_x = false;
    bool flip_y = false;
    Color color;                           // multiplied with the texture
};

// Reading direction of a paragraph. It decides the order of mixed text and the edge at which lines start.
enum class TextDirection { Auto, Ltr, Rtl };   // Auto: from the first letter that has a direction
// Place of the lines within wrap_width, or within the longest line if that is 0. Start: the left edge for
// paragraphs read from the left, the right edge for the others.
enum class TextAlign { Start, Left, Center, Right };

struct TextDraw {
    const Font* font = nullptr;
    std::string_view text;                 // UTF-8, '\n' starts a new line
    float size = 16.0f;                    // font height
    Vec2 position;
    Vec2 pivot;
    float rotation = 0.0f;
    Vec2 scale{1.0f, 1.0f};
    float wrap_width = 0.0f;               // 0: no wrapping
    Color color;
    TextDirection direction = TextDirection::Auto;
    TextAlign align = TextAlign::Start;
};

struct RenderStats {
    int draw_calls = 0;                    // batches sent to the GPU
    int sprites = 0;                       // quads drawn, glyphs included
    int culled = 0;                        // filled in by render_scene
};

// What happens when the window has another shape than the screen.
enum class ScreenFit {
    Bars,                                  // black bars; the screen always has the same size in screen units
    Expand,                                // the screen fills the window and has more units on the longer side
};

struct RendererConfig {
    int virtual_width = 1280;              // size of the screen in screen units, scaled to the window
    int virtual_height = 720;
    bool vsync = true;
    ScreenFit fit = ScreenFit::Bars;
};

class Renderer2D {
public:
    virtual ~Renderer2D() = default;

    virtual Result<std::unique_ptr<Texture>> create_texture(const Image& image, TextureFilter filter) = 0;
    virtual Result<std::unique_ptr<RenderTarget>> create_target(int width, int height) = 0;
    // Keeps its own copy of the bytes.
    virtual Result<std::unique_ptr<Font>> create_font(std::vector<std::byte> file) = 0;

    // begin_frame clears the window and selects it as target, in screen space.
    virtual void begin_frame(Color clear) = 0;
    // nullptr: the window, with the virtual size. A target uses its own pixel size. Resets to screen space.
    virtual void set_target(RenderTarget* target) = 0;
    virtual void clear(Color color) = 0;                 // the current target
    virtual void set_view(const CameraView& view) = 0;   // following positions are world positions
    virtual void set_screen_space() = 0;                 // following positions are screen units
    virtual void begin_overlay() = 0;                    // the window in real pixels, for editor UI
    virtual void flush() = 0;                            // send waiting batches, before foreign drawing code
    virtual void present() = 0;                          // flush and show the frame

    virtual void draw_sprite(const SpriteDraw& sprite) = 0;
    virtual void draw_text(const TextDraw& text) = 0;
    virtual void fill_rect(const Rect& rect, float rotation, Color color) = 0;      // rotated about its centre
    virtual void outline_rect(const Rect& rect, float rotation, Color color) = 0;
    virtual void fill_circle(Vec2 center, float radius, Color color) = 0;
    virtual void outline_circle(Vec2 center, float radius, Color color) = 0;
    virtual void draw_line(Vec2 from, Vec2 to, Color color) = 0;

    virtual Vec2 measure_text(const Font& font, std::string_view text, float size, float wrap_width) = 0;
    virtual Vec2 virtual_size() const = 0;               // now; only ScreenFit::Expand changes it
    // Where the virtual screen is inside the window, in window coordinates. For the mouse mapping.
    virtual Rect screen_rect_in_window() const = 0;

    virtual RenderStats& stats() = 0;                    // since begin_frame
    virtual Result<Image> read_pixels() = 0;             // current target, call before present
    virtual void* native() const = 0;                    // SDL_Renderer*, for the editor's ImGui backend only
};

Result<std::unique_ptr<Renderer2D>> create_renderer(Window& window, const RendererConfig& config);

Result<Image> decode_image(const std::byte* data, std::size_t size);   // any thread
Result<void> write_png(const Image& image, const std::string& path);

}  // namespace maze

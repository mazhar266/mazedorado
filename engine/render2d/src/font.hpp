#pragma once
// Fonts and text layout. Glyph pictures live in the renderer's GlyphAtlas.
#include <SDL3_ttf/SDL_ttf.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "maze/render2d/renderer.hpp"

namespace maze {

struct RendererShared;

// A glyph's picture in the atlas. Without a picture (a space), `region` is empty.
struct Glyph {
    SDL_Texture* texture = nullptr;
    Rect region;
    Vec2 offset;                 // from the pen position on the baseline to the top left corner, in pixels
};

struct PlacedGlyph {
    std::uint32_t codepoint = 0;
    Vec2 pen;                    // on the baseline, from the top left corner of the text
};

struct TextLayout {
    std::vector<PlacedGlyph> glyphs;
    Vec2 size;
};

// The font at one size in pixels.
struct FontFace {
    struct Close {
        void operator()(TTF_Font* f) const { TTF_CloseFont(f); }
    };
    std::unique_ptr<TTF_Font, Close> ttf;
    float size = 0.0f;
    std::uint64_t last_used = 0;
    std::unordered_map<std::uint32_t, float> advances;
    std::unordered_map<std::uint32_t, Glyph> glyphs;

    float advance(std::uint32_t codepoint);
};

class FontFile final : public Font {
public:
    FontFile(std::shared_ptr<RendererShared> shared, std::vector<std::byte> file);
    ~FontFile() override;

    // The face for a size, made when needed; nullptr when it cannot be opened. Valid until the next call.
    FontFace* face(float size);
    TextLayout layout(std::string_view text, float size, float wrap_width);
    void forget_glyphs();

    static constexpr float kMinSize = 1.0f;
    static constexpr float kMaxSize = 256.0f;    // larger text is scaled up

private:
    std::shared_ptr<RendererShared> shared_;     // keeps SDL_ttf running
    std::vector<std::byte> file_;
    std::map<int, FontFace> faces_;              // key: size in 1/64 pixel
    std::uint64_t clock_ = 0;
};

// Works without a renderer. Fonts of another Renderer2D implementation get an estimate.
Vec2 measure_font_text(const Font& font, std::string_view text, float size, float wrap_width);

}  // namespace maze

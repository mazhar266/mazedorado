#pragma once
// Fonts and text layout. Glyph pictures live in textures of the renderer.
#include <SDL3_ttf/SDL_ttf.h>
#include <hb.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "maze/assets/asset_manager.hpp"
#include "maze/render2d/renderer.hpp"

namespace maze {

struct RendererShared;

// A glyph's picture in the atlas. Without a picture (a space), `texture` is empty.
struct Glyph {
    void* texture = nullptr;  // as in Texture::native()
    Rect region;
    Vec2 offset;  // from the pen position on the baseline to the top left corner, in pixels
};

struct PlacedGlyph {
    std::uint32_t index = 0;   // in the font file, not a character
    std::uint16_t font = 0;    // in FontFile::fonts()
    bool hinted = false;       // see FontFace
    std::uint32_t source = 0;  // first byte of the text that it stands for
    Vec2 pen;                  // on the baseline, from the top left corner of the text
};

struct TextLayout {
    std::vector<PlacedGlyph> glyphs;  // line by line, from left to right
    Vec2 size;  // as wide as the longest line, or as wrap_width when that places a line further to the right
    int lines = 0;
};

// The font at one size in pixels. Letters that stand alone (Latin, Greek, Han, ...) are fitted to whole pixels.
// Scripts whose letters join, such as Arabic and Bengali, are not, because their parts would not meet any more.
struct FontFace {
    struct Close {
        void operator()(TTF_Font* f) const { TTF_CloseFont(f); }
    };
    std::unique_ptr<TTF_Font, Close> hinted;
    std::unique_ptr<TTF_Font, Close> exact;  // opened when needed, kFine times as large
    int fine = 1;
    float size = 0.0f;
    std::uint64_t last_used = 0;
    std::unordered_map<std::uint32_t, float> advances;  // hinted, by character
    std::unordered_map<std::uint32_t, Glyph> hinted_glyphs, exact_glyphs;  // exact: by index * kFine + shift

    // Small glyphs of joined scripts are drawn on quarters of a pixel, or gaps would show between them. Not every
    // driver can move a picture by less than a pixel, so there is a picture for each quarter.
    static constexpr int kFine = 4;
    static constexpr float kLargestFine = 64.0f;  // in pixels; larger ones overlap enough

    float advance(std::uint32_t codepoint);
};

class FontFile final : public Font {
public:
    FontFile(std::shared_ptr<RendererShared> shared, std::vector<std::byte> file);
    ~FontFile() override;
    FontFile(const FontFile&) = delete;
    FontFile& operator=(const FontFile&) = delete;

    // The face for a size, made when needed; nullptr when it cannot be opened. Valid until the next call.
    FontFace* face(float size);
    void forget_glyphs();
    // Picture and its offset from the pen; nullptr for glyphs without one.
    struct Picture {
        struct Destroy {
            void operator()(SDL_Surface* s) const { SDL_DestroySurface(s); }
        };
        std::unique_ptr<SDL_Surface, Destroy> surface;
        Vec2 offset;
    };
    // `shift`: to the right in 1/kFine pixel, only for small glyphs that are not hinted.
    Picture picture(FontFace& face, std::uint32_t index, bool hinted, int shift = 0) const;
    Picture outline_picture(TTF_Font* font, float size, std::uint32_t index) const;

    // Fonts for characters that this one does not have, tried in order. Their own fallbacks are not used.
    void set_fallbacks(std::vector<AssetHandle<Font>> fallbacks);
    bool fallbacks_loading() const;
    // This font and the fallbacks that are ready.
    const std::vector<FontFile*>& fonts() const { return fonts_; }

    // Kept in a cache, so it is cheap to ask for the same text in every frame. Updates fonts().
    std::shared_ptr<const TextLayout> layout(std::string_view text, float size, float wrap_width,
                                             TextDirection direction = TextDirection::Auto,
                                             TextAlign align = TextAlign::Start);
    std::size_t cached_layouts() const { return layouts_.size(); }

    // For the layout.
    hb_font_t* shaper() const { return shaper_.get(); }  // positions in font units
    float units_per_em() const { return units_per_em_; }
    bool has(std::uint32_t codepoint) const;
    std::uint32_t character_of(std::uint32_t glyph) const;  // 0: not directly the glyph of a character

    static constexpr float kMinSize = 1.0f;
    static constexpr float kMaxSize = 256.0f;  // larger text is scaled up

private:
    struct LayoutKeyView {
        std::string_view text;
        float size = 0.0f, wrap_width = 0.0f;
        TextDirection direction = TextDirection::Auto;
        TextAlign align = TextAlign::Start;
        bool operator==(const LayoutKeyView&) const = default;
    };
    struct LayoutKey {
        std::string text;
        float size = 0.0f, wrap_width = 0.0f;
        TextDirection direction = TextDirection::Auto;
        TextAlign align = TextAlign::Start;
        operator LayoutKeyView() const { return {text, size, wrap_width, direction, align}; }
    };
    struct LayoutHash {
        using is_transparent = void;
        std::size_t operator()(const LayoutKeyView& k) const;
    };
    struct LayoutEqual {
        using is_transparent = void;
        bool operator()(const LayoutKeyView& a, const LayoutKeyView& b) const { return a == b; }
    };
    struct CachedLayout {
        std::shared_ptr<const TextLayout> layout;
        std::uint64_t last_used = 0;
    };
    void refresh_fonts();
    void trim_layouts();

    struct HbDelete {
        void operator()(hb_font_t* f) const { hb_font_destroy(f); }
    };
    std::shared_ptr<RendererShared> shared_;  // keeps SDL_ttf running
    std::vector<std::byte> file_;
    std::map<int, FontFace> faces_;  // key: size in 1/64 pixel
    std::uint64_t clock_ = 0;

    std::unique_ptr<hb_font_t, HbDelete> shaper_;
    float units_per_em_ = 1000.0f;
    std::unordered_map<std::uint32_t, std::uint32_t> characters_;  // glyph to character

    std::vector<AssetHandle<Font>> fallbacks_;
    std::vector<const void*> fallback_objects_;
    std::vector<std::uint32_t> fallback_versions_;  // what fonts_ was made from
    std::vector<FontFile*> fonts_;

    std::unordered_map<LayoutKey, CachedLayout, LayoutHash, LayoutEqual> layouts_;
    std::size_t cached_glyphs_ = 0;
    std::uint64_t layout_clock_ = 0;
};

// Without the cache. `fonts` starts with the main font.
TextLayout lay_out_text(const std::vector<FontFile*>& fonts, std::string_view text, float size, float wrap_width,
                        TextDirection direction, TextAlign align = TextAlign::Start);

// Works without a renderer. Fonts of another Renderer2D implementation get an estimate.
Vec2 measure_font_text(const Font& font, std::string_view text, float size, float wrap_width,
                       TextDirection direction = TextDirection::Auto, TextAlign align = TextAlign::Start);
// True while a fallback font is not there yet.
bool font_is_loading(const Font& font);

}  // namespace maze

#include "font.hpp"

#include <algorithm>
#include <cmath>

#include "maze/core/log.hpp"
#include "shared.hpp"

namespace maze {

namespace {
constexpr std::size_t kMaxFaces = 24;   // sizes kept per font
}

float FontFace::advance(std::uint32_t codepoint) {
    if (const auto it = advances.find(codepoint); it != advances.end()) return it->second;
    int value = 0;
    if (!TTF_GetGlyphMetrics(ttf.get(), codepoint, nullptr, nullptr, nullptr, nullptr, &value)) value = 0;
    return advances[codepoint] = static_cast<float>(value);
}

FontFile::FontFile(std::shared_ptr<RendererShared> shared, std::vector<std::byte> file)
    : shared_(std::move(shared)), file_(std::move(file)) {
    shared_->fonts.insert(this);
}

FontFile::~FontFile() { shared_->fonts.erase(this); }

void FontFile::forget_glyphs() {
    for (auto& [key, face] : faces_)
        face.glyphs.clear();
}

FontFace* FontFile::face(float size) {
    size = std::clamp(size, kMinSize, kMaxSize);
    const int key = static_cast<int>(std::lround(size * 64.0f));
    auto it = faces_.find(key);
    if (it == faces_.end()) {
        if (faces_.size() >= kMaxFaces) {
            // Glyph pictures of a dropped size stay in the atlas until the atlas is emptied.
            const auto oldest = std::min_element(faces_.begin(), faces_.end(), [](const auto& a, const auto& b) {
                return a.second.last_used < b.second.last_used;
            });
            faces_.erase(oldest);
        }
        SDL_IOStream* io = SDL_IOFromConstMem(file_.data(), file_.size());
        TTF_Font* font = io ? TTF_OpenFontIO(io, true, static_cast<float>(key) / 64.0f) : nullptr;
        if (!font) return nullptr;
        // Light hinting does not change widths, so text has the same shape at every zoom.
        TTF_SetFontHinting(font, TTF_HINTING_LIGHT);
        it = faces_.emplace(key, FontFace{}).first;
        it->second.ttf.reset(font);
        it->second.size = static_cast<float>(key) / 64.0f;
    }
    it->second.last_used = ++clock_;
    return &it->second;
}

TextLayout FontFile::layout(std::string_view text, float size, float wrap_width) {
    TextLayout out;
    if (!(size > 0.0f) || text.empty()) return out;
    FontFace* f = face(size);
    if (!f) return out;
    const float scale = size / f->size;
    const float limit = wrap_width > 0.0f ? wrap_width / scale : 0.0f;
    const float ascent = static_cast<float>(TTF_GetFontAscent(f->ttf.get()));
    const float line_step = static_cast<float>(TTF_GetFontLineSkip(f->ttf.get()));

    float pen = 0.0f;          // x of the next glyph
    float baseline = ascent;
    float width = 0.0f;        // longest line
    float ink = 0.0f;          // end of the last glyph in this line that is not a space
    std::size_t line_start = 0;
    std::size_t word_start = 0;      // first glyph after the last space of this line
    float ink_before_word = 0.0f;
    std::uint32_t previous = 0;

    const auto end_line = [&](float line_width) {
        width = std::max(width, line_width);
        baseline += line_step;
    };

    const char* p = text.data();
    std::size_t left = text.size();
    while (left > 0) {
        std::uint32_t c = SDL_StepUTF8(&p, &left);
        if (c == 0) break;
        if (c == '\r') continue;
        if (c == '\n') {
            end_line(pen);
            pen = ink = ink_before_word = 0.0f;
            line_start = word_start = out.glyphs.size();
            previous = 0;
            continue;
        }
        const bool tab = c == '\t';
        if (tab) c = ' ';
        if (!TTF_FontHasGlyph(f->ttf.get(), c)) c = TTF_FontHasGlyph(f->ttf.get(), 0xFFFD) ? 0xFFFD : '?';
        if (previous) {
            int kerning = 0;
            if (TTF_GetGlyphKerning(f->ttf.get(), previous, c, &kerning)) pen += static_cast<float>(kerning);
        }
        previous = c;
        const float advance = f->advance(c) * (tab ? 4.0f : 1.0f);

        if (c == ' ') {
            // Spaces that do not fit stay at the end of the line and do not count for its width.
            pen += advance;
            word_start = out.glyphs.size();
            ink_before_word = ink;
            continue;
        }
        if (limit > 0.0f && pen + advance > limit && out.glyphs.size() > line_start) {
            if (word_start > line_start) {
                // Move the unfinished word to the next line.
                end_line(ink_before_word);
                const float shift = word_start < out.glyphs.size() ? out.glyphs[word_start].pen.x : pen;
                for (std::size_t i = word_start; i < out.glyphs.size(); ++i) {
                    out.glyphs[i].pen = {out.glyphs[i].pen.x - shift, baseline};
                }
                pen -= shift;
            } else {
                end_line(ink);           // one word that is longer than the line
                pen = 0.0f;
                word_start = out.glyphs.size();
            }
            line_start = word_start;
            ink = pen;
            ink_before_word = 0.0f;
        }
        out.glyphs.push_back({c, {pen, baseline}});
        pen += advance;
        ink = pen;
    }
    width = std::max(width, limit > 0.0f ? ink : pen);
    out.size = Vec2{width, baseline - ascent + static_cast<float>(TTF_GetFontHeight(f->ttf.get()))} * scale;
    for (PlacedGlyph& g : out.glyphs)
        g.pen = g.pen * scale;
    return out;
}

Vec2 measure_font_text(const Font& font, std::string_view text, float size, float wrap_width) {
    // The cache of sizes changes, the font itself does not.
    if (auto* file = dynamic_cast<FontFile*>(const_cast<Font*>(&font)))
        return file->layout(text, size, wrap_width).size;
    const auto lines = 1 + std::count(text.begin(), text.end(), '\n');
    return {static_cast<float>(text.size()) * size * 0.5f, static_cast<float>(lines) * size};
}

}  // namespace maze

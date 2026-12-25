// From UTF-8 to placed glyphs, one paragraph at a time:
//   characters -> where lines may break -> direction, script and font of every character -> shaping of runs with
//   one direction, script and font -> lines that fit -> glyphs of each line in the order in which they are seen.
#include <SheenBidi/SheenBidi.h>
#include <linebreak.h>

#include <algorithm>
#include <cmath>
#include <optional>

#include "font.hpp"
#include "maze/render2d/text.hpp"
#include "utf8.hpp"

namespace maze {

namespace {

struct BufferDelete {
    void operator()(hb_buffer_t* b) const { hb_buffer_destroy(b); }
};
struct AlgorithmDelete {
    void operator()(SBAlgorithmRef a) const { SBAlgorithmRelease(a); }
};
struct ParagraphDelete {
    void operator()(SBParagraphRef p) const { SBParagraphRelease(p); }
};
struct LineDelete {
    void operator()(SBLineRef l) const { SBLineRelease(l); }
};
template <class Ref, class Delete> using Owned = std::unique_ptr<std::remove_pointer_t<Ref>, Delete>;

constexpr std::uint32_t kReplacement = 0xFFFD;
constexpr std::uint32_t kInvisible = 0x200B;

bool in(std::uint32_t c, std::uint32_t first, std::uint32_t last) { return c >= first && c <= last; }

bool ends_line(std::uint32_t c) { return in(c, 0x0A, 0x0C) || c == 0x85 || c == 0x2028 || c == 0x2029; }

// Spaces that vanish at the end of a line. Not the ones that forbid a break.
bool is_space(std::uint32_t c) {
    return c == ' ' || c == 0x1680 || (in(c, 0x2000, 0x200A) && c != 0x2007) || c == 0x205F || c == 0x3000;
}

// Characters that change others but show nothing themselves, so a font need not have them.
bool is_ignorable(std::uint32_t c) {
    return c == 0xAD || c == 0x034F || c == 0x061C || in(c, 0x115F, 0x1160) || in(c, 0x17B4, 0x17B5) ||
           in(c, 0x180B, 0x180F) || in(c, 0x200B, 0x200F) || in(c, 0x202A, 0x202E) || in(c, 0x2060, 0x206F) ||
           c == 0x3164 || in(c, 0xFE00, 0xFE0F) || c == 0xFEFF || c == 0xFFA0 || in(c, 0xE0000, 0xE0FFF);
}

// Letters written from right to left, and characters that control the direction.
bool needs_bidi(std::uint32_t c) {
    return in(c, 0x0590, 0x08FF) || c == 0x200F || in(c, 0x202A, 0x202E) || in(c, 0x2066, 0x2069) ||
           in(c, 0xFB1D, 0xFDFF) || in(c, 0xFE70, 0xFEFC) || in(c, 0x10800, 0x10FFF) || in(c, 0x1E800, 0x1EFFF);
}

bool is_shared(hb_script_t s) { return s == HB_SCRIPT_COMMON || s == HB_SCRIPT_INHERITED || s == HB_SCRIPT_UNKNOWN; }

// Letters of these scripts stand alone, so each can be moved to a whole pixel.
bool stands_alone(hb_script_t s) {
    switch (s) {
    case HB_SCRIPT_LATIN:
    case HB_SCRIPT_GREEK:
    case HB_SCRIPT_CYRILLIC:
    case HB_SCRIPT_ARMENIAN:
    case HB_SCRIPT_GEORGIAN:
    case HB_SCRIPT_HEBREW:
    case HB_SCRIPT_HAN:
    case HB_SCRIPT_HIRAGANA:
    case HB_SCRIPT_KATAKANA:
    case HB_SCRIPT_BOPOMOFO:
    case HB_SCRIPT_HANGUL: return true;
    default: return is_shared(s);
    }
}

bool covers(const FontFile& font, std::uint32_t c) {
    if (font.has(c) || is_ignorable(c)) return true;
    hb_codepoint_t a = 0, b = 0;
    if (!hb_unicode_decompose(hb_unicode_funcs_get_default(), c, &a, &b)) return false;
    return covers(font, a) && (b == 0 || covers(font, b));
}

// True when the font can show all characters that belong together, also as one ready-made letter.
bool covers(const FontFile& font, const std::uint32_t* c, std::size_t count) {
    std::uint32_t base = c[0];
    bool pending = !covers(font, base);
    for (std::size_t i = 1; i < count; ++i) {
        hb_codepoint_t both = 0;
        if (hb_unicode_compose(hb_unicode_funcs_get_default(), base, c[i], &both) && covers(font, both)) {
            base = both;
            pending = false;
        } else if (pending || !covers(font, c[i])) {
            return false;
        }
    }
    return !pending;
}

class LayoutMaker {
public:
    LayoutMaker(const std::vector<FontFile*>& fonts, float size, float wrap_width, TextDirection direction,
                TextAlign align)
        : fonts_(fonts), direction_(direction), align_(align) {
        for (FontFile* font : fonts_) {
            Used u;
            u.face = font->face(size);
            if (u.face) {
                u.scale = u.face->size / font->units_per_em();
                u.ascent = static_cast<float>(TTF_GetFontAscent(u.face->hinted.get()));
                u.height = static_cast<float>(TTF_GetFontHeight(u.face->hinted.get()));
                u.line_step = static_cast<float>(TTF_GetFontLineSkip(u.face->hinted.get()));
            }
            used_.push_back(u);
        }
        if (!used_[0].face) return;
        to_text_ = size / used_[0].face->size;
        limit_ = wrap_width > 0.0f ? wrap_width / to_text_ : 0.0f;
        buffer_.reset(hb_buffer_create());
        und_ = hb_language_from_string("und", -1);
        missing_ = fonts_[0]->has(kReplacement) ? kReplacement : '?';
    }

    TextLayout make(std::string_view text) {
        if (!used_[0].face) return {};
        letter_ends_ = grapheme_ends(text);
        for (std::size_t i = 0; i < text.size();) {
            const auto at = static_cast<std::uint32_t>(i);
            const Decoded decoded = decode_utf8(text, i);
            i += decoded.length;
            std::uint32_t c = decoded.code;
            if (c == 0) break;
            if (c == '\r') continue;
            if (ends_line(c)) {
                paragraph(true);
                continue;
            }
            const bool tab = c == '\t';
            if (tab) c = ' ';
            if (c < 0x20 || in(c, 0x7F, 0x9F)) c = kReplacement;
            text_.push_back(c);
            tab_.push_back(tab);
            source_.push_back(at);
        }
        paragraph(false);
        align_lines();
        out_.size = Vec2{width_, bottom_} * to_text_;
        for (PlacedGlyph& g : out_.glyphs)
            g.pen = g.pen * to_text_;
        return std::move(out_);
    }

private:
    struct Used {
        FontFace* face = nullptr;
        float scale = 1.0f;  // font units to pixels
        float ascent = 0.0f, height = 0.0f, line_step = 0.0f;
    };
    // Characters with the same direction, script and font.
    struct Run {
        std::size_t start = 0, end = 0;
        SBLevel level = 0;
        hb_script_t script = HB_SCRIPT_COMMON;
        std::uint16_t font = 0;
    };

    void paragraph(bool line_follows) {
        const std::size_t n = text_.size();
        if (n == 0) {
            finish_line(0, 0, false, line_follows);
        } else {
            find_breaks();
            choose_fonts();
            find_scripts();
            find_levels();
            measure();
            make_lines(line_follows);
        }
        bidi_.reset();
        algorithm_.reset();
        text_.clear();
        tab_.clear();
        source_.clear();
    }

    void find_breaks() {
        const std::size_t n = text_.size();
        std::vector<char> found(n);
        // Results are for the place after a character, ours for the place before it.
        set_linebreaks_utf32(text_.data(), n, "", found.data());
        may_break_.assign(n, 0);
        for (std::size_t i = 1; i < n; ++i)
            may_break_[i] = found[i - 1] == LINEBREAK_ALLOWBREAK || found[i - 1] == LINEBREAK_MUSTBREAK;
        letter_start_.assign(n, 1);
        for (std::size_t i = 1; i < n; ++i)
            letter_start_[i] = std::binary_search(letter_ends_.begin(), letter_ends_.end(), source_[i]);
    }

    void choose_fonts() {
        const std::size_t n = text_.size();
        font_.assign(n, 0);
        for (std::size_t start = 0, end = 0; start < n; start = end) {
            end = start + 1;
            while (end < n && !letter_start_[end])
                ++end;
            const auto choose = [&](auto&& accept) -> std::optional<std::uint16_t> {
                for (std::size_t f = 0; f < fonts_.size(); ++f) {
                    if (used_[f].face && accept(*fonts_[f])) return static_cast<std::uint16_t>(f);
                }
                return std::nullopt;
            };
            auto font = choose([&](const FontFile& f) { return covers(f, &text_[start], end - start); });
            if (!font) {
                // No font has all parts. Show the first character if possible, and a sign for what is missing.
                font = choose([&](const FontFile& f) { return covers(f, text_[start]); });
                if (font) {
                    for (std::size_t i = start; i < end; ++i) {
                        if (!covers(*fonts_[*font], text_[i])) text_[i] = missing_;
                    }
                } else {
                    text_[start] = missing_;
                    std::fill(text_.begin() + static_cast<std::ptrdiff_t>(start) + 1,
                              text_.begin() + static_cast<std::ptrdiff_t>(end), kInvisible);
                    font = 0;
                }
            }
            std::fill(font_.begin() + static_cast<std::ptrdiff_t>(start),
                      font_.begin() + static_cast<std::ptrdiff_t>(end), *font);
        }
    }

    // Spaces, digits and signs belong to the letters before them, at the start to the ones after.
    void find_scripts() {
        const std::size_t n = text_.size();
        script_.resize(n);
        alone_.resize(n);
        hb_script_t last = HB_SCRIPT_COMMON;
        std::size_t first_known = n;
        for (std::size_t i = 0; i < n; ++i) {
            const hb_script_t s = hb_unicode_script(hb_unicode_funcs_get_default(), text_[i]);
            alone_[i] = stands_alone(s);
            if (!is_shared(s)) {
                last = s;
                first_known = std::min(first_known, i);
            }
            script_[i] = last;
        }
        for (std::size_t i = 0; i < first_known && first_known < n; ++i)
            script_[i] = script_[first_known];
    }

    void find_levels() {
        const std::size_t n = text_.size();
        level_.assign(n, 0);
        if (direction_ != TextDirection::Rtl && std::none_of(text_.begin(), text_.end(), needs_bidi)) return;
        const SBCodepointSequence sequence{SBStringEncodingUTF32, text_.data(), n};
        algorithm_.reset(SBAlgorithmCreate(&sequence));
        if (!algorithm_) return;
        const SBLevel base = direction_ == TextDirection::Rtl   ? SBLevel{1}
                             : direction_ == TextDirection::Ltr ? SBLevel{0}
                                                                : SBLevel{SBLevelDefaultLTR};
        bidi_.reset(SBAlgorithmCreateParagraph(algorithm_.get(), 0, n, base));
        if (bidi_ && SBParagraphGetLength(bidi_.get()) != n) bidi_.reset();
        if (!bidi_) return;
        const SBLevel* levels = SBParagraphGetLevelsPtr(bidi_.get());
        level_.assign(levels, levels + n);
    }

    // Calls `use` for each run between two characters.
    template <class Use> void split(std::size_t start, std::size_t end, Use&& use) const {
        for (std::size_t i = start; i < end;) {
            std::size_t j = i + 1;
            while (j < end && level_[j] == level_[i] && script_[j] == script_[i] && font_[j] == font_[i])
                ++j;
            use(Run{i, j, level_[i], script_[i], font_[i]});
            i = j;
        }
    }

    // Calls `use` for every glyph from left to right, with its advance in pixels.
    template <class Use> void shape(const Run& run, Use&& use) {
        hb_buffer_t* b = buffer_.get();
        hb_buffer_reset(b);
        hb_buffer_set_cluster_level(b, HB_BUFFER_CLUSTER_LEVEL_MONOTONE_GRAPHEMES);
        hb_buffer_set_flags(
            b, static_cast<hb_buffer_flags_t>(HB_BUFFER_FLAG_REMOVE_DEFAULT_IGNORABLES |
                                              (run.start == 0 ? HB_BUFFER_FLAG_BOT : HB_BUFFER_FLAG_DEFAULT) |
                                              (run.end == text_.size() ? HB_BUFFER_FLAG_EOT : HB_BUFFER_FLAG_DEFAULT)));
        // With the text around the run, so that Arabic letters keep their joined forms at its ends.
        hb_buffer_add_utf32(b, text_.data(), static_cast<int>(text_.size()), static_cast<unsigned>(run.start),
                            static_cast<int>(run.end - run.start));
        hb_buffer_set_direction(b, run.level % 2 == 1 ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
        hb_buffer_set_script(b, run.script);
        hb_buffer_set_language(b, und_);  // not the language of the computer: the same result everywhere

        const auto at = [](auto& list, std::size_t i) { return list.begin() + static_cast<std::ptrdiff_t>(i); };
        const bool alone = std::find(at(alone_, run.start), at(alone_, run.end), 0) == at(alone_, run.end);
        // Letters stay apart where they may: "fi" as one glyph is only decoration, and small pixel fonts suffer.
        static const hb_feature_t kPlain[] = {{HB_TAG('l', 'i', 'g', 'a'), 0, 0, HB_FEATURE_GLOBAL_END},
                                              {HB_TAG('c', 'l', 'i', 'g'), 0, 0, HB_FEATURE_GLOBAL_END},
                                              {HB_TAG('c', 'a', 'l', 't'), 0, 0, HB_FEATURE_GLOBAL_END}};
        const FontFile& font = *fonts_[run.font];
        const Used& used = used_[run.font];
        hb_shape(font.shaper(), b, alone ? kPlain : nullptr, alone ? 3 : 0);

        unsigned count = 0;
        const hb_glyph_info_t* infos = hb_buffer_get_glyph_infos(b, &count);
        const hb_glyph_position_t* positions = hb_buffer_get_glyph_positions(b, &count);
        for (unsigned i = 0; i < count; ++i) {
            PlacedGlyph g;
            g.index = infos[i].codepoint;
            g.font = run.font;
            const std::uint32_t character = alone ? font.character_of(g.index) : 0;
            g.hinted = character != 0;
            float advance = static_cast<float>(positions[i].x_advance) * used.scale;
            if (g.hinted && positions[i].x_advance != 0) {
                const float extra =
                    advance - static_cast<float>(hb_font_get_glyph_h_advance(font.shaper(), g.index)) * used.scale;
                advance = used.face->advance(character) + std::round(extra);
            }
            const std::size_t cluster = infos[i].cluster;
            if (tab_[cluster]) advance *= 4.0f;
            g.pen = {static_cast<float>(positions[i].x_offset) * used.scale,
                     static_cast<float>(-positions[i].y_offset) * used.scale};
            use(g, cluster, advance);
        }
    }

    void measure() {
        advance_.assign(text_.size(), 0.0f);
        shape_start_.assign(text_.size(), 0);
        split(0, text_.size(), [&](const Run& run) {
            shape(run, [&](const PlacedGlyph&, std::size_t cluster, float advance) {
                advance_[cluster] += advance;
                shape_start_[cluster] = 1;
            });
        });
        // Arabic lam and alef are written as one shape, though they are two letters.
        std::uint32_t letter = 0;
        for (std::size_t i = 0; i < text_.size(); ++i) {
            if (!letter_start_[i]) continue;
            const std::uint32_t c = text_[i];
            if (letter == 0x0644 && (c == 0x0622 || c == 0x0623 || c == 0x0625 || c == 0x0627)) shape_start_[i] = 0;
            letter = c;
        }
    }

    void make_lines(bool line_follows) {
        const std::size_t n = text_.size();
        std::size_t start = 0;
        while (limit_ > 0.0f) {
            float width = 0.0f;
            std::size_t word = start, letter = start;  // last places for a break
            std::size_t next = n;
            for (std::size_t i = start; i < n; ++i) {
                if (i > start && letter_start_[i]) {
                    if (may_break_[i]) word = i;
                    if (shape_start_[i]) letter = i;  // not inside a ligature
                }
                width += advance_[i];
                if (is_space(text_[i]) || width <= limit_ + 0.01f) continue;
                next = word > start ? word : letter;
                if (next > start) break;
                next = n;
            }
            if (next == n) break;
            finish_line(start, next, true, true);
            start = next;
        }
        finish_line(start, n, false, line_follows);
    }

    void finish_line(std::size_t start, std::size_t end, bool wrapped, bool line_follows) {
        // Spaces at the end are not drawn, and count for the width only where nothing is wrapped.
        float spaces = 0.0f;
        while (end > start && is_space(text_[end - 1])) {
            --end;
            spaces += advance_[end];
        }
        Used line = used_[0];
        float below = line.line_step - line.ascent, last = line.height - line.ascent;
        const std::size_t first_glyph = out_.glyphs.size();
        float pen = 0.0f;
        const auto place = [&](const Run& run) {
            const Used& used = used_[run.font];
            line.ascent = std::max(line.ascent, used.ascent);
            below = std::max(below, used.line_step - used.ascent);
            last = std::max(last, used.height - used.ascent);
            shape(run, [&](PlacedGlyph g, std::size_t cluster, float advance) {
                // A space can carry an accent, which is drawn.
                const bool only_space =
                    is_space(text_[cluster]) && (cluster + 1 == text_.size() || letter_start_[cluster + 1]);
                if (!only_space) {
                    g.pen.x += pen;
                    g.source = source_[cluster];
                    out_.glyphs.push_back(g);
                }
                pen += advance;
            });
        };
        if (end > start) {
            const Owned<SBLineRef, LineDelete> visual(bidi_ ? SBParagraphCreateLine(bidi_.get(), start, end - start)
                                                            : nullptr);
            if (visual) {
                const SBRun* runs = SBLineGetRunsPtr(visual.get());
                std::vector<Run> parts;
                for (SBUInteger i = 0; i < SBLineGetRunCount(visual.get()); ++i) {
                    parts.clear();
                    split(runs[i].offset, runs[i].offset + runs[i].length, [&](Run run) {
                        run.level = runs[i].level;
                        parts.push_back(run);
                    });
                    if (runs[i].level % 2 == 1) std::reverse(parts.begin(), parts.end());
                    for (const Run& run : parts)
                        place(run);
                }
            } else {
                split(start, end, place);
            }
        }
        const float baseline = top_ + line.ascent;
        for (std::size_t i = first_glyph; i < out_.glyphs.size(); ++i)
            out_.glyphs[i].pen.y += baseline;
        const bool count_spaces = !wrapped && (limit_ == 0.0f || line_follows);
        width_ = std::max(width_, count_spaces ? pen + spaces : pen);
        bottom_ = baseline + last;
        top_ = baseline + below;
        ++out_.lines;

        TextAlign align = align_;
        if (align == TextAlign::Start) {
            const bool from_right = bidi_ && SBParagraphGetBaseLevel(bidi_.get()) % 2 == 1;
            align = from_right ? TextAlign::Right : TextAlign::Left;
        }
        if (align != TextAlign::Left) moved_.push_back({first_glyph, out_.glyphs.size(), pen, align});
    }

    // When all lines are known, and with them the longest one.
    void align_lines() {
        if (!moved_.empty()) width_ = std::max(width_, limit_);
        for (const Line& line : moved_) {
            // By whole pixels, so that the letters stay sharp.
            const float free = std::max(width_ - line.width, 0.0f);
            const float shift = std::floor(line.align == TextAlign::Center ? free / 2.0f : free);
            for (std::size_t i = line.first; i < line.end; ++i)
                out_.glyphs[i].pen.x += shift;
        }
    }

    const std::vector<FontFile*>& fonts_;
    TextDirection direction_;
    TextAlign align_;
    std::vector<Used> used_;
    float limit_ = 0.0f;  // longest line in pixels; 0: none
    float to_text_ = 1.0f;  // pixels of the font to text units; not 1 for very large and very small text
    std::unique_ptr<hb_buffer_t, BufferDelete> buffer_;
    hb_language_t und_ = nullptr;
    std::uint32_t missing_ = '?';

    std::vector<std::size_t> letter_ends_;  // of the whole text, in bytes
    // The current paragraph, by character.
    std::vector<std::uint32_t> text_;
    std::vector<std::uint8_t> tab_;
    std::vector<std::uint32_t> source_;
    std::vector<std::uint8_t> may_break_, letter_start_, shape_start_, alone_;
    std::vector<std::uint16_t> font_;
    std::vector<hb_script_t> script_;
    std::vector<SBLevel> level_;
    std::vector<float> advance_;
    Owned<SBAlgorithmRef, AlgorithmDelete> algorithm_;  // reads text_
    Owned<SBParagraphRef, ParagraphDelete> bidi_;

    TextLayout out_;
    struct Line {
        std::size_t first = 0, end = 0;  // glyphs
        float width = 0.0f;
        TextAlign align = TextAlign::Left;
    };
    std::vector<Line> moved_;  // lines that do not start at the left edge
    float width_ = 0.0f, top_ = 0.0f, bottom_ = 0.0f;
};

}  // namespace

TextLayout lay_out_text(const std::vector<FontFile*>& fonts, std::string_view text, float size, float wrap_width,
                        TextDirection direction, TextAlign align) {
    return LayoutMaker(fonts, size, wrap_width, direction, align).make(text);
}

}  // namespace maze

#include "font.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

#include "shared.hpp"

namespace maze {

namespace {

constexpr std::size_t kMaxFaces = 24;             // sizes kept per font
constexpr std::size_t kMaxLayouts = 4096;         // per font
constexpr std::size_t kMaxCachedGlyphs = 500'000;

// Smallest box around all points of a glyph, control points included, as FreeType makes its pictures.
struct PointBox {
    float scale = 1.0f;  // font units to pixels
    float x0 = std::numeric_limits<float>::max(), y0 = x0, x1 = -x0, y1 = -x0;
    void add(float x, float y) {
        // FreeType counts in 1/64 pixel.
        x = std::round(x * scale * 64.0f) / 64.0f;
        y = std::round(y * scale * 64.0f) / 64.0f;
        x0 = std::min(x0, x), x1 = std::max(x1, x);
        y0 = std::min(y0, y), y1 = std::max(y1, y);
    }
};

hb_draw_funcs_t* box_functions() {
    static const std::unique_ptr<hb_draw_funcs_t, decltype(&hb_draw_funcs_destroy)> functions = [] {
        hb_draw_funcs_t* f = hb_draw_funcs_create();
        const auto to = [](hb_draw_funcs_t*, void* box, hb_draw_state_t*, float x, float y, void*) {
            static_cast<PointBox*>(box)->add(x, y);
        };
        hb_draw_funcs_set_move_to_func(f, to, nullptr, nullptr);
        hb_draw_funcs_set_line_to_func(f, to, nullptr, nullptr);
        hb_draw_funcs_set_quadratic_to_func(
            f,
            [](hb_draw_funcs_t*, void* box, hb_draw_state_t*, float cx, float cy, float x, float y, void*) {
                static_cast<PointBox*>(box)->add(cx, cy);
                static_cast<PointBox*>(box)->add(x, y);
            },
            nullptr, nullptr);
        hb_draw_funcs_set_cubic_to_func(
            f,
            [](hb_draw_funcs_t*, void* box, hb_draw_state_t*, float ax, float ay, float bx, float by, float x, float y,
               void*) {
                static_cast<PointBox*>(box)->add(ax, ay);
                static_cast<PointBox*>(box)->add(bx, by);
                static_cast<PointBox*>(box)->add(x, y);
            },
            nullptr, nullptr);
        hb_draw_funcs_make_immutable(f);
        return std::unique_ptr<hb_draw_funcs_t, decltype(&hb_draw_funcs_destroy)>(f, &hb_draw_funcs_destroy);
    }();
    return functions.get();
}

// Averages blocks of kFine x kFine pixels, after moving the picture to the right by `shift` of its pixels.
FontFile::Picture shrink(SDL_Surface& source, Vec2 offset, int shift) {
    constexpr int kFine = FontFace::kFine;
    FontFile::Picture out;
    const std::unique_ptr<SDL_Surface, FontFile::Picture::Destroy> large(
        SDL_ConvertSurface(&source, SDL_PIXELFORMAT_ARGB8888));
    if (!large) return out;
    const auto down = [](int v) { return static_cast<int>(std::floor(static_cast<float>(v) / kFine)); };
    const int x0 = static_cast<int>(offset.x) + shift, y0 = static_cast<int>(offset.y);
    const int left = down(x0), top = down(y0);
    const int width = down(x0 + large->w - 1) - left + 1, height = down(y0 + large->h - 1) - top + 1;
    out.surface.reset(SDL_CreateSurface(width, height, SDL_PIXELFORMAT_ARGB8888));
    if (!out.surface) return out;
    out.offset = {static_cast<float>(left), static_cast<float>(top)};
    struct Sum {
        std::uint32_t a = 0, r = 0, g = 0, b = 0;
    };
    std::vector<Sum> sums(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    for (int y = 0; y < large->h; ++y) {
        const auto* row = reinterpret_cast<const std::uint32_t*>(static_cast<const std::byte*>(large->pixels) +
                                                                 std::ptrdiff_t{y} * large->pitch);
        for (int x = 0; x < large->w; ++x) {
            const std::uint32_t c = row[x], a = c >> 24;
            Sum& sum = sums[static_cast<std::size_t>(down(y0 + y) - top) * static_cast<std::size_t>(width) +
                            static_cast<std::size_t>(down(x0 + x) - left)];
            sum.a += a;
            sum.r += a * ((c >> 16) & 255);
            sum.g += a * ((c >> 8) & 255);
            sum.b += a * (c & 255);
        }
    }
    constexpr std::uint32_t kBlock = kFine * kFine;
    for (int y = 0; y < height; ++y) {
        auto* row = reinterpret_cast<std::uint32_t*>(static_cast<std::byte*>(out.surface->pixels) +
                                                     std::ptrdiff_t{y} * out.surface->pitch);
        for (int x = 0; x < width; ++x) {
            const Sum& sum =
                sums[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
            const std::uint32_t a = std::max(sum.a, 1u);
            row[x] = ((sum.a + kBlock / 2) / kBlock) << 24 | (sum.r / a) << 16 | (sum.g / a) << 8 | (sum.b / a);
        }
    }
    return out;
}

TTF_Font* open_font(const std::vector<std::byte>& file, float size, TTF_HintingFlags hinting) {
    SDL_IOStream* io = SDL_IOFromConstMem(file.data(), file.size());
    TTF_Font* font = io ? TTF_OpenFontIO(io, true, size) : nullptr;
    if (font) TTF_SetFontHinting(font, hinting);
    return font;
}

}  // namespace

float FontFace::advance(std::uint32_t codepoint) {
    if (const auto it = advances.find(codepoint); it != advances.end()) return it->second;
    int value = 0;
    if (!TTF_GetGlyphMetrics(hinted.get(), codepoint, nullptr, nullptr, nullptr, nullptr, &value)) value = 0;
    return advances[codepoint] = static_cast<float>(value);
}

FontFile::FontFile(std::shared_ptr<RendererShared> shared, std::vector<std::byte> file)
    : shared_(std::move(shared)), file_(std::move(file)) {
    shared_->fonts.insert(this);
    fonts_ = {this};
    hb_blob_t* blob = hb_blob_create(reinterpret_cast<const char*>(file_.data()), static_cast<unsigned>(file_.size()),
                                     HB_MEMORY_MODE_READONLY, nullptr, nullptr);
    hb_face_t* face = hb_face_create(blob, 0);
    hb_blob_destroy(blob);
    const unsigned upem = hb_face_get_upem(face);
    units_per_em_ = static_cast<float>(upem);
    shaper_.reset(hb_font_create(face));
    hb_font_set_scale(shaper_.get(), static_cast<int>(upem), static_cast<int>(upem));
    hb_font_make_immutable(shaper_.get());

    hb_map_t* map = hb_map_create();
    hb_face_collect_nominal_glyph_mapping(face, map, nullptr);
    int at = -1;
    hb_codepoint_t character = 0, glyph = 0;
    while (hb_map_next(map, &at, &character, &glyph)) {
        // Several characters can share a glyph; take the lowest, so that the result does not depend on the map.
        const auto [it, added] = characters_.emplace(glyph, character);
        if (!added) it->second = std::min(it->second, character);
    }
    hb_map_destroy(map);
    hb_face_destroy(face);
}

FontFile::~FontFile() { shared_->fonts.erase(this); }

void FontFile::forget_glyphs() {
    for (auto& [key, face] : faces_) {
        face.hinted_glyphs.clear();
        face.exact_glyphs.clear();
    }
}

bool FontFile::has(std::uint32_t codepoint) const {
    hb_codepoint_t glyph = 0;
    return hb_font_get_nominal_glyph(shaper_.get(), codepoint, &glyph) && glyph != 0;
}

std::uint32_t FontFile::character_of(std::uint32_t glyph) const {
    const auto it = characters_.find(glyph);
    return it == characters_.end() ? 0 : it->second;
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
        // Light hinting does not change widths, so text has the same shape at every zoom.
        TTF_Font* font = open_font(file_, static_cast<float>(key) / 64.0f, TTF_HINTING_LIGHT);
        if (!font) return nullptr;
        it = faces_.emplace(key, FontFace{}).first;
        it->second.hinted.reset(font);
        it->second.size = static_cast<float>(key) / 64.0f;
    }
    it->second.last_used = ++clock_;
    return &it->second;
}

FontFile::Picture FontFile::picture(FontFace& face, std::uint32_t index, bool hinted, int shift) const {
    Picture out;
    if (hinted) {
        const std::uint32_t character = character_of(index);
        int min_x = 0, max_x = 0, max_y = 0;
        if (!TTF_GetGlyphMetrics(face.hinted.get(), character, &min_x, &max_x, nullptr, &max_y, nullptr)) return out;
        if (max_x <= min_x) return out;
        out.surface.reset(TTF_GetGlyphImage(face.hinted.get(), character, nullptr));
        out.offset = {static_cast<float>(min_x), static_cast<float>(-max_y)};
        return out;
    }
    if (!face.exact) {
        face.fine = face.size <= FontFace::kLargestFine ? FontFace::kFine : 1;
        face.exact.reset(open_font(file_, face.size * static_cast<float>(face.fine), TTF_HINTING_NONE));
    }
    if (!face.exact) return out;
    Picture large = outline_picture(face.exact.get(), face.size * static_cast<float>(face.fine), index);
    return face.fine == 1 || !large.surface ? std::move(large) : shrink(*large.surface, large.offset, shift);
}

FontFile::Picture FontFile::outline_picture(TTF_Font* font, float size, std::uint32_t index) const {
    // SDL_ttf gives the picture of a glyph, but its place only for characters.
    Picture out;
    PointBox box{size / units_per_em_};
    hb_font_draw_glyph(shaper_.get(), index, box_functions(), &box);
    if (!(box.x1 > box.x0) || !(box.y1 > box.y0)) return out;
    out.surface.reset(TTF_GetGlyphImageForIndex(font, index, nullptr));
    out.offset = {std::floor(box.x0), -std::ceil(box.y1)};
    return out;
}

// --- Fallbacks ----------------------------------------------------------------

void FontFile::set_fallbacks(std::vector<AssetHandle<Font>> fallbacks) {
    fallbacks_ = std::move(fallbacks);
    refresh_fonts();
}

bool FontFile::fallbacks_loading() const {
    return std::any_of(fallbacks_.begin(), fallbacks_.end(),
                       [](const AssetHandle<Font>& f) { return f.state() == AssetState::Loading; });
}

void FontFile::refresh_fonts() {
    bool same = fallback_objects_.size() == fallbacks_.size();
    for (std::size_t i = 0; same && i < fallbacks_.size(); ++i) {
        same = fallbacks_[i].get() == fallback_objects_[i] && fallbacks_[i].version() == fallback_versions_[i];
    }
    if (same) return;
    fallback_objects_.clear();
    fallback_versions_.clear();
    fonts_ = {this};
    for (const AssetHandle<Font>& f : fallbacks_) {
        fallback_objects_.push_back(f.get());
        fallback_versions_.push_back(f.version());
        if (auto* file = dynamic_cast<FontFile*>(const_cast<Font*>(f.get()))) fonts_.push_back(file);
    }
    layouts_.clear();
    cached_glyphs_ = 0;
}

// --- Cache of layouts -----------------------------------------------------------

std::size_t FontFile::LayoutHash::operator()(const LayoutKeyView& k) const {
    std::size_t h = std::hash<std::string_view>{}(k.text);
    const auto mix = [&h](std::size_t v) { h ^= v + 0x9e3779b9u + (h << 6) + (h >> 2); };
    mix(std::hash<float>{}(k.size));
    mix(std::hash<float>{}(k.wrap_width));
    mix(static_cast<std::size_t>(k.direction));
    mix(static_cast<std::size_t>(k.align));
    return h;
}

void FontFile::trim_layouts() {
    if (layouts_.size() < kMaxLayouts && cached_glyphs_ < kMaxCachedGlyphs) return;
    // Keep what was asked for lately, normally everything that is on the screen.
    const std::uint64_t old = layout_clock_ > kMaxLayouts / 2 ? layout_clock_ - kMaxLayouts / 2 : 0;
    std::erase_if(layouts_, [&](const auto& entry) {
        if (entry.second.last_used >= old && cached_glyphs_ < kMaxCachedGlyphs) return false;
        cached_glyphs_ -= entry.second.layout->glyphs.size();
        return true;
    });
}

std::shared_ptr<const TextLayout> FontFile::layout(std::string_view text, float size, float wrap_width,
                                                   TextDirection direction, TextAlign align) {
    static const auto empty = std::make_shared<const TextLayout>();
    if (!(size > 0.0f) || !std::isfinite(size) || text.empty()) return empty;
    if (!(wrap_width > 0.0f) || !std::isfinite(wrap_width)) wrap_width = 0.0f;
    refresh_fonts();
    ++layout_clock_;
    if (const auto it = layouts_.find(LayoutKeyView{text, size, wrap_width, direction, align}); it != layouts_.end()) {
        it->second.last_used = layout_clock_;
        return it->second.layout;
    }
    trim_layouts();
    auto made = std::make_shared<const TextLayout>(lay_out_text(fonts_, text, size, wrap_width, direction, align));
    cached_glyphs_ += made->glyphs.size();
    layouts_.emplace(LayoutKey{std::string(text), size, wrap_width, direction, align},
                     CachedLayout{made, layout_clock_});
    return made;
}

Vec2 measure_font_text(const Font& font, std::string_view text, float size, float wrap_width, TextDirection direction,
                       TextAlign align) {
    // The caches change, the font itself does not.
    if (auto* file = dynamic_cast<FontFile*>(const_cast<Font*>(&font)))
        return file->layout(text, size, wrap_width, direction, align)->size;
    const auto lines = 1 + std::count(text.begin(), text.end(), '\n');
    return {static_cast<float>(text.size()) * size * 0.5f, static_cast<float>(lines) * size};
}

bool font_is_loading(const Font& font) {
    const auto* file = dynamic_cast<const FontFile*>(&font);
    return file && file->fallbacks_loading();
}

}  // namespace maze

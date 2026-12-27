#include "maze/render2d/batch_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "affine.hpp"
#include "font.hpp"
#include "shared.hpp"

namespace maze {

namespace {

struct Rgba {
    float r, g, b, a;
};
Rgba to_floats(Color c) {
    return {static_cast<float>(c.r) / 255.0f, static_cast<float>(c.g) / 255.0f, static_cast<float>(c.b) / 255.0f,
            static_cast<float>(c.a) / 255.0f};
}

constexpr int kMaxAtlasPages = 4;

}  // namespace

RendererShared::~RendererShared() {
    if (ttf_started) TTF_Quit();
}

struct BatchRenderer2D::Impl {
    // Glyph pictures of all fonts, packed in rows on a few large textures.
    class GlyphAtlas {
    public:
        struct Slot {
            void* texture = nullptr;
            Rect region;
        };
        // An empty slot (no texture) when all pages are full.
        Slot add(BatchRenderer2D& owner, const SDL_Surface& picture);
        void clear(BatchRenderer2D& owner);
        static constexpr int kPageSize = 1024;

    private:
        struct Page {
            void* texture = nullptr;
            int x = 0, y = 0, row = 0;
        };
        std::vector<Page> pages_;
    };

    BatchRenderer2D& owner;
    Vec2 virtual_size;
    bool whole_pixels = false;
    std::shared_ptr<RendererShared> shared = std::make_shared<RendererShared>();
    GlyphAtlas atlas = {};

    Affine base = {};       // screen units to pixels of the target
    Affine transform = {};  // current units to pixels
    float screen_scale = 1.0f;
    ScreenFit fit = ScreenFit::Bars;

    void* batch_texture = nullptr;
    std::vector<BatchVertex> vertices = {};
    std::vector<int> indices = {};
    RenderStats stats = {};

    void flush();
    void use_texture(void* texture);
    void add_vertex(Vec2 pixel, const Rgba& color, Vec2 uv);
    void add_quad(void* texture, const Vec2 (&corners)[4], const Vec2 (&uv)[4], Color color);
    void add_ring(const std::vector<Vec2>& outer, const std::vector<Vec2>& inner, Color color);
    std::vector<Vec2> circle_points(Vec2 center, float radius) const;
    float pixels_per_unit() const;
    float line_width() const;        // in the current units
    const Glyph* glyph(FontFile& font, FontFace& face, std::uint32_t index, bool hinted, int shift);

    void draw_sprite(const SpriteDraw& s);
    void draw_text(const TextDraw& t);
    void fill_rect(const Rect& rect, float rotation, Color color);
    void outline_rect(const Rect& rect, float rotation, Color color);
    void fill_circle(Vec2 center, float radius, Color color);
    void outline_circle(Vec2 center, float radius, Color color);
    void draw_line(Vec2 from, Vec2 to, Color color);
};

// --- Glyphs ------------------------------------------------------------------

BatchRenderer2D::Impl::GlyphAtlas::Slot BatchRenderer2D::Impl::GlyphAtlas::add(BatchRenderer2D& owner,
                                                                               const SDL_Surface& picture) {
    const int w = picture.w + 1, h = picture.h + 1;   // one empty pixel between glyphs
    if (w > kPageSize || h > kPageSize) return {};
    Page* page = nullptr;
    for (Page& p : pages_) {
        if (p.x + w > kPageSize && p.y + p.row + h <= kPageSize) {
            p.y += p.row;
            p.x = p.row = 0;
        }
        if (p.x + w <= kPageSize && p.y + h <= kPageSize) {
            page = &p;
            break;
        }
    }
    if (!page) {
        if (pages_.size() >= kMaxAtlasPages) return {};
        void* texture = owner.create_glyph_page(kPageSize);
        if (!texture) return {};
        pages_.push_back({texture});
        page = &pages_.back();
    }
    const int x = page->x, y = page->y;
    if (!owner.update_glyph_page(page->texture, x, y, picture.w, picture.h, picture.pixels, picture.pitch)) return {};
    page->x += w;
    page->row = std::max(page->row, h);
    return {
        page->texture,
        {static_cast<float>(x), static_cast<float>(y), static_cast<float>(picture.w), static_cast<float>(picture.h)}};
}

void BatchRenderer2D::Impl::GlyphAtlas::clear(BatchRenderer2D& owner) {
    for (Page& p : pages_)
        owner.destroy_glyph_page(p.texture);
    pages_.clear();
}

// --- The interface -----------------------------------------------------------

BatchRenderer2D::BatchRenderer2D(const RendererConfig& config, bool whole_pixels)
    : impl_(new Impl{
          *this, {static_cast<float>(config.virtual_width), static_cast<float>(config.virtual_height)}, whole_pixels}) {
    impl_->fit = config.fit;
}
BatchRenderer2D::~BatchRenderer2D() = default;

void BatchRenderer2D::release_glyphs() {
    for (FontFile* font : impl_->shared->fonts)
        font->forget_glyphs();
    impl_->atlas.clear(*this);
}

Result<std::unique_ptr<Font>> BatchRenderer2D::create_font(std::vector<std::byte> file) {
    RendererShared& shared = *impl_->shared;
    if (!shared.ttf_started) {
        if (!TTF_Init()) return Error{std::string("cannot start SDL_ttf: ") + SDL_GetError()};
        shared.ttf_started = true;
    }
    if (file.empty()) return Error{"the font file is empty"};
    auto font = std::make_unique<FontFile>(impl_->shared, std::move(file));
    if (!font->face(16.0f)) return Error{std::string("cannot read the font: ") + SDL_GetError()};
    return std::unique_ptr<Font>(std::move(font));
}

BatchRenderer2D::ScreenRect BatchRenderer2D::screen_rect() const {
    const Vec2 size = impl_->virtual_size, output = output_size();
    ScreenRect out;
    out.scale = std::min(output.x / size.x, output.y / size.y);
    if (!(out.scale > 0.0f)) {
        out.scale = 1.0f;       // minimized window
    } else if (impl_->fit == ScreenFit::Expand) {
        out.w = static_cast<int>(output.x);
        out.h = static_cast<int>(output.y);
        return out;
    }
    out.w = static_cast<int>(std::lround(size.x * out.scale));
    out.h = static_cast<int>(std::lround(size.y * out.scale));
    out.x = (static_cast<int>(output.x) - out.w) / 2;
    out.y = (static_cast<int>(output.y) - out.h) / 2;
    return out;
}

Rect BatchRenderer2D::screen_rect_in_window() const {
    const ScreenRect screen = screen_rect();
    const Vec2 output = output_size();
    if (output.x <= 0.0f || output.y <= 0.0f) return {0.0f, 0.0f, impl_->virtual_size.x, impl_->virtual_size.y};
    const Vec2 window = window_size();
    const float sx = window.x / output.x, sy = window.y / output.y;
    return {static_cast<float>(screen.x) * sx, static_cast<float>(screen.y) * sy, static_cast<float>(screen.w) * sx,
            static_cast<float>(screen.h) * sy};
}

void BatchRenderer2D::use_screen_units() {
    const ScreenRect screen = screen_rect();
    impl_->screen_scale = screen.scale;
    impl_->base = {screen.scale, 0.0f, 0.0f, screen.scale, static_cast<float>(screen.x), static_cast<float>(screen.y)};
    impl_->transform = impl_->base;
}

void BatchRenderer2D::use_pixels() {
    impl_->screen_scale = 1.0f;
    impl_->base = impl_->transform = {};
}

void BatchRenderer2D::set_view(const CameraView& view) {
    const SinCos r = sin_cos(-view.rotation);
    const float zoom = view.zoom;
    const Vec2 t = turn(-view.center * zoom, r) + view.viewport * 0.5f;
    impl_->transform = Affine::combine(impl_->base, {r.c * zoom, r.s * zoom, -r.s * zoom, r.c * zoom, t.x, t.y});
}

void BatchRenderer2D::set_screen_space() { impl_->transform = impl_->base; }

void BatchRenderer2D::drop_batch() {
    impl_->vertices.clear();
    impl_->indices.clear();
}

void BatchRenderer2D::texture_destroyed(const void* texture) {
    if (impl_->batch_texture == texture) flush();
}

void BatchRenderer2D::flush() { impl_->flush(); }

Vec2 BatchRenderer2D::virtual_size() const {
    const Vec2 size = impl_->virtual_size, output = output_size();
    if (impl_->fit == ScreenFit::Bars || !(output.x > 0.0f && output.y > 0.0f)) return size;
    // One side keeps its size exactly, whatever the rounding.
    if (output.x * size.y >= output.y * size.x) return {output.x * size.y / output.y, size.y};
    return {size.x, output.y * size.x / output.x};
}

RenderStats& BatchRenderer2D::stats() { return impl_->stats; }

Vec2 BatchRenderer2D::measure_text(const Font& font, std::string_view text, float size, float wrap_width) {
    return measure_font_text(font, text, size, wrap_width);
}

void BatchRenderer2D::draw_sprite(const SpriteDraw& sprite) { impl_->draw_sprite(sprite); }
void BatchRenderer2D::draw_text(const TextDraw& text) { impl_->draw_text(text); }
void BatchRenderer2D::fill_rect(const Rect& rect, float rotation, Color color) {
    impl_->fill_rect(rect, rotation, color);
}
void BatchRenderer2D::outline_rect(const Rect& rect, float rotation, Color color) {
    impl_->outline_rect(rect, rotation, color);
}
void BatchRenderer2D::fill_circle(Vec2 center, float radius, Color color) { impl_->fill_circle(center, radius, color); }
void BatchRenderer2D::outline_circle(Vec2 center, float radius, Color color) {
    impl_->outline_circle(center, radius, color);
}
void BatchRenderer2D::draw_line(Vec2 from, Vec2 to, Color color) { impl_->draw_line(from, to, color); }

// --- Batching ----------------------------------------------------------------

void BatchRenderer2D::Impl::flush() {
    if (indices.empty()) return;
    owner.draw_batch(batch_texture, vertices, indices);
    ++stats.draw_calls;
    vertices.clear();
    indices.clear();
}

void BatchRenderer2D::Impl::use_texture(void* texture) {
    if (texture != batch_texture) flush();
    batch_texture = texture;
}

void BatchRenderer2D::Impl::add_vertex(Vec2 p, const Rgba& color, Vec2 uv) {
    // The software renderer cuts off fractions; round to get the same pixels as a GPU.
    if (whole_pixels) p = {std::floor(p.x + 0.5f), std::floor(p.y + 0.5f)};
    vertices.push_back({p, {color.r, color.g, color.b, color.a}, uv});
}

void BatchRenderer2D::Impl::add_quad(void* texture, const Vec2 (&corners)[4], const Vec2 (&uv)[4], Color color) {
    use_texture(texture);
    static constexpr int kOrder[6] = {0, 1, 2, 0, 2, 3};
    const Rgba c = to_floats(color);
    const int first = static_cast<int>(vertices.size());
    // SDL's software renderer turns two triangles that share vertices into an upright rectangle and then loses
    // rotations by 90 degrees. Separate vertices prevent that.
    if (whole_pixels && texture && corners[0].y != corners[1].y) {
        for (int i = 0; i < 6; ++i) {
            add_vertex(corners[kOrder[i]], c, uv[kOrder[i]]);
            indices.push_back(first + i);
        }
    } else {
        for (int i = 0; i < 4; ++i)
            add_vertex(corners[i], c, uv[i]);
        for (const int i : kOrder)
            indices.push_back(first + i);
    }
    ++stats.sprites;
}

void BatchRenderer2D::Impl::draw_sprite(const SpriteDraw& s) {
    if (!s.texture || s.color.a == 0) return;
    const float tw = static_cast<float>(s.texture->width()), th = static_cast<float>(s.texture->height());
    Rect r = s.region;
    if (r.empty()) r = {0.0f, 0.0f, tw, th};

    // Keep samples inside the region, so that neighbours in the picture do not show at the edges.
    const auto* own = static_cast<const BatchTexture*>(s.texture);
    const float inset = own->filter() == TextureFilter::Linear ? 0.5f : 0.02f;
    const auto range = [&](float start, float length, float total, float& u0, float& u1) {
        const float end = start + length;
        if (start <= 0.0f && end >= total) {
            u0 = 0.0f;
            u1 = 1.0f;
        } else if (whole_pixels) {      // cuts off fractions of the position and of the length
            u0 = (start + 0.01f) / total;
            u1 = (end + 0.02f) / total;
        } else {
            const float d = std::min(inset, length * 0.5f);
            u0 = (start + d) / total;
            u1 = (end - d) / total;
        }
    };
    float u0, u1, v0, v1;
    range(r.x, r.w, tw, u0, u1);
    range(r.y, r.h, th, v0, v1);
    if (s.flip_x) std::swap(u0, u1);
    if (s.flip_y) std::swap(v0, v1);

    const SinCos turned = sin_cos(s.rotation);
    const Vec2 low = -(s.pivot * s.size), high = low + s.size;
    const Vec2 local[4] = {low, {high.x, low.y}, high, {low.x, high.y}};
    Vec2 corners[4];
    for (int i = 0; i < 4; ++i)
        corners[i] = transform.apply(s.position + turn(local[i], turned));
    const Vec2 uv[4] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
    add_quad(s.texture->native(), corners, uv, s.color);
}

// --- Text --------------------------------------------------------------------

const Glyph* BatchRenderer2D::Impl::glyph(FontFile& font, FontFace& face, std::uint32_t index, bool hinted, int shift) {
    auto& glyphs = hinted ? face.hinted_glyphs : face.exact_glyphs;
    const std::uint32_t key = hinted ? index : index * FontFace::kFine + static_cast<std::uint32_t>(shift);
    if (const auto it = glyphs.find(key); it != glyphs.end()) return &it->second;
    Glyph g;
    if (const FontFile::Picture picture = font.picture(face, index, hinted, shift); picture.surface) {
        GlyphAtlas::Slot slot = atlas.add(owner, *picture.surface);
        if (!slot.texture) {
            // Full: draw what waits, then start again with an empty atlas.
            flush();
            atlas.clear(owner);
            for (FontFile* f : shared->fonts)
                f->forget_glyphs();
            slot = atlas.add(owner, *picture.surface);
        }
        g = {slot.texture, slot.region, picture.offset};
    }
    return &(glyphs[key] = g);
}

void BatchRenderer2D::Impl::draw_text(const TextDraw& t) {
    auto* font = dynamic_cast<FontFile*>(const_cast<Font*>(t.font));
    if (!font || t.color.a == 0) return;
    const std::shared_ptr<const TextLayout> kept = font->layout(t.text, t.size, t.wrap_width, t.direction, t.align);
    const TextLayout& layout = *kept;
    if (layout.glyphs.empty()) return;

    // Text units, from the top left corner of the text, to pixels.
    Affine m = Affine::combine(transform, Affine::make(t.position, t.rotation, t.scale));
    const Vec2 origin = m.apply(-(t.pivot * layout.size));
    m.tx = origin.x;
    m.ty = origin.y;

    // Glyph pictures are made for the size on the screen, so zoomed text stays sharp.
    const float scale_x = length(Vec2{m.a, m.b}), scale_y = length(Vec2{m.c, m.d});
    const float wanted = t.size * std::max(scale_x, scale_y);
    if (!(wanted > 0.0f)) return;
    const std::vector<FontFile*>& fonts = font->fonts();
    std::vector<FontFace*> faces(fonts.size());
    for (const PlacedGlyph& placed : layout.glyphs) {
        FontFace*& face = faces[placed.font];
        if (!face) face = fonts[placed.font]->face(std::round(wanted * 4.0f) / 4.0f);
        if (!face) return;
    }
    const float to_text = t.size / faces[layout.glyphs[0].font]->size;       // picture pixels to text units
    const bool upright = m.b == 0.0f && m.c == 0.0f && m.a > 0.0f && m.d > 0.0f;
    const bool exact = upright && std::abs(m.a * to_text - 1.0f) < 0.005f && std::abs(m.d * to_text - 1.0f) < 0.005f;

    for (const PlacedGlyph& placed : layout.glyphs) {
        Vec2 pixel;
        int shift = 0;
        if (exact) {  // on whole pixels, the rest is in the picture
            const Vec2 p = m.apply(placed.pen);
            pixel = {std::floor(p.x + 0.5f), std::floor(p.y + 0.5f)};
            if (!placed.hinted && faces[placed.font]->size <= FontFace::kLargestFine) {
                const float x = std::floor(p.x * FontFace::kFine + 0.5f) / FontFace::kFine;
                pixel.x = std::floor(x);
                shift = static_cast<int>((x - pixel.x) * FontFace::kFine);
            }
        }
        const Glyph* g = glyph(*fonts[placed.font], *faces[placed.font], placed.index, placed.hinted, shift);
        if (!g->texture) continue;
        Vec2 corners[4];
        const Vec2 size{g->region.w, g->region.h};
        if (exact) {
            const Vec2 p = pixel + g->offset;
            corners[0] = p;
            corners[1] = {p.x + size.x, p.y};
            corners[2] = p + size;
            corners[3] = {p.x, p.y + size.y};
        } else {
            const Vec2 low = placed.pen + g->offset * to_text, high = low + size * to_text;
            corners[0] = m.apply(low);
            corners[1] = m.apply({high.x, low.y});
            corners[2] = m.apply(high);
            corners[3] = m.apply({low.x, high.y});
        }
        constexpr float kPage = static_cast<float>(GlyphAtlas::kPageSize);   // a power of two, so uv is exact
        const float u0 = g->region.x / kPage, v0 = g->region.y / kPage;
        const float u1 = u0 + size.x / kPage, v1 = v0 + size.y / kPage;
        const Vec2 uv[4] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
        add_quad(g->texture, corners, uv, t.color);
    }
}

// --- Shapes ------------------------------------------------------------------

float BatchRenderer2D::Impl::pixels_per_unit() const { return length(Vec2{transform.a, transform.b}); }

float BatchRenderer2D::Impl::line_width() const {
    const float per_unit = pixels_per_unit();
    return per_unit > 0.0f ? std::max(1.0f, std::round(screen_scale)) / per_unit : 1.0f;
}

void BatchRenderer2D::Impl::fill_rect(const Rect& rect, float rotation, Color color) {
    if (rect.empty() || color.a == 0) return;
    const SinCos r = sin_cos(rotation);
    const Vec2 half{rect.w * 0.5f, rect.h * 0.5f};
    const Vec2 local[4] = {-half, {half.x, -half.y}, half, {-half.x, half.y}};
    Vec2 corners[4];
    for (int i = 0; i < 4; ++i)
        corners[i] = transform.apply(rect.center() + turn(local[i], r));
    add_quad(nullptr, corners, {{0, 0}, {0, 0}, {0, 0}, {0, 0}}, color);
}

// A closed band between two outlines with the same number of points.
void BatchRenderer2D::Impl::add_ring(const std::vector<Vec2>& outer, const std::vector<Vec2>& inner, Color color) {
    use_texture(nullptr);
    const Rgba c = to_floats(color);
    const int first = static_cast<int>(vertices.size());
    const int n = static_cast<int>(outer.size());
    for (int i = 0; i < n; ++i) {
        add_vertex(transform.apply(outer[static_cast<std::size_t>(i)]), c, {0.0f, 0.0f});
        add_vertex(transform.apply(inner[static_cast<std::size_t>(i)]), c, {0.0f, 0.0f});
    }
    for (int i = 0; i < n; ++i) {
        const int a = first + 2 * i, b = first + 2 * ((i + 1) % n);
        for (const int k : {a, b, b + 1, a, b + 1, a + 1})
            indices.push_back(k);
    }
    ++stats.sprites;
}

void BatchRenderer2D::Impl::outline_rect(const Rect& rect, float rotation, Color color) {
    if (rect.empty() || color.a == 0) return;
    const float width = line_width();
    if (rect.w <= 2.0f * width || rect.h <= 2.0f * width) return fill_rect(rect, rotation, color);
    const SinCos r = sin_cos(rotation);
    const auto points = [&](Vec2 half) {
        return std::vector<Vec2>{rect.center() + turn(-half, r), rect.center() + turn({half.x, -half.y}, r),
                                 rect.center() + turn(half, r), rect.center() + turn({-half.x, half.y}, r)};
    };
    const Vec2 half{rect.w * 0.5f, rect.h * 0.5f};
    add_ring(points(half), points(half - Vec2{width, width}), color);
}

std::vector<Vec2> BatchRenderer2D::Impl::circle_points(Vec2 center, float radius) const {
    // Enough points that the outline is off by less than a quarter of a pixel.
    const float pixels = std::max(1.0f, radius * pixels_per_unit());
    const int n =
        std::clamp(static_cast<int>(std::ceil(kPi / std::acos(1.0f - std::min(0.25f / pixels, 0.5f)))), 8, 256);
    std::vector<Vec2> out(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        const float angle = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(n);
        out[static_cast<std::size_t>(i)] = center + Vec2{std::cos(angle), std::sin(angle)} * radius;
    }
    return out;
}

void BatchRenderer2D::Impl::fill_circle(Vec2 center, float radius, Color color) {
    if (!(radius > 0.0f) || color.a == 0) return;
    use_texture(nullptr);
    const std::vector<Vec2> points = circle_points(center, radius);
    const Rgba c = to_floats(color);
    const int first = static_cast<int>(vertices.size());
    for (const Vec2 p : points)
        add_vertex(transform.apply(p), c, {0.0f, 0.0f});
    for (int i = 1; i + 1 < static_cast<int>(points.size()); ++i) {
        for (const int k : {first, first + i, first + i + 1})
            indices.push_back(k);
    }
    ++stats.sprites;
}

void BatchRenderer2D::Impl::outline_circle(Vec2 center, float radius, Color color) {
    if (!(radius > 0.0f) || color.a == 0) return;
    const float width = line_width();
    if (radius <= width) return fill_circle(center, radius, color);
    const std::vector<Vec2> outer = circle_points(center, radius);
    std::vector<Vec2> inner = outer;
    for (Vec2& p : inner)
        p = center + (p - center) * ((radius - width) / radius);
    add_ring(outer, inner, color);
}

void BatchRenderer2D::Impl::draw_line(Vec2 from, Vec2 to, Color color) {
    if (color.a == 0) return;
    const float width = line_width();
    const Vec2 d = to - from;
    const float len = length(d);
    if (!(len > 0.0f)) return fill_rect({from.x - width * 0.5f, from.y - width * 0.5f, width, width}, 0.0f, color);
    if (whole_pixels) {
        // Rounding could make a thin line vanish; keep it one pixel wide along its shorter axis.
        const Vec2 a = transform.apply(from), b = transform.apply(to);
        const float w = width * pixels_per_unit();
        const bool flat = std::abs(b.x - a.x) >= std::abs(b.y - a.y);
        const Vec2 step = flat ? Vec2{0.0f, w} : Vec2{w, 0.0f};
        const auto floor2 = [&](Vec2 p) { return Vec2{std::floor(p.x), std::floor(p.y)}; };
        const Vec2 pa = floor2(a - step * 0.5f + Vec2{0.5f, 0.5f}), pb = floor2(b - step * 0.5f + Vec2{0.5f, 0.5f});
        const Vec2 thin[4] = {pa, pb, pb + step, pa + step};
        return add_quad(nullptr, thin, {{0, 0}, {0, 0}, {0, 0}, {0, 0}}, color);
    }
    const Vec2 side = Vec2{-d.y, d.x} * (width * 0.5f / len);
    // Half a line further, so that a line along whole pixels covers one row and not parts of two.
    const float half = std::max(1.0f, std::round(screen_scale)) * 0.5f;
    Vec2 corners[4] = {transform.apply(from - side), transform.apply(to - side), transform.apply(to + side),
                       transform.apply(from + side)};
    for (Vec2& p : corners)
        p += {half, half};
    add_quad(nullptr, corners, {{0, 0}, {0, 0}, {0, 0}, {0, 0}}, color);
}

}  // namespace maze

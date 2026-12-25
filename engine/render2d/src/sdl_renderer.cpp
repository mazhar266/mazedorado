#include "sdl_renderer.hpp"

#include <algorithm>
#include <cmath>

#include "maze/core/log.hpp"
#include "maze/platform/window.hpp"
#include "surface.hpp"

namespace maze {

namespace {

SDL_FColor to_sdl(Color c) {
    return {static_cast<float>(c.r) / 255.0f, static_cast<float>(c.g) / 255.0f, static_cast<float>(c.b) / 255.0f,
            static_cast<float>(c.a) / 255.0f};
}

constexpr int kMaxAtlasPages = 4;

}  // namespace

// --- Resources ---------------------------------------------------------------

RendererShared::~RendererShared() {
    if (ttf_started) TTF_Quit();
}

SdlTexture::SdlTexture(std::shared_ptr<RendererShared> shared, SDL_Texture* texture, TextureFilter filter)
    : shared_(std::move(shared)), texture_(texture), filter_(filter) {
    float w = 0.0f, h = 0.0f;
    SDL_GetTextureSize(texture, &w, &h);
    width_ = static_cast<int>(w);
    height_ = static_cast<int>(h);
}

SdlTexture::~SdlTexture() {
    if (!shared_->renderer) return;   // SDL_DestroyRenderer destroyed it
    shared_->renderer->texture_destroyed(texture_);
    SDL_DestroyTexture(texture_);
}

GlyphAtlas::Slot GlyphAtlas::add(SDL_Renderer* renderer, const SDL_Surface& picture) {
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
        SDL_Texture* texture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, kPageSize, kPageSize);
        if (!texture) return {};
        // Transparent white, so that scaled glyphs get no dark edge.
        const std::vector<std::uint32_t> empty(static_cast<std::size_t>(kPageSize) * kPageSize, 0x00FFFFFFu);
        SDL_UpdateTexture(texture, nullptr, empty.data(), kPageSize * 4);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
        pages_.push_back({texture});
        page = &pages_.back();
    }
    const SDL_Rect rect{page->x, page->y, picture.w, picture.h};
    if (!SDL_UpdateTexture(page->texture, &rect, picture.pixels, picture.pitch)) return {};
    page->x += w;
    page->row = std::max(page->row, h);
    return {page->texture,
            {static_cast<float>(rect.x), static_cast<float>(rect.y), static_cast<float>(rect.w),
             static_cast<float>(rect.h)}};
}

void GlyphAtlas::clear() {
    for (Page& p : pages_)
        SDL_DestroyTexture(p.texture);
    pages_.clear();
}

// --- Renderer ----------------------------------------------------------------

Result<std::unique_ptr<Renderer2D>> create_renderer(Window& window, const RendererConfig& config) {
    if (config.virtual_width <= 0 || config.virtual_height <= 0) return Error{"the virtual size must be positive"};
    SDL_Renderer* sdl = SDL_CreateRenderer(window.native(), nullptr);
    if (!sdl) return Error{std::string("cannot create a renderer: ") + SDL_GetError()};
    if (!SDL_SetRenderVSync(sdl, config.vsync ? 1 : 0) && config.vsync) {
        log::debug("vsync is not available: {}", SDL_GetError());
    }
    const char* name = SDL_GetRendererName(sdl);
    log::info("renderer: {}", name ? name : "unknown");
    std::unique_ptr<Renderer2D> renderer = std::make_unique<SdlRenderer>(window, sdl, config);
    return renderer;
}

SdlRenderer::SdlRenderer(Window& window, SDL_Renderer* renderer, const RendererConfig& config)
    : window_(window), sdl_(renderer), shared_(std::make_shared<RendererShared>()),
      virtual_size_{static_cast<float>(config.virtual_width), static_cast<float>(config.virtual_height)} {
    shared_->renderer = this;
    const char* name = SDL_GetRendererName(sdl_);
    software_ = name && std::string_view(name) == SDL_SOFTWARE_RENDERER;
    SDL_SetRenderTextureAddressMode(sdl_, SDL_TEXTURE_ADDRESS_CLAMP, SDL_TEXTURE_ADDRESS_CLAMP);
    set_target(nullptr);
}

SdlRenderer::~SdlRenderer() {
    for (FontFile* font : shared_->fonts)
        font->forget_glyphs();
    atlas_.clear();
    shared_->renderer = nullptr;
    SDL_DestroyRenderer(sdl_);
}

Result<std::unique_ptr<Texture>> SdlRenderer::create_texture(const Image& image, TextureFilter filter) {
    if (!valid_image(image)) return Error{"the image has no valid size"};
    SDL_Texture* texture =
        SDL_CreateTexture(sdl_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, image.width, image.height);
    if (!texture) {
        return Error{std::format("cannot create a texture of {} x {}: {}", image.width, image.height, SDL_GetError())};
    }
    if (!SDL_UpdateTexture(texture, nullptr, image.rgba.data(), image.width * 4)) {
        const std::string error = SDL_GetError();
        SDL_DestroyTexture(texture);
        return Error{"cannot fill a texture: " + error};
    }
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture, filter == TextureFilter::Linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    std::unique_ptr<Texture> out = std::make_unique<SdlTexture>(shared_, texture, filter);
    return out;
}

Result<std::unique_ptr<RenderTarget>> SdlRenderer::create_target(int width, int height) {
    if (width <= 0 || height <= 0) return Error{"the size of a render target must be positive"};
    SDL_Texture* texture = SDL_CreateTexture(sdl_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, width, height);
    if (!texture)
        return Error{std::format("cannot create a render target of {} x {}: {}", width, height, SDL_GetError())};
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    std::unique_ptr<RenderTarget> out = std::make_unique<SdlRenderTarget>(shared_, texture);
    return out;
}

Result<std::unique_ptr<Font>> SdlRenderer::create_font(std::vector<std::byte> file) {
    if (!shared_->ttf_started) {
        if (!TTF_Init()) return Error{std::string("cannot start SDL_ttf: ") + SDL_GetError()};
        shared_->ttf_started = true;
    }
    if (file.empty()) return Error{"the font file is empty"};
    auto font = std::make_unique<FontFile>(shared_, std::move(file));
    if (!font->face(16.0f)) return Error{std::string("cannot read the font: ") + SDL_GetError()};
    return std::unique_ptr<Font>(std::move(font));
}

void SdlRenderer::texture_destroyed(SDL_Texture* texture) {
    if (target_ && target_->texture().native() == texture) set_target(nullptr);
    if (batch_texture_ == texture) flush();
}

SdlRenderer::ScreenRect SdlRenderer::screen_rect() const {
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(sdl_, &w, &h);
    ScreenRect out;
    out.scale = std::min(static_cast<float>(w) / virtual_size_.x, static_cast<float>(h) / virtual_size_.y);
    if (!(out.scale > 0.0f)) out.scale = 1.0f;       // minimized window
    out.rect.w = static_cast<int>(std::lround(virtual_size_.x * out.scale));
    out.rect.h = static_cast<int>(std::lround(virtual_size_.y * out.scale));
    out.rect.x = (w - out.rect.w) / 2;
    out.rect.y = (h - out.rect.h) / 2;
    return out;
}

Rect SdlRenderer::screen_rect_in_window() const {
    const ScreenRect screen = screen_rect();
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(sdl_, &w, &h);
    if (w <= 0 || h <= 0) return {0.0f, 0.0f, virtual_size_.x, virtual_size_.y};
    const Vec2 window = window_.size();
    const float sx = window.x / static_cast<float>(w), sy = window.y / static_cast<float>(h);
    return {static_cast<float>(screen.rect.x) * sx, static_cast<float>(screen.rect.y) * sy,
            static_cast<float>(screen.rect.w) * sx, static_cast<float>(screen.rect.h) * sy};
}

void SdlRenderer::begin_frame(Color color) {
    vertices_.clear();
    indices_.clear();
    set_target(nullptr);
    // The bars beside the virtual screen are black.
    SDL_SetRenderClipRect(sdl_, nullptr);
    SDL_SetRenderDrawColor(sdl_, 0, 0, 0, 255);
    SDL_RenderClear(sdl_);
    set_target(nullptr);
    clear(color);
    stats_ = {};
}

void SdlRenderer::set_target(RenderTarget* target) {
    flush();
    target_ = target;
    SDL_SetRenderTarget(sdl_, target ? static_cast<SDL_Texture*>(target->texture().native()) : nullptr);
    SDL_SetRenderViewport(sdl_, nullptr);
    SDL_SetRenderScale(sdl_, 1.0f, 1.0f);
    if (target) {
        SDL_SetRenderClipRect(sdl_, nullptr);
        base_ = {};
        screen_scale_ = 1.0f;
    } else {
        const ScreenRect screen = screen_rect();
        SDL_SetRenderClipRect(sdl_, &screen.rect);
        screen_scale_ = screen.scale;
        base_ = {screen.scale,
                 0.0f,
                 0.0f,
                 screen.scale,
                 static_cast<float>(screen.rect.x),
                 static_cast<float>(screen.rect.y)};
    }
    transform_ = base_;
}

void SdlRenderer::clear(Color color) {
    vertices_.clear();
    indices_.clear();
    SDL_SetRenderDrawBlendMode(sdl_, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(sdl_, color.r, color.g, color.b, color.a);
    SDL_RenderFillRect(sdl_, nullptr);               // unlike SDL_RenderClear, keeps to the clip rectangle
}

void SdlRenderer::set_view(const CameraView& view) {
    const SinCos r = sin_cos(-view.rotation);
    const float zoom = view.zoom;
    const Vec2 t = turn(-view.center * zoom, r) + view.viewport * 0.5f;
    transform_ = Affine::combine(base_, {r.c * zoom, r.s * zoom, -r.s * zoom, r.c * zoom, t.x, t.y});
}

void SdlRenderer::set_screen_space() { transform_ = base_; }

void SdlRenderer::begin_overlay() {
    set_target(nullptr);
    SDL_SetRenderClipRect(sdl_, nullptr);
    base_ = transform_ = {};
    screen_scale_ = 1.0f;
}

void SdlRenderer::flush() {
    if (indices_.empty()) return;
    SDL_SetRenderDrawBlendMode(sdl_, SDL_BLENDMODE_BLEND);
    if (!SDL_RenderGeometry(sdl_, batch_texture_, vertices_.data(), static_cast<int>(vertices_.size()), indices_.data(),
                            static_cast<int>(indices_.size()))) {
        log::error("drawing failed: {}", SDL_GetError());
    }
    ++stats_.draw_calls;
    vertices_.clear();
    indices_.clear();
}

void SdlRenderer::present() {
    if (target_) set_target(nullptr);
    flush();
    SDL_RenderPresent(sdl_);
}

Result<Image> SdlRenderer::read_pixels() {
    flush();
    SurfacePtr surface(SDL_RenderReadPixels(sdl_, nullptr));
    if (surface) surface.reset(SDL_ConvertSurface(surface.get(), SDL_PIXELFORMAT_RGBA32));
    if (!surface) return Error{std::string("cannot read the picture: ") + SDL_GetError()};
    Image image = image_from_surface(*surface);
    if (!target_) {
        for (std::size_t i = 3; i < image.rgba.size(); i += 4)
            image.rgba[i] = 255;   // undefined for windows
    }
    return image;
}

// --- Batching ----------------------------------------------------------------

void SdlRenderer::use_texture(SDL_Texture* texture) {
    if (texture != batch_texture_) flush();
    batch_texture_ = texture;
}

void SdlRenderer::add_vertex(Vec2 p, SDL_FColor color, SDL_FPoint uv) {
    // The software renderer cuts off fractions; round to get the same pixels as a GPU.
    if (software_) p = {std::floor(p.x + 0.5f), std::floor(p.y + 0.5f)};
    vertices_.push_back({{p.x, p.y}, color, uv});
}

void SdlRenderer::add_quad(SDL_Texture* texture, const Vec2 (&corners)[4], const SDL_FPoint (&uv)[4], Color color) {
    use_texture(texture);
    static constexpr int kOrder[6] = {0, 1, 2, 0, 2, 3};
    const SDL_FColor c = to_sdl(color);
    const int first = static_cast<int>(vertices_.size());
    // SDL's software renderer turns two triangles that share vertices into an upright rectangle and then loses
    // rotations by 90 degrees. Separate vertices prevent that.
    if (software_ && texture && corners[0].y != corners[1].y) {
        for (int i = 0; i < 6; ++i) {
            add_vertex(corners[kOrder[i]], c, uv[kOrder[i]]);
            indices_.push_back(first + i);
        }
    } else {
        for (int i = 0; i < 4; ++i)
            add_vertex(corners[i], c, uv[i]);
        for (const int i : kOrder)
            indices_.push_back(first + i);
    }
    ++stats_.sprites;
}

void SdlRenderer::draw_sprite(const SpriteDraw& s) {
    if (!s.texture || s.color.a == 0) return;
    const float tw = static_cast<float>(s.texture->width()), th = static_cast<float>(s.texture->height());
    Rect r = s.region;
    if (r.empty()) r = {0.0f, 0.0f, tw, th};

    // Keep samples inside the region, so that neighbours in the picture do not show at the edges.
    const auto* own = static_cast<const SdlTexture*>(s.texture);
    const float inset = own->filter() == TextureFilter::Linear ? 0.5f : 0.02f;
    const auto range = [&](float start, float length, float total, float& u0, float& u1) {
        const float end = start + length;
        if (start <= 0.0f && end >= total) {
            u0 = 0.0f;
            u1 = 1.0f;
        } else if (software_) {      // cuts off fractions of the position and of the length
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
        corners[i] = transform_.apply(s.position + turn(local[i], turned));
    const SDL_FPoint uv[4] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
    add_quad(static_cast<SDL_Texture*>(s.texture->native()), corners, uv, s.color);
}

// --- Text --------------------------------------------------------------------

const Glyph* SdlRenderer::glyph(FontFile& font, FontFace& face, std::uint32_t index, bool hinted, int shift) {
    auto& glyphs = hinted ? face.hinted_glyphs : face.exact_glyphs;
    const std::uint32_t key = hinted ? index : index * FontFace::kFine + static_cast<std::uint32_t>(shift);
    if (const auto it = glyphs.find(key); it != glyphs.end()) return &it->second;
    Glyph g;
    if (const FontFile::Picture picture = font.picture(face, index, hinted, shift); picture.surface) {
        GlyphAtlas::Slot slot = atlas_.add(sdl_, *picture.surface);
        if (!slot.texture) {
            // Full: draw what waits, then start again with an empty atlas.
            flush();
            atlas_.clear();
            for (FontFile* f : shared_->fonts)
                f->forget_glyphs();
            slot = atlas_.add(sdl_, *picture.surface);
        }
        g = {slot.texture, slot.region, picture.offset};
    }
    return &(glyphs[key] = g);
}

void SdlRenderer::draw_text(const TextDraw& t) {
    auto* font = dynamic_cast<FontFile*>(const_cast<Font*>(t.font));
    if (!font || t.color.a == 0) return;
    const std::shared_ptr<const TextLayout> kept = font->layout(t.text, t.size, t.wrap_width, t.direction, t.align);
    const TextLayout& layout = *kept;
    if (layout.glyphs.empty()) return;

    // Text units, from the top left corner of the text, to pixels.
    Affine m = Affine::combine(transform_, Affine::make(t.position, t.rotation, t.scale));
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
        const SDL_FPoint uv[4] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
        add_quad(g->texture, corners, uv, t.color);
    }
}

Vec2 SdlRenderer::measure_text(const Font& font, std::string_view text, float size, float wrap_width) {
    return measure_font_text(font, text, size, wrap_width);
}

// --- Shapes ------------------------------------------------------------------

float SdlRenderer::pixels_per_unit() const { return length(Vec2{transform_.a, transform_.b}); }

float SdlRenderer::line_width() const {
    const float per_unit = pixels_per_unit();
    return per_unit > 0.0f ? std::max(1.0f, std::round(screen_scale_)) / per_unit : 1.0f;
}

void SdlRenderer::fill_rect(const Rect& rect, float rotation, Color color) {
    if (rect.empty() || color.a == 0) return;
    const SinCos r = sin_cos(rotation);
    const Vec2 half{rect.w * 0.5f, rect.h * 0.5f};
    const Vec2 local[4] = {-half, {half.x, -half.y}, half, {-half.x, half.y}};
    Vec2 corners[4];
    for (int i = 0; i < 4; ++i)
        corners[i] = transform_.apply(rect.center() + turn(local[i], r));
    add_quad(nullptr, corners, {{0, 0}, {0, 0}, {0, 0}, {0, 0}}, color);
}

// A closed band between two outlines with the same number of points.
void SdlRenderer::add_ring(const std::vector<Vec2>& outer, const std::vector<Vec2>& inner, Color color) {
    use_texture(nullptr);
    const SDL_FColor c = to_sdl(color);
    const int first = static_cast<int>(vertices_.size());
    const int n = static_cast<int>(outer.size());
    for (int i = 0; i < n; ++i) {
        add_vertex(transform_.apply(outer[static_cast<std::size_t>(i)]), c, {0.0f, 0.0f});
        add_vertex(transform_.apply(inner[static_cast<std::size_t>(i)]), c, {0.0f, 0.0f});
    }
    for (int i = 0; i < n; ++i) {
        const int a = first + 2 * i, b = first + 2 * ((i + 1) % n);
        for (const int k : {a, b, b + 1, a, b + 1, a + 1})
            indices_.push_back(k);
    }
    ++stats_.sprites;
}

void SdlRenderer::outline_rect(const Rect& rect, float rotation, Color color) {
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

std::vector<Vec2> SdlRenderer::circle_points(Vec2 center, float radius) const {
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

void SdlRenderer::fill_circle(Vec2 center, float radius, Color color) {
    if (!(radius > 0.0f) || color.a == 0) return;
    use_texture(nullptr);
    const std::vector<Vec2> points = circle_points(center, radius);
    const SDL_FColor c = to_sdl(color);
    const int first = static_cast<int>(vertices_.size());
    for (const Vec2 p : points)
        add_vertex(transform_.apply(p), c, {0.0f, 0.0f});
    for (int i = 1; i + 1 < static_cast<int>(points.size()); ++i) {
        for (const int k : {first, first + i, first + i + 1})
            indices_.push_back(k);
    }
    ++stats_.sprites;
}

void SdlRenderer::outline_circle(Vec2 center, float radius, Color color) {
    if (!(radius > 0.0f) || color.a == 0) return;
    const float width = line_width();
    if (radius <= width) return fill_circle(center, radius, color);
    const std::vector<Vec2> outer = circle_points(center, radius);
    std::vector<Vec2> inner = outer;
    for (Vec2& p : inner)
        p = center + (p - center) * ((radius - width) / radius);
    add_ring(outer, inner, color);
}

void SdlRenderer::draw_line(Vec2 from, Vec2 to, Color color) {
    if (color.a == 0) return;
    const float width = line_width();
    const Vec2 d = to - from;
    const float len = length(d);
    if (!(len > 0.0f)) return fill_rect({from.x - width * 0.5f, from.y - width * 0.5f, width, width}, 0.0f, color);
    if (software_) {
        // Rounding could make a thin line vanish; keep it one pixel wide along its shorter axis.
        const Vec2 a = transform_.apply(from), b = transform_.apply(to);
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
    const float half = std::max(1.0f, std::round(screen_scale_)) * 0.5f;
    Vec2 corners[4] = {transform_.apply(from - side), transform_.apply(to - side), transform_.apply(to + side),
                       transform_.apply(from + side)};
    for (Vec2& p : corners)
        p += {half, half};
    add_quad(nullptr, corners, {{0, 0}, {0, 0}, {0, 0}, {0, 0}}, color);
}

}  // namespace maze

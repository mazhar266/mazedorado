#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <format>
#include <vector>

#include "maze/core/log.hpp"
#include "maze/core/profiler.hpp"
#include "maze/platform/window.hpp"
#include "maze/render3d/gpu_renderer_2d.hpp"
#include "shaders/renderer2d.hpp"

namespace maze {
namespace {

constexpr gpu::Format kFormat = gpu::Format::RGBA8Unorm;
constexpr gpu::Format kSrgbFormat = gpu::Format::RGBA8Srgb;

struct Screen {
    Vec2 scale;
    Vec2 offset;
};

struct Picture : GpuTexture2D {
    gpu::BindGroup group;
    mutable bool drawn_into = false;  // needs a change of state before it is read
};

class GpuRenderer;

class GpuTexture final : public BatchTexture {
public:
    // `renderer` points to nullptr once the renderer is gone, so that both can be destroyed in any order.
    GpuTexture(std::shared_ptr<GpuRenderer*> renderer, const Picture& picture, int width, int height)
        : renderer_(std::move(renderer)), picture_(picture), width_(width), height_(height) {}
    ~GpuTexture() override;
    GpuTexture(const GpuTexture&) = delete;
    GpuTexture& operator=(const GpuTexture&) = delete;
    int width() const override { return width_; }
    int height() const override { return height_; }
    void* native() const override { return const_cast<GpuTexture2D*>(static_cast<const GpuTexture2D*>(&picture_)); }
    TextureFilter filter() const override { return picture_.filter; }
    const Picture& picture() const { return picture_; }

private:
    std::shared_ptr<GpuRenderer*> renderer_;
    Picture picture_;
    int width_ = 0;
    int height_ = 0;
};

class GpuRenderTarget final : public RenderTarget {
public:
    GpuRenderTarget(std::shared_ptr<GpuRenderer*> renderer, const Picture& picture, int width, int height)
        : texture_(std::move(renderer), picture, width, height) {}
    const Texture& texture() const override { return texture_; }
    const Picture& picture() const { return texture_.picture(); }

private:
    GpuTexture texture_;
};

class GpuRenderer final : public GpuRenderer2D {
public:
    GpuRenderer(gpu::Device& device, gpu::SwapChain* screen, const RendererConfig& config, const Window* window);
    ~GpuRenderer() override;
    Result<void> init();

    Result<std::unique_ptr<Texture>> create_texture(const Image& image, TextureFilter filter) override;
    Result<std::unique_ptr<RenderTarget>> create_target(int width, int height) override;

    void begin_frame(Color clear) override;
    void set_target(RenderTarget* target) override;
    void clear(Color color) override;
    void begin_overlay() override;
    void present() override;
    Result<Image> read_pixels() override;
    void* native() const override { return const_cast<GpuRenderer2D*>(static_cast<const GpuRenderer2D*>(this)); }

    gpu::Device& device() const override { return device_; }
    Vec2 picture_size() const override { return output_size(); }
    GpuTarget2D begin_foreign() override;
    bool working() const override { return working_ && !device_.lost(); }

    void forget(const GpuTexture& texture);  // it is about to be destroyed

protected:
    Vec2 output_size() const override;
    Vec2 window_size() const override;
    void draw_batch(void* texture, std::span<const BatchVertex> vertices, std::span<const int> indices) override;
    void* create_glyph_page(int size) override;
    bool update_glyph_page(void* page, int x, int y, int width, int height, const void* bgra, int row_bytes) override;
    void destroy_glyph_page(void* page) override;

private:
    Result<Picture> create_picture(const gpu::TextureDesc& desc, std::span<const std::byte> pixels,
                                   TextureFilter filter);
    void destroy_picture(const Picture& picture);
    Result<void> resize(int width, int height);
    Vec2 wanted_size() const;
    gpu::CommandList& commands();  // starts the frame if needed
    void begin_pass(gpu::Load load);
    void end_pass();
    void make_readable(const Picture& picture);
    void draw(gpu::Pipeline pipeline, const Picture& picture, std::span<const BatchVertex> vertices,
              std::span<const int> indices);
    void show(gpu::CommandList& list);
    void end_frame();
    gpu::BindGroup sampler_group(TextureFilter filter) const {
        return samplers_[filter == TextureFilter::Linear ? 1 : 0];
    }
    const Picture& target() const { return target_ ? target_->picture() : picture_; }

    gpu::Device& device_;
    gpu::SwapChain* screen_;
    const Window* window_;
    std::shared_ptr<GpuRenderer*> alive_;

    gpu::PipelineLayout layout_;
    gpu::Pipeline blend_, replace_, to_window_;
    gpu::Format window_format_ = gpu::Format::Unknown;
    gpu::Sampler native_samplers_[2];
    gpu::BindGroup samplers_[2];  // nearest, linear
    Picture white_;

    Picture picture_;  // of the window
    int width_ = 0, height_ = 0;

    const GpuRenderTarget* target_ = nullptr;
    int target_width_ = 0, target_height_ = 0;
    Rect clip_;
    bool in_frame_ = false;
    bool in_pass_ = false;
    bool working_ = true;
    gpu::CommandList* list_ = nullptr;  // while in_frame_
    gpu::Pipeline pipeline_;  // set in this pass
};

GpuTexture::~GpuTexture() {
    if (*renderer_) (*renderer_)->forget(*this);
}

GpuRenderer::GpuRenderer(gpu::Device& device, gpu::SwapChain* screen, const RendererConfig& config,
                         const Window* window)
    : GpuRenderer2D(config, false), device_(device), screen_(screen), window_(window),
      alive_(std::make_shared<GpuRenderer*>(this)) {}

GpuRenderer::~GpuRenderer() {
    if (in_frame_) {
        // Nobody will see this frame, but the device needs its end.
        drop_batch();
        end_pass();
        end_frame();
    }
    release_glyphs();
    *alive_ = nullptr;
    destroy_picture(picture_);
    destroy_picture(white_);
    for (int i = 0; i < 2; ++i) {
        device_.destroy(samplers_[i]);
        device_.destroy(native_samplers_[i]);
    }
    for (const gpu::Pipeline pipeline : {blend_, replace_, to_window_})
        device_.destroy(pipeline);
}

Result<void> GpuRenderer::init() {
    const Result<gpu::PipelineLayout> layout =
        device_.create_pipeline_layout({.push_constants = sizeof(Screen),
                                        .groups = {{{{.type = gpu::BindingType::Texture, .slot = 0}}},
                                                   {{{.type = gpu::BindingType::Sampler, .slot = 0}}}},
                                        .name = "2D"});
    if (!layout) return Error{layout.error()};
    layout_ = layout.value();
    for (const auto& [pipeline, blend] : {std::pair{&blend_, gpu::Blend::Alpha}, {&replace_, gpu::Blend::None}}) {
        const Result<gpu::Pipeline> created = device_.create_graphics_pipeline(
            {.layout = layout_,
             .shaders = {shaders::renderer2d::vertexMain, shaders::renderer2d::fragmentMain},
             .attributes = {{.location = 0,
                             .format = gpu::Format::RG32Float,
                             .offset = offsetof(BatchVertex, position)},
                            {.location = 1, .format = gpu::Format::RGBA32Float, .offset = offsetof(BatchVertex, color)},
                            {.location = 2, .format = gpu::Format::RG32Float, .offset = offsetof(BatchVertex, uv)}},
             .vertex_buffers = {{.stride = sizeof(BatchVertex)}},
             .cull = gpu::Cull::None,
             .colors = {{.format = kFormat, .blend = blend}},
             .name = "2D"});
        if (!created) return Error{created.error()};
        *pipeline = created.value();
    }
    for (std::size_t i = 0; i < 2; ++i) {
        const gpu::Filter filter = i == 0 ? gpu::Filter::Nearest : gpu::Filter::Linear;
        const Result<gpu::Sampler> sampler = device_.create_sampler({.min = filter,
                                                                     .mag = filter,
                                                                     .mip = gpu::Filter::Nearest,
                                                                     .address_u = gpu::AddressMode::ClampToEdge,
                                                                     .address_v = gpu::AddressMode::ClampToEdge,
                                                                     .address_w = gpu::AddressMode::ClampToEdge,
                                                                     .name = i == 0 ? "2D nearest" : "2D linear"});
        if (!sampler) return Error{sampler.error()};
        native_samplers_[i] = sampler.value();
        const std::array entries{gpu::BindGroupEntry::sampling(0, sampler.value())};
        const Result<gpu::BindGroup> group = device_.create_bind_group(layout_, 2, entries);
        if (!group) return Error{group.error()};
        samplers_[i] = group.value();
    }
    constexpr std::array<std::byte, 4> kWhite{std::byte{255}, std::byte{255}, std::byte{255}, std::byte{255}};
    Result<Picture> white = create_picture({.name = "white"}, kWhite, TextureFilter::Nearest);
    if (!white) return Error{white.error()};
    white_ = white.value();

    const Vec2 size = wanted_size();
    if (const Result<void> made = resize(std::max(1, static_cast<int>(size.x)), std::max(1, static_cast<int>(size.y)));
        !made) {
        return Error{made.error()};
    }
    set_target(nullptr);
    return {};
}

// --- Textures ------------------------------------------------------------------

Result<Picture> GpuRenderer::create_picture(const gpu::TextureDesc& desc, std::span<const std::byte> pixels,
                                            TextureFilter filter) {
    const Result<gpu::Texture> texture = device_.create_texture(desc, {&pixels, 1});
    if (!texture) return Error{texture.error()};
    Picture picture;
    picture.texture = texture.value();
    picture.filter = filter;
    const std::array entries{gpu::BindGroupEntry::sampled(0, {picture.texture})};
    const Result<gpu::BindGroup> group = device_.create_bind_group(layout_, 1, entries);
    if (!group) {
        device_.destroy(picture.texture);
        return Error{group.error()};
    }
    picture.group = group.value();
    return picture;
}

void GpuRenderer::destroy_picture(const Picture& picture) {
    if (picture.group) device_.destroy(picture.group);
    if (picture.texture) device_.destroy(picture.texture);
}

Result<std::unique_ptr<Texture>> GpuRenderer::create_texture(const Image& image, TextureFilter filter) {
    if (image.width <= 0 || image.height <= 0 ||
        image.rgba.size() != static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height) * 4) {
        return Error{"the image has no valid size"};
    }
    const Result<Picture> picture =
        create_picture({.format = kFormat, .width = image.width, .height = image.height, .name = "2D texture"},
                       std::as_bytes(std::span(image.rgba)), filter);
    if (!picture) {
        return Error{std::format("cannot create a texture of {} x {}: {}", image.width, image.height, picture.error())};
    }
    return std::unique_ptr<Texture>(std::make_unique<GpuTexture>(alive_, picture.value(), image.width, image.height));
}

Result<std::unique_ptr<RenderTarget>> GpuRenderer::create_target(int width, int height) {
    if (width <= 0 || height <= 0) return Error{"the size of a render target must be positive"};
    // Transparent, so that it can be drawn before something was drawn into it.
    const std::vector<std::byte> empty(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    const Result<Picture> picture =
        create_picture({.format = kFormat,
                        .width = width,
                        .height = height,
                        .usage = gpu::TextureUsage::ShaderRead | gpu::TextureUsage::ColorTarget,
                        .name = "2D target"},
                       empty, TextureFilter::Nearest);
    if (!picture) {
        return Error{std::format("cannot create a render target of {} x {}: {}", width, height, picture.error())};
    }
    return std::unique_ptr<RenderTarget>(std::make_unique<GpuRenderTarget>(alive_, picture.value(), width, height));
}

void GpuRenderer::forget(const GpuTexture& texture) {
    if (target_ && &target_->texture() == &texture) set_target(nullptr);
    texture_destroyed(texture.native());
    destroy_picture(texture.picture());
}

void* GpuRenderer::create_glyph_page(int size) {
    std::vector<std::byte> empty(static_cast<std::size_t>(size) * static_cast<std::size_t>(size) * 4, std::byte{255});
    for (std::size_t i = 3; i < empty.size(); i += 4)
        empty[i] = std::byte{0};
    const Result<Picture> picture =
        create_picture({.format = gpu::Format::BGRA8Unorm, .width = size, .height = size, .name = "glyphs"}, empty,
                       TextureFilter::Linear);
    if (!picture) {
        log::error("cannot create a texture for text: {}", picture.error());
        return nullptr;
    }
    return static_cast<GpuTexture2D*>(new Picture(picture.value()));
}

bool GpuRenderer::update_glyph_page(void* page, int x, int y, int width, int height, const void* bgra, int row_bytes) {
    const std::size_t row = static_cast<std::size_t>(width) * 4;
    std::vector<std::byte> pixels(row * static_cast<std::size_t>(height));
    for (int i = 0; i < height; ++i) {
        std::memcpy(pixels.data() + static_cast<std::size_t>(i) * row,
                    static_cast<const std::byte*>(bgra) + static_cast<std::ptrdiff_t>(i) * row_bytes, row);
    }
    // The copy runs before all drawing of this frame. That is right, because only free places are filled.
    const Result<void> result = device_.update_texture(static_cast<GpuTexture2D*>(page)->texture,
                                                       {.x = x, .y = y, .width = width, .height = height}, pixels);
    if (!result) log::error("cannot store a letter: {}", result.error());
    return result.ok();
}

void GpuRenderer::destroy_glyph_page(void* page) {
    const auto* picture = static_cast<Picture*>(static_cast<GpuTexture2D*>(page));
    destroy_picture(*picture);
    delete picture;
}

// --- Frame -----------------------------------------------------------------------

Vec2 GpuRenderer::wanted_size() const { return window_ ? window_->pixel_size() : virtual_size(); }
Vec2 GpuRenderer::output_size() const { return {static_cast<float>(width_), static_cast<float>(height_)}; }
Vec2 GpuRenderer::window_size() const { return window_ ? window_->size() : output_size(); }

Result<void> GpuRenderer::resize(int width, int height) {
    if (width == width_ && height == height_) return {};
    const std::vector<std::byte> empty(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    const Result<Picture> picture =
        create_picture({.format = kFormat,
                        .width = width,
                        .height = height,
                        .usage = gpu::TextureUsage::ShaderRead | gpu::TextureUsage::ColorTarget,
                        .name = "picture of the window"},
                       empty, TextureFilter::Nearest);
    if (!picture) return Error{std::format("cannot draw {} x {} pixels: {}", width, height, picture.error())};
    destroy_picture(picture_);
    picture_ = picture.value();
    width_ = width;
    height_ = height;
    return {};
}

gpu::CommandList& GpuRenderer::commands() {
    if (!in_frame_) {
        MAZE_PROFILE_SCOPE("wait for graphics card");
        list_ = &device_.begin_frame();
        in_frame_ = true;
    }
    return *list_;
}

void GpuRenderer::begin_frame(Color color) {
    drop_batch();
    end_pass();
    stats() = {};
    if (!working()) return;
    // While the window is minimised it has no size; drawing goes on with the last one.
    if (const Vec2 size = wanted_size(); size.x >= 1.0f && size.y >= 1.0f) {
        if (const Result<void> result = resize(static_cast<int>(size.x), static_cast<int>(size.y)); !result)
            log::error("{}", result.error());
    }
    commands();
    set_target(nullptr);
    begin_pass(gpu::Load::Clear);  // the bars beside the virtual screen are black
    clear(color);
}

void GpuRenderer::set_target(RenderTarget* target) {
    flush();
    end_pass();
    if (target_ && in_frame_) make_readable(target_->picture());
    target_ = static_cast<const GpuRenderTarget*>(target);
    if (target) {
        target_width_ = target->texture().width();
        target_height_ = target->texture().height();
        clip_ = {0.0f, 0.0f, static_cast<float>(target_width_), static_cast<float>(target_height_)};
        use_pixels();
        return;
    }
    target_width_ = width_;
    target_height_ = height_;
    const ScreenRect screen = screen_rect();
    clip_ = {static_cast<float>(screen.x), static_cast<float>(screen.y), static_cast<float>(screen.w),
             static_cast<float>(screen.h)};
    use_screen_units();
}

void GpuRenderer::begin_overlay() {
    set_target(nullptr);
    clip_ = {0.0f, 0.0f, static_cast<float>(width_), static_cast<float>(height_)};
    use_pixels();
}

void GpuRenderer::clear(Color color) {
    drop_batch();
    const float x0 = clip_.x, y0 = clip_.y, x1 = x0 + clip_.w, y1 = y0 + clip_.h;
    std::array<BatchVertex, 4> vertices{};
    const std::array<Vec2, 4> corners{{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}};
    for (std::size_t i = 0; i < 4; ++i) {
        vertices[i] = {corners[i],
                       {static_cast<float>(color.r) / 255.0f, static_cast<float>(color.g) / 255.0f,
                        static_cast<float>(color.b) / 255.0f, static_cast<float>(color.a) / 255.0f},
                       {}};
    }
    constexpr std::array<int, 6> kIndices{0, 1, 2, 0, 2, 3};
    draw(replace_, white_, vertices, kIndices);
}

void GpuRenderer::begin_pass(gpu::Load load) {
    gpu::CommandList& list = commands();
    list.begin_label("2D");
    list.transition(target().texture, gpu::State::ColorTarget);
    list.begin_rendering({.colors = {{.view = {target().texture}, .load = load}}});
    list.set_scissor(clip_);
    target().drawn_into = true;
    in_pass_ = true;
    pipeline_ = {};
}

void GpuRenderer::end_pass() {
    if (!in_pass_) return;
    in_pass_ = false;
    list_->end_rendering();
    list_->end_label();
}

void GpuRenderer::make_readable(const Picture& picture) {
    if (!picture.drawn_into) return;
    end_pass();
    commands().transition(picture.texture, gpu::State::ShaderRead);
    picture.drawn_into = false;
}

void GpuRenderer::draw(gpu::Pipeline pipeline, const Picture& picture, std::span<const BatchVertex> vertices,
                       std::span<const int> indices) {
    if (!working()) return;
    if (picture.texture == target().texture) {
        log::error("a render target cannot be drawn into itself");
        return;
    }
    gpu::CommandList& list = commands();
    make_readable(picture);
    const Result<gpu::TransientData> vertex_memory = device_.transient(vertices.size_bytes(), sizeof(BatchVertex));
    const Result<gpu::TransientData> index_memory = device_.transient(indices.size_bytes(), sizeof(int));
    if (!vertex_memory || !index_memory) {
        log::error("drawing failed: {}", (vertex_memory ? index_memory : vertex_memory).error());
        return;
    }
    std::memcpy(vertex_memory.value().bytes.data(), vertices.data(), vertices.size_bytes());
    std::memcpy(index_memory.value().bytes.data(), indices.data(), indices.size_bytes());

    if (!in_pass_) begin_pass(gpu::Load::Keep);
    if (pipeline != pipeline_) {
        const bool first = !pipeline_;
        pipeline_ = pipeline;
        list.set_pipeline(pipeline);
        if (first) {
            const Vec2 scale{2.0f / static_cast<float>(target_width_), -2.0f / static_cast<float>(target_height_)};
            list.push_constants(Screen{scale, {-1.0f, 1.0f}});
        }
    }
    list.bind_group(1, picture.group);
    list.bind_group(2, sampler_group(picture.filter));
    list.set_vertex_buffer(0, vertex_memory.value().buffer, vertex_memory.value().offset);
    list.set_index_buffer(index_memory.value().buffer, index_memory.value().offset);
    list.draw_indexed({.index_count = static_cast<std::uint32_t>(indices.size())});
}

void GpuRenderer::draw_batch(void* texture, std::span<const BatchVertex> vertices, std::span<const int> indices) {
    draw(blend_, texture ? *static_cast<Picture*>(static_cast<GpuTexture2D*>(texture)) : white_, vertices, indices);
}

GpuTarget2D GpuRenderer::begin_foreign() {
    flush();
    end_pass();
    gpu::CommandList& list = commands();
    list.transition(target().texture, gpu::State::ColorTarget);
    target().drawn_into = true;
    return {list, target().texture, kFormat, kSrgbFormat, target_width_, target_height_, clip_};
}

// Copies the picture to the window, if there is something to show it on.
void GpuRenderer::show(gpu::CommandList& list) {
    gpu::Texture window;
    if (screen_) {
        MAZE_PROFILE_SCOPE("wait for window");
        window = screen_->acquire();
    }
    if (!window) return;
    if (window_format_ != screen_->format()) {
        if (to_window_) device_.destroy(to_window_);
        to_window_ = {};
        window_format_ = screen_->format();
        const Result<gpu::Pipeline> pipeline = device_.create_graphics_pipeline(
            {.layout = layout_,
             .shaders = {shaders::renderer2d::windowVertexMain, shaders::renderer2d::windowMain},
             .cull = gpu::Cull::None,
             .colors = {{.format = window_format_}},
             .name = "window"});
        if (!pipeline) {
            log::error("cannot show the picture: {}", pipeline.error());
        } else {
            to_window_ = pipeline.value();
        }
    }
    if (!to_window_) return;
    list.begin_label("window");
    list.transition(picture_.texture, gpu::State::ShaderRead);
    list.transition(window, gpu::State::ColorTarget);
    list.begin_rendering({.colors = {{.view = {window}}}});
    list.set_pipeline(to_window_);
    // Only for one frame after the window changed: then the sizes differ.
    const bool same = screen_->width() == width_ && screen_->height() == height_;
    list.bind_group(1, picture_.group);
    list.bind_group(2, sampler_group(same ? TextureFilter::Nearest : TextureFilter::Linear));
    list.draw({.vertex_count = 3});
    list.end_rendering();
    list.end_label();
}

void GpuRenderer::end_frame() {
    in_frame_ = false;
    const Result<void> result = device_.end_frame();
    if (!result) working_ = false;  // the reason is in the log
}

void GpuRenderer::present() {
    if (target_) set_target(nullptr);
    flush();
    end_pass();
    if (!working() && !in_frame_) return;
    show(commands());
    end_frame();
}

Result<Image> GpuRenderer::read_pixels() {
    flush();
    end_pass();
    // The picture stays, so the frame can be sent in two parts.
    if (in_frame_) end_frame();
    if (!working()) return Error{"cannot read the picture: the graphics card stopped working"};
    Result<gpu::Pixels> pixels = device_.read_texture(target().texture);
    if (!pixels) return Error{"cannot read the picture: " + pixels.error()};
    Image image;
    image.width = pixels.value().width;
    image.height = pixels.value().height;
    image.rgba.resize(pixels.value().data.size());
    std::memcpy(image.rgba.data(), pixels.value().data.data(), image.rgba.size());
    if (!target_) {
        for (std::size_t i = 3; i < image.rgba.size(); i += 4)
            image.rgba[i] = 255;
    }
    return image;
}

}  // namespace

Result<std::unique_ptr<Renderer2D>> create_gpu_renderer_2d(gpu::Device& device, gpu::SwapChain* screen,
                                                           const RendererConfig& config, const Window* window) {
    if (config.virtual_width <= 0 || config.virtual_height <= 0) return Error{"the virtual size must be positive"};
    auto renderer = std::make_unique<GpuRenderer>(device, screen, config, window);
    if (const Result<void> result = renderer->init(); !result) return Error{result.error()};
    return std::unique_ptr<Renderer2D>(std::move(renderer));
}

}  // namespace maze

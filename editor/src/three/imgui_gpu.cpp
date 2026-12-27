#include "three/imgui_gpu.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstring>

#include "maze/core/log.hpp"
#include "maze/render3d/gpu_renderer_2d.hpp"
#include "shaders/imgui_gpu.hpp"

namespace maze::editor {

namespace {

struct Screen {
    Vec2 scale;
    Vec2 offset;
};
static_assert(sizeof(ImDrawIdx) == 2);

// Never called: their addresses are marks in the draw lists. They differ, because linkers join equal functions.
int called = 0;
void reset_state(const ImDrawList*, const ImDrawCmd*) { called = 1; }
void sampler_linear(const ImDrawList*, const ImDrawCmd*) { called = 2; }
void sampler_nearest(const ImDrawList*, const ImDrawCmd*) { called = 3; }
void sampler_from_texture(const ImDrawList*, const ImDrawCmd*) { called = 4; }

class Backend final : public ImGuiGpu {
public:
    explicit Backend(GpuRenderer2D& renderer) : renderer_(renderer), device_(renderer.device()) {}

    ~Backend() override {
        for (ImTextureData* texture : ImGui::GetPlatformIO().Textures)
            if (texture->RefCount == 1) destroy(*texture);
        ImGuiIO& io = ImGui::GetIO();
        io.BackendRendererName = nullptr;
        io.BackendFlags &= ~(ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures);
        ImGui::GetPlatformIO().ClearRendererHandlers();
        device_.destroy(linear_);
        device_.destroy(nearest_);
        device_.destroy(pipeline_);
    }

    Result<void> init() {
        const Result<gpu::PipelineLayout> layout =
            device_.create_pipeline_layout({.push_constants = sizeof(Screen),
                                            .groups = {{{{.type = gpu::BindingType::Texture, .slot = 0},
                                                         {.type = gpu::BindingType::Sampler, .slot = 0}}}},
                                            .name = "editor"});
        if (!layout) return Error{layout.error()};
        layout_ = layout.value();
        for (const auto& [filter, sampler] :
             {std::pair{gpu::Filter::Linear, &linear_}, std::pair{gpu::Filter::Nearest, &nearest_}}) {
            const Result<gpu::Sampler> made = device_.create_sampler({.min = filter,
                                                                      .mag = filter,
                                                                      .address_u = gpu::AddressMode::ClampToEdge,
                                                                      .address_v = gpu::AddressMode::ClampToEdge,
                                                                      .name = "editor"});
            if (!made) return Error{made.error()};
            *sampler = made.value();
        }
        ImGuiIO& io = ImGui::GetIO();
        io.BackendRendererName = "mazedorado";
        io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures;
        ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
        const int largest = static_cast<int>(std::min(device_.capabilities().max_texture_size, 16384u));
        platform.Renderer_TextureMaxWidth = platform.Renderer_TextureMaxHeight = largest;
        platform.DrawCallback_ResetRenderState = reset_state;
        platform.DrawCallback_SetSamplerLinear = sampler_linear;
        platform.DrawCallback_SetSamplerNearest = sampler_nearest;
        platform.DrawCallback_SetSamplerFromTex = sampler_from_texture;
        return {};
    }

    void render(ImDrawData& data) override {
        if (!renderer_.working()) return;
        // Uploads are copied before all commands of the frame, so their place among the commands does not matter.
        if (data.Textures)
            for (ImTextureData* texture : *data.Textures)
                if (texture->Status != ImTextureStatus_OK) update(*texture);
        if (data.TotalIdxCount == 0 || data.DisplaySize.x <= 0.0f || data.DisplaySize.y <= 0.0f) return;
        const Result<gpu::TransientData> vertices =
            device_.transient(static_cast<std::uint64_t>(data.TotalVtxCount) * sizeof(ImDrawVert), sizeof(ImDrawVert));
        const Result<gpu::TransientData> indices =
            device_.transient(static_cast<std::uint64_t>(data.TotalIdxCount) * sizeof(ImDrawIdx), 4);
        if (!vertices || !indices) return log::error("the panels: {}", (vertices ? indices : vertices).error());
        GpuTarget2D target = renderer_.begin_foreign();
        if (!make_pipeline(target.format)) return;
        gpu::CommandList& commands = target.commands;
        commands.begin_label("editor");
        commands.begin_rendering({.colors = {{.view = {.texture = target.texture}, .load = gpu::Load::Keep}}});
        commands.set_pipeline(pipeline_);
        const Vec2 origin{data.DisplayPos.x, data.DisplayPos.y};
        const Vec2 pixels{data.FramebufferScale.x, data.FramebufferScale.y};
        const Vec2 scale{2.0f / data.DisplaySize.x, -2.0f / data.DisplaySize.y};
        commands.push_constants(Screen{scale, {-1.0f - origin.x * scale.x, 1.0f - origin.y * scale.y}});
        commands.set_vertex_buffer(0, vertices.value().buffer, vertices.value().offset);
        commands.set_index_buffer(indices.value().buffer, indices.value().offset, false);

        const Vec2 size{static_cast<float>(target.width), static_cast<float>(target.height)};
        std::uint32_t first_vertex = 0, first_index = 0;
        const GpuTexture2D* bound = nullptr;
        ImDrawCallback sampler = sampler_linear, bound_sampler = nullptr;
        for (const ImDrawList* list : data.CmdLists) {
            const auto vertex_count = static_cast<std::uint32_t>(list->VtxBuffer.Size);
            const auto index_count = static_cast<std::uint32_t>(list->IdxBuffer.Size);
            if (vertex_count == 0 || index_count == 0) continue;
            std::memcpy(vertices.value().bytes.data() + first_vertex * sizeof(ImDrawVert), list->VtxBuffer.Data,
                        vertex_count * sizeof(ImDrawVert));
            std::memcpy(indices.value().bytes.data() + first_index * sizeof(ImDrawIdx), list->IdxBuffer.Data,
                        index_count * sizeof(ImDrawIdx));
            for (const ImDrawCmd& command : list->CmdBuffer) {
                if (command.UserCallback) {
                    if (command.UserCallback == sampler_linear || command.UserCallback == sampler_nearest ||
                        command.UserCallback == sampler_from_texture)
                        sampler = command.UserCallback;
                    else if (command.UserCallback != reset_state)
                        command.UserCallback(list, &command);
                    continue;
                }
                const Vec2 low{std::max((command.ClipRect.x - origin.x) * pixels.x, 0.0f),
                               std::max((command.ClipRect.y - origin.y) * pixels.y, 0.0f)};
                const Vec2 high{std::min((command.ClipRect.z - origin.x) * pixels.x, size.x),
                                std::min((command.ClipRect.w - origin.y) * pixels.y, size.y)};
                if (high.x <= low.x || high.y <= low.y || command.ElemCount == 0) continue;
                const auto* picture = reinterpret_cast<const GpuTexture2D*>(command.GetTexID());
                if (!picture) continue;
                if (picture != bound || sampler != bound_sampler) {
                    const bool nearest = sampler == sampler_nearest ||
                                         (sampler == sampler_from_texture && picture->filter == TextureFilter::Nearest);
                    if (!bind(commands, *picture, nearest ? nearest_ : linear_)) continue;
                    bound = picture;
                    bound_sampler = sampler;
                }
                commands.set_scissor({low.x, low.y, high.x - low.x, high.y - low.y});
                commands.draw_indexed({.index_count = command.ElemCount,
                                       .first_index = first_index + command.IdxOffset,
                                       .vertex_offset = static_cast<std::int32_t>(first_vertex + command.VtxOffset)});
            }
            first_vertex += vertex_count;
            first_index += index_count;
        }
        commands.end_rendering();
        commands.end_label();
    }

private:
    bool make_pipeline(gpu::Format format) {
        if (pipeline_ && format == format_) return true;
        if (pipeline_) device_.destroy(pipeline_);
        const Result<gpu::Pipeline> pipeline = device_.create_graphics_pipeline(
            {.layout = layout_,
             .shaders = {shaders::imgui_gpu::vertexMain, shaders::imgui_gpu::fragmentMain},
             .attributes = {{.location = 0, .format = gpu::Format::RG32Float, .offset = offsetof(ImDrawVert, pos)},
                            {.location = 1, .format = gpu::Format::RG32Float, .offset = offsetof(ImDrawVert, uv)},
                            {.location = 2, .format = gpu::Format::RGBA8Unorm, .offset = offsetof(ImDrawVert, col)}},
             .vertex_buffers = {{.stride = sizeof(ImDrawVert)}},
             .cull = gpu::Cull::None,
             .colors = {{.format = format, .blend = gpu::Blend::Alpha}},
             .name = "editor"});
        pipeline_ = pipeline ? pipeline.value() : gpu::Pipeline{};
        format_ = format;
        if (!pipeline) log::error("the panels cannot be drawn: {}", pipeline.error());
        return pipeline.ok();
    }

    bool bind(gpu::CommandList& commands, const GpuTexture2D& picture, gpu::Sampler sampler) {
        const std::array entries{gpu::BindGroupEntry::sampled(0, {.texture = picture.texture}),
                                 gpu::BindGroupEntry::sampling(0, sampler)};
        const Result<gpu::BindGroup> group = device_.transient_bind_group(layout_, 1, entries);
        if (group) commands.bind_group(1, group.value());
        return group.ok();
    }

    void update(ImTextureData& texture) {
        if (texture.Status == ImTextureStatus_WantCreate) {
            const std::span<const std::byte> pixels(static_cast<const std::byte*>(texture.GetPixels()),
                                                    static_cast<std::size_t>(texture.GetSizeInBytes()));
            const Result<gpu::Texture> created = device_.create_texture(
                {.width = texture.Width, .height = texture.Height, .name = "letters"}, {&pixels, 1});
            if (!created) return log::error("the panels: {}", created.error());
            texture.SetTexID(reinterpret_cast<ImTextureID>(new GpuTexture2D{created.value(), TextureFilter::Linear}));
            texture.SetStatus(ImTextureStatus_OK);
        } else if (texture.Status == ImTextureStatus_WantUpdates) {
            const ImTextureRect& r = texture.UpdateRect;
            const auto row = static_cast<std::size_t>(r.w) * 4;
            std::vector<std::byte> pixels(row * r.h);
            for (int y = 0; y < r.h; ++y)
                std::memcpy(pixels.data() + static_cast<std::size_t>(y) * row, texture.GetPixelsAt(r.x, r.y + y), row);
            const Result<void> updated =
                device_.update_texture(reinterpret_cast<GpuTexture2D*>(texture.TexID)->texture,
                                       {.x = r.x, .y = r.y, .width = r.w, .height = r.h}, pixels);
            if (!updated) log::error("the panels: {}", updated.error());
            texture.SetStatus(ImTextureStatus_OK);
        } else if (texture.Status == ImTextureStatus_WantDestroy && texture.UnusedFrames > 0) {
            destroy(texture);
        }
    }

    void destroy(ImTextureData& texture) {
        if (auto* picture = reinterpret_cast<GpuTexture2D*>(texture.TexID)) {
            device_.destroy(picture->texture);  // freed when the card is done with it
            delete picture;
        }
        texture.SetTexID(ImTextureID_Invalid);
        texture.SetStatus(ImTextureStatus_Destroyed);
    }

    GpuRenderer2D& renderer_;
    gpu::Device& device_;
    gpu::PipelineLayout layout_;
    gpu::Pipeline pipeline_;
    gpu::Format format_ = gpu::Format::Unknown;
    gpu::Sampler linear_, nearest_;
};

}  // namespace

Result<std::unique_ptr<ImGuiGpu>> ImGuiGpu::create(Renderer2D& renderer) {
    auto backend = std::make_unique<Backend>(*static_cast<GpuRenderer2D*>(renderer.native()));
    if (const Result<void> ready = backend->init(); !ready) return Error{ready.error()};
    return std::unique_ptr<ImGuiGpu>(std::move(backend));
}

void lose_graphics(Renderer2D& renderer) {
    static_cast<GpuRenderer2D*>(renderer.native())->device().fail_next_submission();
}

}  // namespace maze::editor

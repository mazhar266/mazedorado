#include "overlay.hpp"

#include <algorithm>
#include <array>
#include <cstring>

#include <SDL3/SDL.h>

#include "maze/core/log.hpp"
#include "shaders/overlay.hpp"

namespace demo {

using namespace maze;
using namespace maze::gpu;

namespace {

struct Screen {
    Vec2 scale;
    Vec2 offset;
};
static_assert(sizeof(ImDrawIdx) == 2);

}  // namespace

Result<std::unique_ptr<Overlay>> Overlay::create(Device& device, Format color) {
    std::unique_ptr<Overlay> overlay(new Overlay(device));
    const Result<PipelineLayout> layout = device.create_pipeline_layout(
        {.push_constants = sizeof(Screen),
         .groups = {{{{.type = BindingType::Texture, .slot = 0}, {.type = BindingType::Sampler, .slot = 0}}}},
         .name = "overlay"});
    if (!layout) return Error{layout.error()};
    overlay->layout_ = layout.value();
    const Result<Pipeline> pipeline = device.create_graphics_pipeline(
        {.layout = layout.value(),
         .shaders = {shaders::overlay::vertexMain, shaders::overlay::fragmentMain},
         .attributes = {{.location = 0, .format = Format::RG32Float, .offset = offsetof(ImDrawVert, pos)},
                        {.location = 1, .format = Format::RG32Float, .offset = offsetof(ImDrawVert, uv)},
                        {.location = 2, .format = Format::RGBA8Unorm, .offset = offsetof(ImDrawVert, col)}},
         .vertex_buffers = {{.stride = sizeof(ImDrawVert)}},
         .cull = Cull::None,
         .colors = {{.format = color, .blend = Blend::Alpha}},
         .name = "overlay"});
    if (!pipeline) return Error{pipeline.error()};
    overlay->pipeline_ = pipeline.value();
    const Result<Sampler> sampler = device.create_sampler(
        {.address_u = AddressMode::ClampToEdge, .address_v = AddressMode::ClampToEdge, .name = "overlay"});
    if (!sampler) return Error{sampler.error()};
    overlay->linear_ = sampler.value();
    return overlay;
}

Overlay::~Overlay() {
    for (const Texture texture : imgui_textures_)
        device_.destroy(texture);
    device_.destroy(text_);
    device_.destroy(linear_);
    device_.destroy(pipeline_);
}

// SDL's small built-in font is enough here. The engine's real text layout is in render2d.
Result<void> Overlay::set_text(std::string_view text) {
    constexpr int kLetter = SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE;
    const std::string line(text);
    const int width = static_cast<int>(line.size()) * kLetter;
    SDL_Surface* surface = SDL_CreateSurface(width, kLetter, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    if (!renderer) {
        SDL_DestroySurface(surface);
        return Error{SDL_GetError()};
    }
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 0);
    SDL_RenderClear(renderer);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderDebugText(renderer, 0, 0, line.c_str());
    SDL_FlushRenderer(renderer);
    std::vector<std::byte> pixels(static_cast<std::size_t>(width * kLetter * 4));
    for (int y = 0; y < kLetter; ++y) {
        std::memcpy(pixels.data() + y * width * 4, static_cast<const std::byte*>(surface->pixels) + y * surface->pitch,
                    static_cast<std::size_t>(width) * 4);
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    const std::span<const std::byte> data(pixels);
    const Result<Texture> texture =
        device_.create_texture({.width = width, .height = kLetter, .name = "text"}, {&data, 1});
    if (!texture) return Error{texture.error()};
    device_.destroy(text_);
    text_ = texture.value();
    return {};
}

// `origin` is the pixel at the top left.
void Overlay::begin(CommandList& commands, Vec2 origin, Vec2 size) {
    commands.set_pipeline(pipeline_);
    const Vec2 scale{2.0f / size.x, -2.0f / size.y};
    commands.push_constants(Screen{scale, {-1.0f - origin.x * scale.x, 1.0f - origin.y * scale.y}});
}

void Overlay::bind_texture(CommandList& commands, Texture texture) {
    const std::array entries{BindGroupEntry::sampled(0, {texture}), BindGroupEntry::sampling(0, linear_)};
    const Result<BindGroup> group = device_.transient_bind_group(layout_, 1, entries);
    if (!group) return log::error("overlay: {}", group.error());
    commands.bind_group(1, group.value());
}

void Overlay::draw_text(CommandList& commands, Vec2 position, float size, Vec2 screen) {
    const TextureDesc* desc = device_.describe(text_);
    if (!desc) return;
    const float width = size * static_cast<float>(desc->width) / static_cast<float>(desc->height);
    const auto corner = [&](float u, float v) {
        return ImDrawVert{{position.x + u * width, position.y + v * size}, {u, v}, IM_COL32_WHITE};
    };
    const std::array vertices{corner(0, 0), corner(0, 1), corner(1, 1), corner(0, 0), corner(1, 1), corner(1, 0)};
    const Result<TransientData> memory = device_.transient(sizeof(vertices), sizeof(ImDrawVert));
    if (!memory) return log::error("overlay: {}", memory.error());
    std::memcpy(memory.value().bytes.data(), vertices.data(), sizeof(vertices));
    begin(commands, {}, screen);
    bind_texture(commands, text_);
    commands.set_vertex_buffer(0, memory.value().buffer, memory.value().offset);
    commands.draw({.vertex_count = 6});
}

void Overlay::update_textures(ImDrawData& data) {
    if (!data.Textures) return;
    for (ImTextureData* texture : *data.Textures) {
        const auto index = static_cast<std::size_t>(texture->TexID) - 1;
        if (texture->Status == ImTextureStatus_WantCreate) {
            const std::span<const std::byte> pixels(static_cast<const std::byte*>(texture->GetPixels()),
                                                    static_cast<std::size_t>(texture->GetSizeInBytes()));
            const Result<Texture> created = device_.create_texture(
                {.width = texture->Width, .height = texture->Height, .name = "Dear ImGui"}, {&pixels, 1});
            if (!created) {
                log::error("overlay: {}", created.error());
                continue;
            }
            imgui_textures_.push_back(created.value());
            texture->SetTexID(static_cast<ImTextureID>(imgui_textures_.size()));
            texture->SetStatus(ImTextureStatus_OK);
        } else if (texture->Status == ImTextureStatus_WantUpdates) {
            const ImTextureRect& r = texture->UpdateRect;
            const auto row = static_cast<std::size_t>(r.w * 4);
            std::vector<std::byte> pixels(row * r.h);
            for (int y = 0; y < r.h; ++y) {
                std::memcpy(pixels.data() + static_cast<std::size_t>(y) * row, texture->GetPixelsAt(r.x, r.y + y), row);
            }
            const Result<void> updated = device_.update_texture(
                imgui_textures_[index], {.x = r.x, .y = r.y, .width = r.w, .height = r.h}, pixels);
            if (!updated) log::error("overlay: {}", updated.error());
            texture->SetStatus(ImTextureStatus_OK);
        } else if (texture->Status == ImTextureStatus_WantDestroy) {
            device_.destroy(imgui_textures_[index]);
            imgui_textures_[index] = {};
            texture->SetTexID(ImTextureID_Invalid);
            texture->SetStatus(ImTextureStatus_Destroyed);
        }
    }
}

void Overlay::draw(CommandList& commands, const ImDrawData& data) {
    if (data.TotalIdxCount == 0) return;
    const Result<TransientData> vertices =
        device_.transient(static_cast<std::uint64_t>(data.TotalVtxCount) * sizeof(ImDrawVert), sizeof(ImDrawVert));
    const Result<TransientData> indices =
        device_.transient(static_cast<std::uint64_t>(data.TotalIdxCount) * sizeof(ImDrawIdx), 4);
    if (!vertices || !indices) return log::error("overlay: {}", (vertices ? indices : vertices).error());
    const Vec2 origin{data.DisplayPos.x, data.DisplayPos.y};
    const Vec2 scale{data.FramebufferScale.x, data.FramebufferScale.y};
    begin(commands, origin, {data.DisplaySize.x, data.DisplaySize.y});
    commands.set_vertex_buffer(0, vertices.value().buffer, vertices.value().offset);
    commands.set_index_buffer(indices.value().buffer, indices.value().offset, false);

    std::uint32_t first_vertex = 0;
    std::uint32_t first_index = 0;
    ImTextureID bound = ImTextureID_Invalid;
    for (const ImDrawList* list : data.CmdLists) {
        const auto vertex_count = static_cast<std::uint32_t>(list->VtxBuffer.Size);
        const auto index_count = static_cast<std::uint32_t>(list->IdxBuffer.Size);
        std::memcpy(vertices.value().bytes.data() + first_vertex * sizeof(ImDrawVert), list->VtxBuffer.Data,
                    vertex_count * sizeof(ImDrawVert));
        std::memcpy(indices.value().bytes.data() + first_index * sizeof(ImDrawIdx), list->IdxBuffer.Data,
                    index_count * sizeof(ImDrawIdx));
        for (const ImDrawCmd& command : list->CmdBuffer) {
            if (command.UserCallback) continue;  // the demo has none
            const Vec2 low{(command.ClipRect.x - origin.x) * scale.x, (command.ClipRect.y - origin.y) * scale.y};
            const Vec2 high{(command.ClipRect.z - origin.x) * scale.x, (command.ClipRect.w - origin.y) * scale.y};
            if (high.x <= low.x || high.y <= low.y) continue;
            const ImTextureID id = command.GetTexID();
            if (id != bound) bind_texture(commands, imgui_textures_[static_cast<std::size_t>(id) - 1]);
            bound = id;
            commands.set_scissor({low.x, low.y, high.x - low.x, high.y - low.y});
            commands.draw_indexed({.index_count = command.ElemCount,
                                   .first_index = first_index + command.IdxOffset,
                                   .vertex_offset = static_cast<std::int32_t>(first_vertex + command.VtxOffset)});
        }
        first_vertex += vertex_count;
        first_index += index_count;
    }
}

}  // namespace demo

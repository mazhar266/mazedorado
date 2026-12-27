#pragma once
// Text and Dear ImGui, drawn through gpu::Device on top of the 3D picture.
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include <imgui.h>

#include "maze/gpu/device.hpp"

namespace demo {

class Overlay {
public:
    static maze::Result<std::unique_ptr<Overlay>> create(maze::gpu::Device& device, maze::gpu::Format color);
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    // One line; replaces the last one. `size` is the height of the letters in pixels.
    maze::Result<void> set_text(std::string_view text);
    // Colours are mixed as in the 2D renderer, so the target must not convert to sRGB.
    void draw_text(maze::gpu::CommandList& commands, maze::Vec2 position, float size, maze::Vec2 screen);

    // Textures of Dear ImGui that are new or have changed. Before begin_rendering.
    void update_textures(ImDrawData& data);
    void draw(maze::gpu::CommandList& commands, const ImDrawData& data);

private:
    explicit Overlay(maze::gpu::Device& device) : device_(device) {}
    void begin(maze::gpu::CommandList& commands, maze::Vec2 origin, maze::Vec2 size);
    void bind_texture(maze::gpu::CommandList& commands, maze::gpu::Texture texture);

    maze::gpu::Device& device_;
    maze::gpu::PipelineLayout layout_;
    maze::gpu::Pipeline pipeline_;
    maze::gpu::Sampler linear_;
    maze::gpu::Texture text_;
    std::vector<maze::gpu::Texture> imgui_textures_;  // ImTextureID is the index plus one
};

}  // namespace demo

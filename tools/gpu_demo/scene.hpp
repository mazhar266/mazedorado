#pragma once
// The 3D part: a turning cube that goes through a ring.
#include <cstdint>
#include <memory>

#include "maze/gpu/device.hpp"

namespace demo {

class Scene {
public:
    // Draws to targets with these formats.
    static maze::Result<std::unique_ptr<Scene>> create(maze::gpu::Device& device, maze::gpu::Format color,
                                                       maze::gpu::Format depth);
    ~Scene();
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    void draw(maze::gpu::CommandList& commands, float aspect, float seconds) const;

private:
    explicit Scene(maze::gpu::Device& device) : device_(device) {}
    struct Mesh {
        maze::gpu::Buffer vertices;
        maze::gpu::Buffer indices;
        std::uint32_t count = 0;
        maze::gpu::Texture texture;
        maze::gpu::BindGroup group;
    };
    maze::gpu::Device& device_;
    maze::gpu::Pipeline pipeline_;
    maze::gpu::Sampler sampler_;
    Mesh cube_;
    Mesh ring_;
};

}  // namespace demo

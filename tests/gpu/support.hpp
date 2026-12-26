#pragma once
#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "maze/gpu/device.hpp"

namespace maze::gpu::test {

// The device of all tests, with validation. nullptr if this machine has none: then the test must return. With
// MAZE_GPU_TESTS=require in the environment that is a failure.
Device* device();

// Fails if validation said anything since the last call.
void expect_no_messages(Device& device);

template <class T> std::span<const std::byte> bytes_of(const std::vector<T>& values) {
    return std::as_bytes(std::span(values));
}

template <class T> T must(Result<T> result) {
    if (!result) FAIL(result.error());
    return std::move(result).value();
}
inline void must(const Result<void>& result) {
    if (!result) FAIL(result.error());
}

// RGBA of one pixel in a picture with 4 bytes per pixel.
using Rgba = std::array<int, 4>;
Rgba pixel(const Pixels& pixels, int x, int y);
bool similar(const Rgba& a, const Rgba& b, int tolerance = 2);

// Layout of the vertices in test.slang, and the push constants.
struct Vertex {
    float position[3];
    float uv[2];
};
struct Push {
    float transform[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};  // column by column
    float tint[4] = {1, 1, 1, 1};
};
GraphicsPipelineDesc vertex_pipeline(PipelineLayout layout, Format target);
// Two triangles from (left, bottom) to (right, top) in clip space, counter-clockwise; uv (0, 0) is the top left.
std::vector<Vertex> quad(float left, float bottom, float right, float top, float depth);

Texture make_target(Device& device, int width, int height, Format format = Format::RGBA8Unorm);

}  // namespace maze::gpu::test

template <> struct doctest::StringMaker<maze::gpu::test::Rgba> {
    static String convert(const maze::gpu::test::Rgba& c) {
        return (std::to_string(c[0]) + "," + std::to_string(c[1]) + "," + std::to_string(c[2]) + "," +
                std::to_string(c[3]))
            .c_str();
    }
};

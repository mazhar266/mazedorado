#include "support.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "shaders/test.hpp"

namespace maze::gpu::test {
namespace {

struct Shared {
    std::unique_ptr<Device> device;
    std::string problem;
    std::size_t seen = 0;
    Shared() {
        Result<std::unique_ptr<Device>> result = Device::create({.validation = true});
        // One line that CI looks for.
        if (result) {
            device = std::move(result).value();
            std::printf("\ngpu tests: device %s (%s)\n", device->capabilities().adapter.c_str(),
                        to_string(device->capabilities().backend));
        } else {
            problem = result.error();
            std::printf("\ngpu tests: skipped, %s\n", problem.c_str());
        }
        std::fflush(stdout);
    }
};
Shared& shared() {
    static Shared instance;
    return instance;
}

}  // namespace

Device* device() {
    Shared& s = shared();
    if (!s.device) {
        const char* wish = std::getenv("MAZE_GPU_TESTS");
        if (wish && std::strcmp(wish, "require") == 0) FAIL("MAZE_GPU_TESTS=require, but: ", s.problem);
        MESSAGE("SKIPPED, no graphics device: ", s.problem);
    }
    return s.device.get();
}

void expect_no_messages(Device& device) {
    std::size_t& seen = shared().seen;
    const std::vector<std::string> messages = device.validation_messages();
    for (; seen < messages.size(); ++seen)
        FAIL_CHECK(messages[seen]);
}

Rgba pixel(const Pixels& pixels, int x, int y) {
    Rgba result{};
    const std::size_t at =
        (static_cast<std::size_t>(y) * static_cast<std::size_t>(pixels.width) + static_cast<std::size_t>(x)) * 4;
    for (std::size_t i = 0; i < 4; ++i)
        result[i] = std::to_integer<int>(pixels.data[at + i]);
    return result;
}

bool similar(const Rgba& a, const Rgba& b, int tolerance) {
    for (std::size_t i = 0; i < 4; ++i) {
        if (std::abs(a[i] - b[i]) > tolerance) return false;
    }
    return true;
}

GraphicsPipelineDesc vertex_pipeline(PipelineLayout layout, Format target) {
    GraphicsPipelineDesc desc;
    desc.layout = layout;
    desc.shaders = {shaders::test::vertexMain, shaders::test::fragmentMain};
    desc.attributes = {{.location = 0, .format = Format::RGB32Float, .offset = 0},
                       {.location = 1, .format = Format::RG32Float, .offset = 12}};
    desc.vertex_buffers = {{.stride = sizeof(Vertex)}};
    desc.colors = {{.format = target}};
    desc.name = "test";
    return desc;
}

std::vector<Vertex> quad(float left, float bottom, float right, float top, float depth) {
    const Vertex a{{left, bottom, depth}, {0, 1}};
    const Vertex b{{right, bottom, depth}, {1, 1}};
    const Vertex c{{right, top, depth}, {1, 0}};
    const Vertex d{{left, top, depth}, {0, 0}};
    return {a, b, c, a, c, d};
}

Texture make_target(Device& device, int width, int height, Format format) {
    return must(device.create_texture({.format = format,
                                       .width = width,
                                       .height = height,
                                       .usage = TextureUsage::ColorTarget | TextureUsage::ShaderRead,
                                       .name = "target"}));
}

}  // namespace maze::gpu::test

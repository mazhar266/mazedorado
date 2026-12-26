// The tests of tests/render2d again, unchanged, with the renderer on engine/gpu, and tests of what only that one has.
// The build renames `create_renderer` to create_renderer_for_test in all files of this program.
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "support.hpp"

namespace maze {

// Every test makes a renderer of its own; the device is made once.
Result<std::unique_ptr<Renderer2D>> create_renderer_for_test(Window& window, const RendererConfig& config) {
    return create_gpu_renderer_2d(test::device(), nullptr, config, &window);
}

}  // namespace maze

namespace test {
namespace {
std::unique_ptr<maze::gpu::Device> shared;
}
maze::gpu::Device& device() { return *shared; }
}  // namespace test

int main(int argc, char** argv) {
    auto created = maze::gpu::Device::create({.validation = true});
    if (!created) {
        const char* wish = std::getenv("MAZE_GPU_TESTS");
        const bool required = wish && std::string_view(wish) == "require";
        std::printf("gpu tests: skipped, %s\n", created.error().c_str());
        return required ? 1 : 0;
    }
    test::shared = std::move(created).value();
    const maze::gpu::Capabilities& card = test::shared->capabilities();
    std::printf("gpu tests: device %s (%s)\n", card.adapter.c_str(), maze::gpu::to_string(card.backend));
    std::fflush(stdout);

    int result = doctest::Context(argc, argv).run();
    for (const std::string& message : test::shared->validation_messages()) {
        std::printf("validation: %s\n", message.c_str());
        result = 1;
    }
    test::shared.reset();
    return result;
}

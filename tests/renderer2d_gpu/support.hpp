#pragma once
#include "fixture.hpp"
#include "maze/render3d/gpu_renderer_2d.hpp"

namespace test {
maze::gpu::Device& device();  // with validation; a message is a failure of the whole program
}

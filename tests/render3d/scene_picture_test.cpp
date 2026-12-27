// A whole picture, compared with stored ones: for everything together, where no number says what is right.
//
// After a wanted change, run with MAZE_WRITE_PICTURES=1, LOOK at the new files, and store them. To see the scene in
// full size, set MAZE_DEMO_SIZE to a width: demo_high.png is then written to the working directory, without a test.
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>

#include "demo_scene.hpp"
#include "maze/render2d/renderer.hpp"

using namespace maze;
using namespace maze::test3d;

namespace {

Picture load(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    REQUIRE_MESSAGE(file.good(), path);
    const std::string bytes(std::istreambuf_iterator<char>(file), {});
    const Image image = must(decode_image(reinterpret_cast<const std::byte*>(bytes.data()), bytes.size()));
    Picture p{.width = image.width, .height = image.height, .pixels = {}};
    p.pixels.resize(image.rgba.size() / 4);
    for (std::size_t i = 0; i < image.rgba.size(); ++i)
        p.pixels[i / 4][i % 4] = static_cast<float>(image.rgba[i]) / 255.0f;
    return p;
}

}  // namespace

TEST_CASE("the demo scene looks as it did") {
    gpu::Device* d = device();
    if (!d) return;
    const char* size = std::getenv("MAZE_DEMO_SIZE");
    const int width = size ? std::atoi(size) : 256;
    std::string name;
    RenderSettings3D settings;
    SUBCASE("high") { name = "demo_high.png"; }
    SUBCASE("low") {
        name = "demo_low.png";
        settings = RenderSettings3D::preset(Quality3D::Low);
    }
    World world(*d, width, width * 9 / 16, settings);
    build_demo(world);
    const std::vector<Mat4> pose = rod_pose(0.4f);
    world.node_matrices = [&](Entity) { return std::span<const Mat4>(pose); };
    world.assets.wait_all();
    world.draw(16);
    const Picture now = world.finished();
    now.save(name);
    if (size) return;
    const std::string stored = std::string(MAZE_TEST_DATA_DIR) + "/scene/" + name;
    if (std::getenv("MAZE_WRITE_PICTURES")) return now.save(stored);

    const Picture expected = load(stored);
    REQUIRE(expected.width == now.width);
    REQUIRE(expected.height == now.height);
    // Drivers round differently, so single pixels along edges may differ, but not areas.
    CHECK(difference(now, expected) < 0.01f);
    int different = 0;
    for (std::size_t i = 0; i < now.pixels.size(); ++i) {
        float worst = 0;
        for (std::size_t c = 0; c < 3; ++c)
            worst = std::max(worst, std::abs(now.pixels[i][c] - expected.pixels[i][c]));
        different += worst > 0.12f;
    }
    CHECK(different < static_cast<int>(now.pixels.size()) / 50);
}

// maze_compare_pictures <expected.png> <actual.png> <difference.png>
//
// Returns 0 if the pictures are the same, except for small differences: processors and compilers may round a colour
// or the edge of a turned picture in another way. A pixel counts as different if a colour channel is more than 24 of
// 255 away, and at most 1 pixel in 1000 may be different. Moving the drawing by one unit changes far more than that:
// the test compat_picture_moved checks it with --must-differ <x> <y>, which moves the actual picture first.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "maze/core/path.hpp"
#include "maze/platform/files.hpp"
#include "maze/render2d/renderer.hpp"

namespace {

constexpr int kChannelTolerance = 24;
constexpr double kPixelTolerance = 0.001;

maze::Result<maze::Image> read_picture(const std::string& file) {
    maze::Result<maze::Bytes> data = maze::read_bytes(maze::path_from_utf8(file));
    if (!data) return maze::Error{data.error()};
    return maze::decode_image(data.value().data(), data.value().size());
}

maze::Image moved(const maze::Image& image, int dx, int dy) {
    maze::Image result = image;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const int from_x = std::clamp(x - dx, 0, image.width - 1), from_y = std::clamp(y - dy, 0, image.height - 1);
            const auto to = static_cast<std::ptrdiff_t>(y * image.width + x) * 4;
            const auto from = static_cast<std::ptrdiff_t>(from_y * image.width + from_x) * 4;
            std::copy_n(image.rgba.begin() + from, 4, result.rgba.begin() + to);
        }
    }
    return result;
}

}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> arguments(argv + 1, argv + argc);
    const bool must_differ = arguments.size() == 6 && arguments[3] == "--must-differ";
    if (arguments.size() != 3 && !must_differ) {
        std::fputs("maze_compare_pictures <expected.png> <actual.png> <difference.png> [--must-differ <x> <y>]\n",
                   stderr);
        return 2;
    }
    maze::Result<maze::Image> expected = read_picture(arguments[0]);
    maze::Result<maze::Image> actual = read_picture(arguments[1]);
    for (const auto* picture : {&expected, &actual}) {
        if (*picture) continue;
        std::fprintf(stderr, "%s\n", picture->error().c_str());
        return 2;
    }
    const maze::Image& a = expected.value();
    const maze::Image b = must_differ
                              ? moved(actual.value(), std::atoi(arguments[4].c_str()), std::atoi(arguments[5].c_str()))
                              : actual.value();
    if (a.width != b.width || a.height != b.height) {
        std::fprintf(stderr, "the size is %d x %d instead of %d x %d\n", b.width, b.height, a.width, a.height);
        return 1;
    }

    maze::Image difference = a;  // dark, with the different pixels in red
    std::size_t different = 0;
    int largest = 0;
    int left = a.width, top = a.height, right = -1, bottom = -1;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) {
        int distance = 0;
        for (std::size_t c = 0; c < 4; ++c)
            distance = std::max(distance, std::abs(static_cast<int>(a.rgba[i + c]) - static_cast<int>(b.rgba[i + c])));
        largest = std::max(largest, distance);
        const bool wrong = distance > kChannelTolerance;
        for (std::size_t c = 0; c < 3; ++c)
            difference.rgba[i + c] = static_cast<std::uint8_t>(wrong ? (c == 0 ? 255 : 0) : a.rgba[i + c] / 4);
        if (!wrong) continue;
        ++different;
        const int x = static_cast<int>(i / 4) % a.width, y = static_cast<int>(i / 4) / a.width;
        left = std::min(left, x);
        right = std::max(right, x);
        top = std::min(top, y);
        bottom = std::max(bottom, y);
    }
    const std::size_t pixels = a.rgba.size() / 4;
    const bool same = static_cast<double>(different) <= kPixelTolerance * static_cast<double>(pixels);
    std::printf("%zu of %zu pixels are different, the largest distance is %d\n", different, pixels, largest);
    if (must_differ) {
        if (same) std::fputs("the comparison did not notice that the picture was moved\n", stderr);
        return same ? 1 : 0;
    }
    if (same) return 0;
    std::fprintf(stderr, "they are between %d, %d and %d, %d; see %s\n", left, top, right, bottom,
                 arguments[2].c_str());
    if (maze::Result<void> written = maze::write_png(difference, arguments[2]); !written)
        std::fprintf(stderr, "%s\n", written.error().c_str());
    return 1;
}

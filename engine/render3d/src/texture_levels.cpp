#include "texture_levels.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>

#include <bc7decomp.h>
#include <bc7enc.h>
#include <rgbcx.h>

#include "scene_shared.hpp"

namespace maze {
namespace {

using Pixel = std::array<float, 4>;

// Reads and writes the pixels of one kind of picture as numbers that may be mixed.
struct Rgba8 {
    static constexpr std::size_t kBytes = 4;
    bool srgb = false;
    bool normal = false;

    Pixel read(const std::byte* p) const {
        std::array<std::uint8_t, 4> c{};
        std::memcpy(c.data(), p, 4);
        Pixel v{};
        v[3] = static_cast<float>(c[3]) / 255.0f;
        for (std::size_t i = 0; i < 3; ++i) {
            const auto x = static_cast<float>(c[i]);
            // Invisible pixels have no say in the colour. A little remains, for areas where all are invisible.
            v[i] = srgb ? scene::srgb_to_linear(c[i]) * (v[3] + 1e-4f) : normal ? x / 127.5f - 1.0f : x / 255.0f;
        }
        return v;
    }
    void write(Pixel v, std::byte* p) const {
        std::array<std::uint8_t, 4> c{};
        const auto byte = [](float x) { return static_cast<std::uint8_t>(std::clamp(x, 0.0f, 1.0f) * 255.0f + 0.5f); };
        c[3] = byte(v[3]);
        if (normal) {
            const Vec3 n = normalize(Vec3{v[0], v[1], v[2]}, {0, 0, 1});
            v = {n.x * 0.5f + 0.5f, n.y * 0.5f + 0.5f, n.z * 0.5f + 0.5f, v[3]};
        }
        for (std::size_t i = 0; i < 3; ++i)
            c[i] = srgb ? to_srgb(v[i] / (v[3] + 1e-4f)) : byte(v[i]);
        std::memcpy(p, c.data(), 4);
    }
    static std::uint8_t to_srgb(float v) {
        static const std::vector<std::uint8_t> table = [] {
            std::vector<std::uint8_t> t(1 << 14);
            for (std::size_t i = 0; i < t.size(); ++i) {
                const float x = static_cast<float>(i) / static_cast<float>(t.size() - 1);
                const float s = x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow(x, 1.0f / 2.4f) - 0.055f;
                t[i] = static_cast<std::uint8_t>(s * 255.0f + 0.5f);
            }
            return t;
        }();
        const float place = std::clamp(v, 0.0f, 1.0f) * static_cast<float>(table.size() - 1);
        return table[static_cast<std::size_t>(place + 0.5f)];
    }
};

struct Half {
    static constexpr std::size_t kBytes = 8;
    static Pixel read(const std::byte* p) {
        std::array<std::uint16_t, 4> h{};
        std::memcpy(h.data(), p, 8);
        Pixel v{};
        for (std::size_t i = 0; i < 4; ++i)
            v[i] = to_float(h[i]);
        return v;
    }
    static void write(const Pixel& v, std::byte* p) {
        std::array<std::uint16_t, 4> h{};
        for (std::size_t i = 0; i < 4; ++i)
            h[i] = from_float(v[i]);
        std::memcpy(p, h.data(), 8);
    }
    static std::uint16_t from_float(float value) {
        const std::uint32_t sign = std::bit_cast<std::uint32_t>(value) >> 16 & 0x8000u;
        const float size = std::isnan(value) ? 0.0f : std::min(std::abs(value), 65504.0f);
        if (size < 6.103515625e-05f)
            return static_cast<std::uint16_t>(sign | static_cast<std::uint32_t>(std::lround(size * 16777216.0f)));
        return static_cast<std::uint16_t>(sign | ((std::bit_cast<std::uint32_t>(size) + 0x1000u - 0x38000000u) >> 13));
    }
    static float to_float(std::uint16_t h) {
        const std::uint32_t exponent = h >> 10 & 31u, part = h & 1023u;
        const float size = exponent == 0 ? static_cast<float>(part) / 16777216.0f
                                         : std::bit_cast<float>((exponent + 112u) << 23 | part << 13);
        return (h & 0x8000u) != 0 ? -size : size;
    }
};

// Each new pixel is the mean of the area that it covers, also when a side is odd.
struct Span {
    int first = 0;
    int count = 0;
    std::array<float, 3> weight{};
};
std::vector<Span> spans(int from, int to) {
    std::vector<Span> result(static_cast<std::size_t>(to));
    for (int i = 0; i < to; ++i) {
        Span& s = result[static_cast<std::size_t>(i)];
        s.first = static_cast<int>(static_cast<std::int64_t>(i) * from / to);
        // In units of 1 / to, so everything is a whole number.
        const std::int64_t begin = static_cast<std::int64_t>(i) * from, end = begin + from;
        for (std::int64_t p = s.first; p * to < end && s.count < 3; ++p) {
            const std::int64_t part = std::min(end, (p + 1) * to) - std::max(begin, p * to);
            s.weight[static_cast<std::size_t>(s.count++)] = static_cast<float>(part) / static_cast<float>(from);
        }
    }
    return result;
}

template <class Kind>
std::vector<std::byte> smaller(const Kind& kind, const std::vector<std::byte>& from, int width, int height) {
    const int w = std::max(1, width / 2), h = std::max(1, height / 2);
    const std::vector<Span> columns = spans(width, w), rows = spans(height, h);
    std::vector<std::byte> result(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * Kind::kBytes);
    std::byte* out = result.data();
    for (const Span& row : rows) {
        for (const Span& column : columns) {
            Pixel sum{};
            for (int y = 0; y < row.count; ++y) {
                const std::byte* line =
                    from.data() + (static_cast<std::size_t>(row.first + y) * static_cast<std::size_t>(width) +
                                   static_cast<std::size_t>(column.first)) *
                                      Kind::kBytes;
                for (int x = 0; x < column.count; ++x) {
                    const Pixel p = kind.read(line + static_cast<std::size_t>(x) * Kind::kBytes);
                    const float weight =
                        row.weight[static_cast<std::size_t>(y)] * column.weight[static_cast<std::size_t>(x)];
                    for (std::size_t i = 0; i < 4; ++i)
                        sum[i] += p[i] * weight;
                }
            }
            kind.write(sum, out);
            out += Kind::kBytes;
        }
    }
    return result;
}

template <class Kind> void add_levels(PreparedImage& image, const Kind& kind) {
    for (int w = image.width, h = image.height; w > 1 || h > 1; w = std::max(1, w / 2), h = std::max(1, h / 2))
        image.levels.push_back(smaller(kind, image.levels.back(), w, h));
}

}  // namespace

PreparedImage make_levels(const ImageData& image) { return make_levels(ImageData(image)); }

PreparedImage make_levels(ImageData&& image) {
    PreparedImage result;
    result.width = image.width;
    result.height = image.height;
    if (image.is_float) {
        result.encoding = ImageEncoding::RgbaHalf;
        std::vector<std::byte> converted(image.pixels.size() / 2);
        for (std::size_t i = 0; i < image.pixels.size() / 4; ++i) {
            float value = 0;
            std::memcpy(&value, image.pixels.data() + i * 4, 4);
            const std::uint16_t h = Half::from_float(value);
            std::memcpy(converted.data() + i * 2, &h, 2);
        }
        result.levels.push_back(std::move(converted));
        add_levels(result, Half{});
    } else {
        result.levels.push_back(std::move(image.pixels));
        add_levels(result,
                   Rgba8{.srgb = image.usage == ImageUsage::Color, .normal = image.usage == ImageUsage::Normal});
    }
    return result;
}

bool can_compress(const ImageData& image) {
    return !image.is_float && image.usage != ImageUsage::Hdr && image.compress && image.filter == ImageFilter::Linear &&
           image.width % 4 == 0 && image.height % 4 == 0 &&
           image.width * image.height >= 256 * 256;  // smaller ones save little
}

PreparedImage compress(const PreparedImage& levels, ImageUsage usage) {
    [[maybe_unused]] static const bool ready = [] {  // both libraries fill tables once
        bc7enc_compress_block_init();
        rgbcx::init();
        return true;
    }();
    bc7enc_compress_block_params params;
    bc7enc_compress_block_params_init(&params);
    // The fastest way: only blocks with one line of colours. Four times as fast as with 16 partitions; the difference is
    // small and only at hard edges between strong colours. Players wait for this at the first start.
    params.m_max_partitions = 0;
    params.m_try_least_squares = false;
    if (usage == ImageUsage::Data) {
        // Each channel means something else, such as occlusion, roughness and height, and all count the same. They do
        // not follow each other as those of a colour do, so one line for a block is not enough.
        bc7enc_compress_block_params_init_linear_weights(&params);
        params.m_max_partitions = 16;
        params.m_try_least_squares = true;
    }

    PreparedImage result;
    result.width = levels.width;
    result.height = levels.height;
    result.encoding = usage == ImageUsage::Normal ? ImageEncoding::Bc5 : ImageEncoding::Bc7;
    int width = levels.width, height = levels.height;
    for (const std::vector<std::byte>& level : levels.levels) {
        const int across = (width + 3) / 4, down = (height + 3) / 4;
        std::vector<std::byte>& out =
            result.levels.emplace_back(static_cast<std::size_t>(across) * static_cast<std::size_t>(down) * 16);
        std::byte* target = out.data();
        for (int by = 0; by < down; ++by) {
            for (int bx = 0; bx < across; ++bx, target += 16) {
                std::array<std::uint8_t, 64> block{};
                for (int i = 0; i < 16; ++i) {  // blocks at the edge of the smallest levels repeat the last pixel
                    const int x = std::min(bx * 4 + i % 4, width - 1), y = std::min(by * 4 + i / 4, height - 1);
                    std::memcpy(block.data() + i * 4,
                                level.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                                static_cast<std::size_t>(x)) *
                                                   4,
                                4);
                }
                if (result.encoding == ImageEncoding::Bc5) {
                    rgbcx::encode_bc5(target, block.data());
                } else {
                    bc7enc_compress_block(target, block.data(), &params);
                }
            }
        }
        width = std::max(1, width / 2);
        height = std::max(1, height / 2);
    }
    return result;
}

std::vector<std::byte> decode_level(const PreparedImage& image, std::size_t level) {
    const std::vector<std::byte>& from = image.levels[level];
    if (image.encoding == ImageEncoding::Rgba8) return from;
    if (image.encoding == ImageEncoding::RgbaHalf) {
        std::vector<std::byte> result(from.size() * 2);
        for (std::size_t i = 0; i < from.size() / 8; ++i) {
            const Pixel p = Half::read(from.data() + i * 8);
            std::memcpy(result.data() + i * 16, p.data(), 16);
        }
        return result;
    }
    const auto width = static_cast<std::size_t>(std::max(1, image.width >> level)),
               height = static_cast<std::size_t>(std::max(1, image.height >> level));
    std::vector<std::byte> result(width * height * 4);
    const std::byte* source = from.data();
    for (std::size_t by = 0; by < height; by += 4) {
        for (std::size_t bx = 0; bx < width; bx += 4, source += 16) {
            std::array<bc7decomp::color_rgba, 16> block{};
            if (image.encoding == ImageEncoding::Bc7) {
                bc7decomp::unpack_bc7(source, block.data());
            } else {
                rgbcx::unpack_bc5(source, block.data());
                for (bc7decomp::color_rgba& c : block) {
                    const float x = static_cast<float>(c.r) / 127.5f - 1.0f,
                                y = static_cast<float>(c.g) / 127.5f - 1.0f;
                    const float z = std::sqrt(std::max(0.0f, 1.0f - x * x - y * y));
                    c.b = static_cast<std::uint8_t>(z * 127.5f + 128.0f);
                    c.a = 255;
                }
            }
            for (std::size_t y = by; y < std::min(by + 4, height); ++y)
                for (std::size_t x = bx; x < std::min(bx + 4, width); ++x)
                    std::memcpy(result.data() + (y * width + x) * 4, &block[(y - by) * 4 + x - bx], 4);
        }
    }
    return result;
}

}  // namespace maze

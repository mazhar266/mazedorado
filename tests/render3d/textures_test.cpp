// Preparing pictures needs no graphics card; only the last tests draw.
#include "maze/render3d/textures.hpp"

#include <bc7decomp.h>
#include <rgbcx.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>

#include "scene_support.hpp"
#include "texture_levels.hpp"

using namespace maze;
using namespace maze::test3d;

namespace {

Color pixel(const std::vector<std::byte>& level, std::size_t index) {
    Color c;
    std::memcpy(&c, level.data() + index * 4, 4);
    return c;
}

ImageData photo(int size, ImageUsage usage) {
    return make_image(size, size, usage, [=](int x, int y) {
        const auto wave = [](int v, float f) { return std::sin(static_cast<float>(v) * f) * 0.5f + 0.5f; };
        if (usage == ImageUsage::Normal) {
            const Vec3 n = normalize(Vec3{wave(x, 0.1f) - 0.5f, wave(y, 0.13f) - 0.5f, 1.0f});
            const auto byte = [](float v) { return static_cast<std::uint8_t>(v * 127.5f + 127.5f); };
            return Color{byte(n.x), byte(n.y), byte(n.z)};
        }
        return Color{static_cast<std::uint8_t>(255 * wave(x, 0.05f)), static_cast<std::uint8_t>(255 * wave(y, 0.07f)),
                     static_cast<std::uint8_t>(255 * wave(x + y, 0.03f)), 255};
    });
}

std::vector<std::filesystem::path> files_in(const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        files.push_back(entry.path());
    std::ranges::sort(files);
    return files;
}

}  // namespace

TEST_CASE("smaller levels are the mean of the light") {
    const PreparedImage p = make_levels(
        make_image(8, 2, ImageUsage::Color, [](int x, int) { return x % 2 ? Color{255, 255, 255} : Color{0, 0, 0}; }));
    REQUIRE(p.levels.size() == 4);  // 8x2, 4x1, 2x1, 1x1
    CHECK(p.levels[1].size() == 16);
    CHECK(p.levels[3].size() == 4);
    CHECK(pixel(p.levels[3], 0).r == 188);  // half the light in sRGB
    const PreparedImage data = make_levels(
        make_image(4, 4, ImageUsage::Data, [](int x, int) { return x % 2 ? Color{200, 0, 0} : Color{100, 0, 0}; }));
    CHECK(pixel(data.levels[2], 0).r == 150);
    // The colour of invisible pixels does not leak into the edge.
    const PreparedImage leaf = make_levels(make_image(
        4, 4, ImageUsage::Color, [](int x, int) { return x % 2 ? Color{0, 200, 0, 255} : Color{255, 0, 255, 0}; }));
    const Color c = pixel(leaf.levels[1], 0);
    CHECK(c.g >= 198);
    CHECK(c.r < 5);
    CHECK(c.a == 128);
    // Odd sides: every pixel counts the same.
    const PreparedImage odd = make_levels(
        make_image(5, 1, ImageUsage::Data, [](int x, int) { return Color{static_cast<std::uint8_t>(x * 50), 0, 0}; }));
    REQUIRE(odd.levels.size() == 3);
    CHECK(pixel(odd.levels[1], 0).r == 40);  // (0 + 50 + 100 / 2) / 2.5
    CHECK(pixel(odd.levels[2], 0).r == 100);
    const PreparedImage bumps = make_levels(make_image(
        2, 2, ImageUsage::Normal, [](int x, int) { return x ? Color{255, 128, 128} : Color{128, 128, 255}; }));
    const Color n = pixel(bumps.levels[1], 0);
    CHECK(length(Vec3{n.r / 127.5f - 1, n.g / 127.5f - 1, n.b / 127.5f - 1}) == doctest::Approx(1).epsilon(0.02));
}

TEST_CASE("what is compressed looks like the picture") {
    for (const ImageUsage usage : {ImageUsage::Color, ImageUsage::Normal}) {
        const ImageData image = photo(256, usage);
        REQUIRE(can_compress(image));
        const PreparedImage p = compress(make_levels(image), usage);
        REQUIRE(p.levels.size() == 9);
        CHECK(p.levels[0].size() == 256 * 256);
        CHECK(p.levels[8].size() == 16);
        double sum = 0;
        for (int block = 0; block < 4096; ++block) {
            std::array<std::uint8_t, 64> out{};
            const std::byte* source = p.levels[0].data() + block * 16;
            if (usage == ImageUsage::Normal) {
                rgbcx::unpack_bc5(source, out.data());
            } else {
                REQUIRE(bc7decomp::unpack_bc7(source, reinterpret_cast<bc7decomp::color_rgba*>(out.data())));
            }
            for (int i = 0; i < 16; ++i) {
                const Color c = pixel(
                    image.pixels, static_cast<std::size_t>((block / 64 * 4 + i / 4) * 256 + block % 64 * 4 + i % 4));
                const std::array<int, 3> wanted{c.r, c.g, c.b};
                for (std::size_t k = 0; k < (usage == ImageUsage::Normal ? 2u : 3u); ++k)
                    sum += std::abs(wanted[k] - out[static_cast<std::size_t>(i) * 4 + k]);
            }
        }
        CHECK(sum / (256 * 256 * 3) < 2.5);
    }
    ImageData no = photo(256, ImageUsage::Color);
    no.filter = ImageFilter::Nearest;
    CHECK_FALSE(can_compress(no));
    CHECK_FALSE(can_compress(photo(256, ImageUsage::Data)));
    CHECK_FALSE(can_compress(photo(258, ImageUsage::Color)));
    CHECK_FALSE(can_compress(photo(128, ImageUsage::Color)));
}

TEST_CASE("the cache trusts no file and keeps its limit") {
    TempDir dir;
    const ImageData image = photo(256, ImageUsage::Color);
    const PreparedImage p = compress(make_levels(image), image.usage);
    const std::string key = TextureCache::key(image);
    TextureCache cache(dir.path() / "a" / "b", 1 << 20);
    CHECK_FALSE(cache.read(key, image));
    cache.write(key, p);
    const std::vector<std::filesystem::path> files = files_in(dir.path() / "a" / "b");
    REQUIRE(files.size() == 1);
    std::optional<PreparedImage> again = cache.read(key, image);
    REQUIRE(again);
    CHECK(again->levels == p.levels);

    ImageData other = image;
    other.pixels[5] ^= std::byte{1};
    CHECK(TextureCache::key(other) != key);
    other = image;
    other.usage = ImageUsage::Normal;
    CHECK(TextureCache::key(other) != key);
    CHECK_FALSE(cache.read(key, photo(512, ImageUsage::Color)));  // another size under the same key

    std::ifstream in(files[0], std::ios::binary);
    const std::string good(std::istreambuf_iterator<char>(in), {});
    in.close();
    const auto damaged = [&](const std::string& bytes) {
        std::ofstream(files[0], std::ios::binary) << bytes;
        return !cache.read(key, image);
    };
    CHECK_FALSE(damaged(good));
    CHECK(damaged(""));
    CHECK(damaged(good.substr(0, 20)));
    CHECK(damaged(good.substr(0, good.size() - 1)));
    CHECK(damaged(good + "x"));
    for (const std::size_t at : {std::size_t{0}, std::size_t{8}, std::size_t{12}, std::size_t{17}, std::size_t{26},
                                 std::size_t{40}, good.size() / 2, good.size() - 1}) {
        std::string bad = good;
        bad[at] = static_cast<char>(bad[at] ^ 1);
        CAPTURE(at);
        CHECK(damaged(bad));
    }

    // Room for about 7 of these files. The one that is read stays.
    TextureCache small(dir.path() / "small", good.size() * 8);
    const auto numbered = [&](int i) { return std::format("{:032x}", i); };
    small.write(numbered(0), p);
    for (int i = 1; i < 30; ++i) {
        std::filesystem::last_write_time(dir.path() / "small" / (numbered(0) + ".mazetexture"),
                                         std::filesystem::file_time_type::clock::now() - std::chrono::hours(5));
        REQUIRE(small.read(numbered(0), image));  // counts as used now
        small.write(numbered(i), p);
    }
    CHECK(small.read(numbered(0), image));
    const std::size_t count = files_in(dir.path() / "small").size();
    CHECK(count >= 5);
    CHECK(count <= 9);
}

TEST_CASE("compressed pictures look the same on the graphics card, also from the cache") {
    gpu::Device* d = device();
    if (!d) return;
    if (!d->capabilities().texture_compression_bc) {
        MESSAGE("SKIPPED, no BC textures");
        return;
    }
    TempDir cache;
    std::vector<Picture> pictures;
    for (int run = 0; run < 4; ++run) {
        World world(*d);
        if (run > 0) world.prepare = make_texture_preparer(*d, run == 1 ? std::filesystem::path{} : cache.path());
        world.dark();
        world.image("color", [] { return Result<ImageData>(photo(256, ImageUsage::Color)); });
        world.image("normal", [] { return Result<ImageData>(photo(256, ImageUsage::Normal)); });
        world.material("m", [&] {
            MaterialData m = make_material({}, 0, 0.6f);
            m.base_color_image.asset = AssetId("color");
            m.base_color_image.handle = world.assets.load_now<ImageData>(AssetId("color"));
            m.normal_image.asset = AssetId("normal");
            m.normal_image.handle = world.assets.load_now<ImageData>(AssetId("normal"));
            return Result<MaterialData>(m);
        });
        world.open_assets();
        world.assets.load_now<ImageData>(AssetId("color"));
        world.assets.load_now<ImageData>(AssetId("normal"));
        world.shape(MeshShape::Box, {}, {2, 2, 2}, "m");
        world.registry.add(world.add({}, {-30, 20, 0}), DirectionalLight{});
        world.look({0.5f, 1, 3.5f}, {});
        world.assets.load_now<MaterialData>(AssetId("m"));
        world.draw();
        pictures.push_back(world.lit());
        const auto image = world.assets.load<ImageData>(AssetId("color"));
        CHECK(image->pixels.size() == 256 * 256 * 4);
        if (run >= 2) CHECK(image->prepared->encoding == ImageEncoding::Bc7);
        if (run >= 2) CHECK(files_in(cache.path()).size() == 2);
    }
    CHECK(difference(pictures[0], pictures[1]) == 0);
    CHECK(difference(pictures[0], pictures[2]) > 0);
    CHECK(difference(pictures[0], pictures[2]) < 0.01f);
    CHECK(difference(pictures[2], pictures[3]) == 0);
}

TEST_CASE("after the start of a scene, uploads are spread over the frames") {
    gpu::Device* d = device();
    if (!d) return;
    World world(*d);
    world.dark();
    constexpr int kCount = 4;
    for (int i = 0; i < kCount; ++i) {
        world.material(std::format("m{}", i), [i] {
            MaterialData m = make_material({0, 0, 0}, 0, 1);
            m.emissive = {1, 1, 1};
            m.emissive_image.embedded = std::make_shared<const ImageData>(make_image(
                2048, 2048, ImageUsage::Color, [i](int, int) { return Color{255, static_cast<std::uint8_t>(i), 0}; }));
            return Result<MaterialData>(m);
        });
    }
    world.open_assets();
    for (int i = 0; i < kCount; ++i) {
        world.assets.load_now<MaterialData>(AssetId(std::format("m{}", i)));
        world.shape(MeshShape::Box, {static_cast<float>(i) * 1.5f - 2.2f, 0, 0}, {1, 1, 1}, std::format("m{}", i));
    }
    world.look({0, 0, 6}, {});
    SUBCASE("at the start all at once") {
        world.draw();
        CHECK(world.renderer->stats().objects == kCount);
    }
    SUBCASE("later one after the other") {
        world.registry.view<MeshRenderer>().each([](MeshRenderer& m) { m.visible = false; });
        world.draw();
        world.registry.view<MeshRenderer>().each([](MeshRenderer& m) { m.visible = true; });
        world.draw();
        const int first = world.renderer->stats().objects;
        CHECK(first >= 1);
        CHECK(first < kCount);
        world.draw(3);
        CHECK(world.renderer->stats().objects == kCount);
    }
}

// To measure, with -ns: the first and the second start of a game with 20 pictures.
TEST_CASE("speed of preparing pictures" * doctest::skip()) {
    gpu::Device* d = device();
    if (!d) return;
    TempDir cache;
    std::vector<ImageData> images;
    for (int i = 0; i < 20; ++i) {
        images.push_back(photo(1024, i % 3 == 2 ? ImageUsage::Normal : ImageUsage::Color));
        images.back().pixels[0] = static_cast<std::byte>(i);
    }
    JobSystem jobs(5);
    for (const char* start : {"first", "second"}) {
        const ImagePrepare prepare = make_texture_preparer(*d, cache.path());
        const auto begin = std::chrono::steady_clock::now();
        jobs.parallel_for(images.size(), 1, [&](std::size_t a, std::size_t b) {
            for (; a < b; ++a) {
                ImageData copy = images[a];
                CHECK(prepare(copy).ok());
            }
        });
        MESSAGE(start, " start: ", std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count(),
                " s");
    }
}

#include "maze/core/log.hpp"
#include "support.hpp"

using namespace maze;
using namespace maze::gpu;
using namespace maze::gpu::test;

TEST_CASE("the device reports what it can do") {
    Device* d = device();
    if (!d) return;
    const Capabilities& c = d->capabilities();
    CHECK(!c.adapter.empty());
    CHECK(c.backend != Backend::Auto);
    CHECK(c.max_texture_size >= 4096);
    CHECK(c.max_push_constants >= 128);
    CHECK(c.max_color_targets >= 4);
    CHECK(c.shader_model >= 60);
    MESSAGE("mesh shaders ", c.mesh_shaders, ", ray tracing ", c.ray_tracing, ", ray query ", c.ray_query,
            ", bindless ", c.bindless, " (", c.max_bindless_textures, "), indirect count ", c.draw_indirect_count,
            ", shader model ", c.shader_model, ", timestamps ", c.timestamps);
    // The other tests prove nothing about correct use of the driver without it.
    if (!d->driver_validation()) MESSAGE("WARNING: the validation layer of the driver is not installed");
    CHECK(d->supports(Format::RGBA8Srgb, TextureUsage::ShaderRead | TextureUsage::ColorTarget));
    CHECK(d->supports(Format::Depth32Float, TextureUsage::DepthTarget));
    CHECK_FALSE(d->supports(Format::RGBA8Unorm, TextureUsage::DepthTarget));
    CHECK_FALSE(d->supports(Format::Unknown, TextureUsage::ShaderRead));
    expect_no_messages(*d);
}

TEST_CASE("an adapter that does not exist gives a readable error") {
    const Result<std::unique_ptr<Device>> result = Device::create({.adapter = "no such adapter"});
    REQUIRE_FALSE(result);
    CHECK(result.error().find("no such adapter") != std::string::npos);
}

TEST_CASE("mip levels") {
    CHECK(mip_count(1, 1) == 1);
    CHECK(mip_count(256, 256) == 9);
    CHECK(mip_count(300, 20) == 9);
    CHECK(mip_count(4, 4, 32) == 6);
}

TEST_CASE("buffers keep their data") {
    Device* d = device();
    if (!d) return;
    std::vector<std::uint32_t> numbers(5000);
    for (std::size_t i = 0; i < numbers.size(); ++i)
        numbers[i] = static_cast<std::uint32_t>(i * 3);
    const Buffer buffer = must(d->create_buffer(
        {.size = numbers.size() * 4, .usage = BufferUsage::ShaderRead, .name = "numbers"}, bytes_of(numbers)));
    CHECK(d->describe(buffer)->size == numbers.size() * 4);

    SUBCASE("written once") {}
    SUBCASE("changed several times, also in a frame") {
        const std::vector<std::uint32_t> some{7, 8, 9};
        must(d->update_buffer(buffer, 400, bytes_of(some)));
        CommandList& commands = d->begin_frame();
        commands.transition(buffer, State::ShaderReadCompute);
        must(d->update_buffer(buffer, 800, bytes_of(some)));
        must(d->end_frame());
        for (std::size_t i = 0; i < 3; ++i)
            numbers[100 + i] = numbers[200 + i] = some[i];
    }
    const std::vector<std::byte> back = must(d->read_buffer(buffer));
    CHECK(std::ranges::equal(back, bytes_of(numbers)));

    SUBCASE("bad ranges are errors") {
        CHECK_FALSE(d->update_buffer(buffer, numbers.size() * 4 - 1, bytes_of(numbers)));
        CHECK_FALSE(d->create_buffer({.size = 0}));
        CHECK_FALSE(d->create_buffer({.size = 4, .usage = BufferUsage::Vertex}, bytes_of(numbers)));
    }
    d->destroy(buffer);
    CHECK(d->describe(buffer) == nullptr);
    CHECK_FALSE(d->update_buffer(buffer, 0, bytes_of(numbers)));
    d->wait_idle();
    expect_no_messages(*d);
}

TEST_CASE("textures keep every mip level and layer") {
    Device* d = device();
    if (!d) return;
    // 5 x 3 does not match any alignment of rows.
    const TextureDesc desc{.width = 5, .height = 3, .layers = 2, .mips = 0, .name = "mips"};
    std::vector<std::vector<std::byte>> levels;
    std::vector<std::span<const std::byte>> data;
    for (int layer = 0; layer < 2; ++layer) {
        for (int mip = 0; mip < mip_count(5, 3); ++mip) {
            const std::size_t size = static_cast<std::size_t>(std::max(1, 5 >> mip) * std::max(1, 3 >> mip) * 4);
            std::vector<std::byte>& level = levels.emplace_back(size);
            for (std::size_t i = 0; i < size; ++i) {
                level[i] = static_cast<std::byte>(i + static_cast<std::size_t>(layer * 100 + mip * 10));
            }
        }
    }
    for (const auto& level : levels)
        data.emplace_back(level);
    const Texture texture = must(d->create_texture(desc, data));
    REQUIRE(d->describe(texture)->mips == 3);
    for (int layer = 0; layer < 2; ++layer) {
        for (int mip = 0; mip < 3; ++mip) {
            CAPTURE(layer);
            CAPTURE(mip);
            const Pixels pixels = must(d->read_texture(texture, mip, layer));
            CHECK(pixels.width == std::max(1, 5 >> mip));
            CHECK(pixels.data == levels[static_cast<std::size_t>(layer * 3 + mip)]);
        }
    }

    // A part of one level.
    const std::vector<std::byte> patch(2 * 2 * 4, std::byte{255});
    must(d->update_texture(texture, {.mip = 0, .layer = 1, .x = 3, .y = 1, .width = 2, .height = 2}, patch));
    const Pixels pixels = must(d->read_texture(texture, 0, 1));
    CHECK(pixel(pixels, 3, 1) == Rgba{255, 255, 255, 255});
    CHECK(pixel(pixels, 2, 1) != Rgba{255, 255, 255, 255});

    CHECK_FALSE(d->update_texture(texture, {.x = 4, .width = 2}, patch));
    CHECK_FALSE(d->update_texture(texture, {}, patch));
    CHECK_FALSE(d->read_texture(texture, 3));
    CHECK_FALSE(d->create_texture({.width = 0}));
    CHECK_FALSE(d->create_texture({.width = 8, .height = 8, .mips = 9}));
    CHECK_FALSE(d->create_texture({.type = TextureType::Cube, .width = 8, .height = 8, .layers = 5}));
    d->destroy(texture);
    expect_no_messages(*d);
}

TEST_CASE("volumes and compressed textures can be filled") {
    Device* d = device();
    if (!d) return;
    const std::vector<std::byte> volume(5 * 3 * 4 * 4, std::byte{9});
    const std::span<const std::byte> volume_data(volume);
    const Texture cloud = must(d->create_texture(
        {.type = TextureType::Texture3D, .width = 5, .height = 3, .depth = 4, .name = "volume"}, {&volume_data, 1}));
    d->destroy(cloud);
    if (d->capabilities().texture_compression_bc) {
        // 8 x 8 pixels are 2 x 2 blocks; the smaller levels are one block.
        const std::vector<std::byte> blocks(4 * 16, std::byte{3});
        const std::span<const std::byte> all(blocks);
        const std::array<std::span<const std::byte>, 3> levels{all, all.first(16), all.first(16)};
        const Texture packed = must(d->create_texture(
            {.format = Format::BC7Srgb, .width = 8, .height = 8, .mips = 3, .name = "packed"}, levels));
        CHECK(must(d->read_texture(packed)).data == blocks);
        d->destroy(packed);
        CHECK_FALSE(d->create_texture({.format = Format::BC7Srgb, .width = 6, .height = 8}));
    }
    d->wait_idle();
    expect_no_messages(*d);
}

TEST_CASE("handles know when their object is gone") {
    Device* d = device();
    if (!d) return;
    const Texture first = must(d->create_texture({.width = 4, .height = 4, .name = "first"}));
    d->destroy(first);
    const Texture second = must(d->create_texture({.width = 8, .height = 8, .name = "second"}));
    CHECK(first != second);
    CHECK(d->describe(first) == nullptr);
    CHECK(d->describe(second)->width == 8);
    d->destroy(second);
    CHECK_FALSE(static_cast<bool>(Texture{}));
}

TEST_CASE("a lot of uploads without a frame, and objects destroyed while in use") {
    Device* d = device();
    if (!d) return;
    const std::vector<std::byte> block(6u << 20, std::byte{1});
    for (int i = 0; i < 30; ++i) {
        const Buffer buffer =
            must(d->create_buffer({.size = block.size(), .usage = BufferUsage::ShaderRead, .name = "big"}, block));
        if (i == 29) CHECK(must(d->read_buffer(buffer)) == block);
        d->destroy(buffer);
    }
    for (int i = 0; i < 6; ++i) {
        CommandList& commands = d->begin_frame();
        const Texture target = make_target(*d, 32, 32);
        commands.transition(target, State::ColorTarget);
        commands.begin_rendering({.colors = {{.view = {target}}}});
        commands.end_rendering();
        d->destroy(target);
        must(d->end_frame());
    }
    d->wait_idle();
    expect_no_messages(*d);
}

TEST_CASE("timings of labels") {
    Device* d = device();
    if (!d) return;
    if (!d->capabilities().timestamps) {
        CHECK_FALSE(d->set_timing(true));
        return;
    }
    REQUIRE(d->set_timing(true));
    const Texture target = make_target(*d, 256, 256);
    std::uint64_t last = 0;
    for (int i = 0; i < 6; ++i) {
        CommandList& commands = d->begin_frame();
        if (i == 0) last = d->frame_number() - 1;
        commands.begin_label("outer");
        commands.begin_label("clear");
        commands.transition(target, State::ColorTarget);
        commands.begin_rendering({.colors = {{.view = {target}}}});
        commands.end_rendering();
        commands.end_label();
        commands.end_label();
        must(d->end_frame());
    }
    const FrameTimings& timings = d->timings();
    CHECK(timings.frame > last);
    REQUIRE(timings.labels.size() == 3);
    CHECK(timings.labels[0].name == "frame");
    CHECK(timings.labels[1].name == "outer");
    CHECK(timings.labels[2].name == "clear");
    CHECK(timings.labels[2].depth == 2);
    CHECK(timings.labels[0].gpu_ms > 0.0);
    CHECK(timings.labels[0].gpu_ms >= timings.labels[1].gpu_ms);
    CHECK(timings.labels[1].gpu_ms >= timings.labels[2].gpu_ms);
    CHECK(timings.labels[0].cpu_ms > 0.0);
    d->set_timing(false);
    d->destroy(target);
    for (int i = 0; i < 3; ++i) {
        d->begin_frame();
        must(d->end_frame());
    }
    expect_no_messages(*d);
}

TEST_CASE("a refused command list is reported once, and nothing after it") {
    if (!device()) return;
    // A device of its own, because it cannot be used afterwards.
    const std::unique_ptr<Device> own = must(Device::create({.validation = true}));
    const Texture target = make_target(*own, 32, 32);
    const auto frame = [&] {
        CommandList& commands = own->begin_frame();
        commands.begin_label("clear");
        commands.transition(target, State::ColorTarget);
        commands.begin_rendering({.colors = {{.view = {target}}}});
        commands.set_viewport({0, 0, 32, 32});
        commands.end_rendering();
        commands.end_label();
        return own->end_frame();
    };
    own->set_timing(true);
    for (int i = 0; i < 3; ++i)
        must(frame());
    CHECK_FALSE(own->lost());

    const auto errors = [first = log::recent().size()] {
        std::vector<std::string> texts;
        const std::vector<log::Message> all = log::recent();
        for (std::size_t i = first; i < all.size(); ++i) {
            if (all[i].level == log::Level::Error) texts.push_back(all[i].text);
        }
        return texts;
    };
    own->fail_next_submission();
    CHECK_FALSE(frame());
    CHECK(own->lost());
    for (int i = 0; i < 5; ++i)
        CHECK_FALSE(frame());
    CHECK_FALSE(
        own->create_buffer({.size = 4, .usage = BufferUsage::ShaderRead, .name = "late"}, std::vector<std::byte>(4)));
    CHECK_FALSE(own->read_texture(target));
    own->wait_idle();
    own->destroy(target);
    const std::vector<std::string> texts = errors();
    REQUIRE(texts.size() == 1);
    CHECK(texts[0].find("cannot be used any more") != std::string::npos);
    CHECK(own->validation_messages().empty());
}

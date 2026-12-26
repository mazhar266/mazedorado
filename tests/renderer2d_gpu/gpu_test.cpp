// What only the renderer on engine/gpu has.
#include <cstring>

#include "maze/platform/input.hpp"
#include "support.hpp"

using namespace test;

namespace {

GpuRenderer2D& gpu_of(Renderer2D& renderer) { return *static_cast<GpuRenderer2D*>(renderer.native()); }

// Fills the area with own render passes, as the scene renderer and Dear ImGui do.
void clear_with_own_pass(GpuRenderer2D& renderer, const float (&color)[4], bool linear) {
    const GpuTarget2D target = renderer.begin_foreign();
    gpu::ColorAttachment attachment{
        .view = {.texture = target.texture, .format = linear ? target.srgb_format : target.format}};
    std::copy(std::begin(color), std::end(color), attachment.clear);
    target.commands.begin_rendering({.colors = {attachment}});
    target.commands.end_rendering();
}

bool similar(Color a, Color b) {
    return std::abs(a.r - b.r) <= 1 && std::abs(a.g - b.g) <= 1 && std::abs(a.b - b.b) <= 1 && std::abs(a.a - b.a) <= 1;
}

}  // namespace

TEST_CASE("other code draws between two calls of the 2D renderer") {
    Screen screen(64, 48);
    GpuRenderer2D& gpu = gpu_of(*screen.renderer);
    CHECK(&gpu.device() == &device());
    CHECK(gpu.working());
    screen->begin_frame(kBlack);
    screen->fill_rect({0, 0, 10, 10}, 0, kRed);  // waits, and is covered
    clear_with_own_pass(gpu, {0.0f, 0.0f, 1.0f, 1.0f}, false);
    screen->fill_rect({20, 20, 10, 10}, 0, kGreen);
    Image image = screen.shot();
    CHECK(pixel(image, 5, 5) == kBlue);
    CHECK(pixel(image, 25, 25) == kGreen);

    // After reading, the frame goes on with the same picture.
    screen->fill_rect({0, 0, 5, 5}, 0, kYellow);
    image = screen.shot();
    CHECK(pixel(image, 2, 2) == kYellow);
    CHECK(pixel(image, 25, 25) == kGreen);

    // Linear 0.5 is stored as 188.
    clear_with_own_pass(gpu, {0.5f, 0.0f, 1.0f, 1.0f}, true);
    CHECK(similar(pixel(screen.shot(), 1, 1), {188, 0, 255, 255}));
    screen->present();
}

TEST_CASE("the area for other code") {
    // 100 x 100 units in a window of 300 x 200 pixels: bars of 50 pixels.
    Screen screen(300, 200, 100, 100);
    GpuRenderer2D& gpu = gpu_of(*screen.renderer);
    CHECK(gpu.picture_size() == Vec2{300, 200});
    screen->begin_frame(kWhite);
    {
        const GpuTarget2D target = gpu.begin_foreign();
        CHECK(target.width == 300);
        CHECK(target.height == 200);
        CHECK(target.area == Rect{50, 0, 200, 200});
    }
    const auto picture = screen->create_target(40, 30);
    REQUIRE(picture.ok());
    screen->set_target(picture.value().get());
    clear_with_own_pass(gpu, {1.0f, 0.0f, 0.0f, 1.0f}, false);
    {
        const GpuTarget2D target = gpu.begin_foreign();
        CHECK(target.width == 40);
        CHECK(target.area == Rect{0, 0, 40, 30});
    }
    // No 2D drawing in this target; it can be drawn all the same.
    screen->set_target(nullptr);
    SpriteDraw sprite;
    sprite.texture = &picture.value()->texture();
    sprite.position = {50, 50};
    sprite.size = {40, 30};
    screen->draw_sprite(sprite);
    const Image image = screen.shot();
    CHECK(pixel(image, 150, 100) == kRed);
    CHECK(pixel(image, 60, 10) == kWhite);
    CHECK(pixel(image, 10, 100) == kBlack);
    const auto* native = static_cast<const GpuTexture2D*>(sprite.texture->native());
    CHECK(device().describe(native->texture)->width == 40);
    screen->present();
}

TEST_CASE("a target that is drawn before anything was drawn into it is empty") {
    Screen screen;
    const auto target = screen->create_target(16, 16);
    REQUIRE(target.ok());
    screen->begin_frame(kGreen);
    SpriteDraw sprite;
    sprite.texture = &target.value()->texture();
    sprite.position = {32, 32};
    sprite.size = {16, 16};
    screen->draw_sprite(sprite);
    CHECK(pixel(screen.shot(), 32, 32) == kGreen);
    screen->present();
}

TEST_CASE("the picture follows the window") {
    Screen screen(200, 100, 100, 100);
    SDL_Window* window = screen.window->native();
    for (const auto& [width, height] : {std::pair{300, 200}, {120, 400}, {1, 1}, {200, 100}}) {
        CAPTURE(width);
        SDL_SetWindowSize(window, width, height);
        SDL_SyncWindow(window);
        screen->begin_frame(kRed);
        const Image image = screen.shot();
        CHECK(image.width == width);
        CHECK(image.height == height);
        const int side = std::min(width, height);
        CHECK(count_pixels(image, kRed) == side * side);
        screen->present();
    }
    const Rect area = screen->screen_rect_in_window();
    CHECK(area == Rect{50, 0, 100, 100});
}

TEST_CASE("without a window the picture has the virtual size") {
    auto created = create_gpu_renderer_2d(device(), nullptr, {.virtual_width = 80, .virtual_height = 60});
    REQUIRE(created.ok());
    Renderer2D& renderer = *created.value();
    // Reading and drawing do not need begin_frame.
    renderer.fill_rect({0, 0, 80, 60}, 0, kBlue);
    const auto image = renderer.read_pixels();
    REQUIRE(image.ok());
    CHECK(image.value().width == 80);
    CHECK(count_pixels(image.value(), kBlue) == 80 * 60);
    CHECK_FALSE(create_gpu_renderer_2d(device(), nullptr, {.virtual_width = 0}).ok());
}

TEST_CASE("textures, targets and fonts may live longer than their renderer, and end in the middle of a frame") {
    std::unique_ptr<Texture> texture;
    std::unique_ptr<RenderTarget> target;
    std::unique_ptr<Font> font;
    {
        Screen screen;
        texture = screen.texture(quarters(8));
        target = std::move(screen->create_target(8, 8)).value();
        font = screen.font();
        screen->begin_frame(kBlack);
        {
            const auto short_lived = screen.texture(quarters(4));
            SpriteDraw sprite;
            sprite.texture = short_lived.get();
            sprite.position = {32, 32};
            sprite.size = {4, 4};
            screen->draw_sprite(sprite);
        }
        TextDraw text;
        text.font = font.get();
        text.text = "text";
        screen->draw_text(text);
        CHECK(pixel(screen.shot(), 31, 31) == kRed);
        {
            const auto current = std::move(screen->create_target(8, 8)).value();
            screen->set_target(current.get());
            screen->fill_rect({0, 0, 8, 8}, 0, kRed);
        }
        screen->fill_rect({0, 0, 8, 8}, 0, kGreen);  // the window is the target again
        CHECK(pixel(screen.shot(), 1, 1) == kGreen);
        // The renderer ends with an open frame.
    }
}

TEST_CASE("a picture drawn into itself is an error, not a crash") {
    Screen screen;
    const auto target = std::move(screen->create_target(8, 8)).value();
    screen->begin_frame(kBlack);
    screen->set_target(target.get());
    SpriteDraw sprite;
    sprite.texture = &target->texture();
    sprite.size = {8, 8};
    screen->draw_sprite(sprite);
    screen->present();
}

TEST_CASE("neighbours with the same texture are one draw call") {
    Screen screen;
    const auto a = screen.texture(quarters(8)), b = screen.texture(quarters(8));
    screen->begin_frame(kBlack);
    SpriteDraw sprite;
    sprite.size = {4, 4};
    for (int i = 0; i < 1000; ++i) {
        sprite.texture = i < 500 ? a.get() : b.get();
        sprite.position = {static_cast<float>(i % 64), static_cast<float>(i / 64)};
        screen->draw_sprite(sprite);
    }
    screen->flush();
    CHECK(screen->stats().draw_calls == 2);
    CHECK(screen->stats().sprites == 1000);
    screen->present();
}

TEST_CASE("each part of the frame is measured") {
    if (!device().capabilities().timestamps) return;
    Screen screen;
    REQUIRE(device().set_timing(true));
    for (int i = 0; i < 6; ++i) {
        screen->begin_frame(kBlack);
        screen->fill_rect({0, 0, 64, 64}, 0, kRed);
        screen->present();
    }
    const gpu::FrameTimings& timings = device().timings();
    REQUIRE(timings.labels.size() == 2);
    CHECK(timings.labels[0].name == "frame");
    CHECK(timings.labels[1].name == "2D");
    CHECK(timings.labels[1].depth == 1);
    device().set_timing(false);
}

TEST_CASE("a lost graphics card ends drawing without a crash") {
    // A device of its own, because it cannot be used afterwards.
    auto own = gpu::Device::create({.validation = true});
    REQUIRE(own.ok());
    {
        auto created = create_gpu_renderer_2d(*own.value(), nullptr, {.virtual_width = 32, .virtual_height = 32});
        REQUIRE(created.ok());
        Renderer2D& renderer = *created.value();
        const auto texture = std::move(renderer.create_texture(quarters(8), TextureFilter::Nearest)).value();
        renderer.begin_frame(kBlack);
        renderer.present();
        CHECK(gpu_of(renderer).working());
        renderer.begin_frame(kBlack);
        own.value()->fail_next_submission();
        renderer.present();
        CHECK_FALSE(gpu_of(renderer).working());
        for (int i = 0; i < 3; ++i) {
            renderer.begin_frame(kBlack);
            SpriteDraw sprite;
            sprite.texture = texture.get();
            sprite.size = {8, 8};
            renderer.draw_sprite(sprite);
            CHECK_FALSE(renderer.read_pixels().ok());
            renderer.present();
        }
    }
    CHECK(own.value()->validation_messages().empty());
}

// Only with a real display; CTest runs it with Xvfb.
TEST_CASE("window: the picture is shown") {
    const char* driver = std::getenv("SDL_VIDEODRIVER");
    if (!driver || std::strcmp(driver, "dummy") == 0) return;
    auto window = Window::create({.title = "test", .width = 200, .height = 100});
    REQUIRE(window.ok());
    auto chain = device().create_swap_chain(*window.value(), {.vsync = false});
    REQUIRE(chain.ok());
    {
        auto created = create_gpu_renderer_2d(device(), chain.value().get(),
                                              {.virtual_width = 100, .virtual_height = 100}, window.value().get());
        REQUIRE(created.ok());
        Renderer2D& renderer = *created.value();
        Input input;
        const auto frames = [&](int count) {
            for (int i = 0; i < count; ++i) {
                window.value()->poll_events(input);
                renderer.begin_frame(kRed);
                renderer.fill_rect({0, 0, 50, 100}, 0, kGreen);
                renderer.present();
            }
        };
        const auto shown = [&](int width) {
            CHECK(window.value()->pixel_size().x == static_cast<float>(width));
            CHECK(chain.value()->width() == width);
        };
        frames(3);
        shown(200);
        SDL_SetWindowSize(window.value()->native(), 320, 240);
        SDL_SyncWindow(window.value()->native());
        frames(3);
        shown(320);

        SDL_MinimizeWindow(window.value()->native());
        SDL_SyncWindow(window.value()->native());
        frames(3);  // nothing to show it on, but no error
        const auto picture = renderer.read_pixels();
        REQUIRE(picture.ok());
        CHECK(picture.value().width == 320);
        SDL_RestoreWindow(window.value()->native());
        SDL_SyncWindow(window.value()->native());
        frames(3);
        CHECK(gpu_of(renderer).working());
    }
}

#include <thread>

#include "fixture.hpp"

using namespace test;

TEST_CASE("camera view maps between world and screen") {
    CameraView view{{100.0f, 50.0f}, 2.0f, 0.0f, {640.0f, 360.0f}};
    CHECK(view.world_to_screen({100.0f, 50.0f}) == Vec2{320.0f, 180.0f});
    CHECK(view.world_to_screen({110.0f, 40.0f}) == Vec2{340.0f, 160.0f});
    CHECK(view.screen_to_world({340.0f, 160.0f}) == Vec2{110.0f, 40.0f});
    CHECK(view.visible_bounds() == Rect{-60.0f, -40.0f, 320.0f, 180.0f});

    view.rotation = 90.0f;
    CHECK(view.visible_bounds() == Rect{10.0f, -110.0f, 180.0f, 320.0f});
    view.rotation = 30.0f;
    const Vec2 p = view.screen_to_world(view.world_to_screen({12.0f, 34.0f}));
    CHECK(p.x == doctest::Approx(12.0f));
    CHECK(p.y == doctest::Approx(34.0f));
}

TEST_CASE("sprites: position, pivot and size") {
    Screen s;
    const auto t = s.texture(quarters(16));
    s->begin_frame(kBlack);
    SpriteDraw d;
    d.texture = t.get();
    d.position = {20.0f, 30.0f};
    d.size = {16.0f, 16.0f};
    s->draw_sprite(d);                       // covers 12..28, 22..38
    d.pivot = {0.0f, 0.0f};
    d.position = {40.0f, 0.0f};
    d.size = {8.0f, 8.0f};
    s->draw_sprite(d);
    const Image image = s.shot("sprites");
    CHECK(pixel(image, 12, 22) == kRed);
    CHECK(pixel(image, 11, 22) == kBlack);
    CHECK(pixel(image, 12, 21) == kBlack);
    CHECK(pixel(image, 19, 29) == kRed);
    CHECK(pixel(image, 20, 29) == kGreen);
    CHECK(pixel(image, 27, 22) == kGreen);
    CHECK(pixel(image, 28, 22) == kBlack);
    CHECK(pixel(image, 12, 37) == kBlue);
    CHECK(pixel(image, 27, 37) == kWhite);
    CHECK(pixel(image, 27, 38) == kBlack);
    CHECK(pixel(image, 40, 0) == kRed);
    CHECK(pixel(image, 47, 7) == kWhite);
    CHECK(pixel(image, 48, 7) == kBlack);
}

TEST_CASE("sprites: flips and rotation") {
    Screen s;
    const auto t = s.texture(quarters(16));
    // Colors of the corners: top left, top right, bottom left, bottom right.
    const auto corners = [&](bool flip_x, bool flip_y, float rotation) {
        s->begin_frame(kBlack);
        SpriteDraw d;
        d.texture = t.get();
        d.position = {32.0f, 32.0f};
        d.size = {16.0f, 16.0f};
        d.flip_x = flip_x;
        d.flip_y = flip_y;
        d.rotation = rotation;
        s->draw_sprite(d);
        const Image image = s.shot();
        CHECK(count_pixels(image, kRed) == 64);
        CHECK(count_pixels(image, kWhite) == 64);
        return std::vector<Color>{pixel(image, 24, 24), pixel(image, 39, 24), pixel(image, 24, 39),
                                  pixel(image, 39, 39)};
    };
    using V = std::vector<Color>;
    CHECK(corners(false, false, 0.0f) == V{kRed, kGreen, kBlue, kWhite});
    CHECK(corners(true, false, 0.0f) == V{kGreen, kRed, kWhite, kBlue});
    CHECK(corners(false, true, 0.0f) == V{kBlue, kWhite, kRed, kGreen});
    CHECK(corners(true, true, 0.0f) == V{kWhite, kBlue, kGreen, kRed});
    CHECK(corners(false, false, 90.0f) == V{kBlue, kRed, kWhite, kGreen});       // clockwise
    CHECK(corners(false, false, -90.0f) == V{kGreen, kWhite, kRed, kBlue});
    CHECK(corners(false, false, 180.0f) == V{kWhite, kBlue, kGreen, kRed});
    CHECK(corners(false, false, 450.0f) == V{kBlue, kRed, kWhite, kGreen});
    CHECK(corners(true, false, 90.0f) == V{kWhite, kGreen, kBlue, kRed});        // first the flip, then the turn
}

TEST_CASE("sprites: rotation by 45 degrees about the pivot") {
    Screen s;
    const auto t = s.texture(blank(20, 20, kRed));
    s->begin_frame(kBlack);
    SpriteDraw d;
    d.texture = t.get();
    d.position = {32.0f, 32.0f};
    d.size = {20.0f, 20.0f};
    d.rotation = 45.0f;
    s->draw_sprite(d);
    const Image image = s.shot("diamond");
    CHECK(pixel(image, 32, 32) == kRed);
    CHECK(pixel(image, 32, 20) == kRed);         // half of the diagonal is 14.1
    CHECK(pixel(image, 44, 32) == kRed);
    CHECK(pixel(image, 23, 23) == kBlack);       // the corner of the unturned square
    CHECK(std::abs(count_pixels(image, kRed) - 400) <= 24);
}

TEST_CASE("sprites: regions show nothing of their neighbours") {
    Screen s;
    // 3 x 3 cells of 5 pixels: a size that is not a power of two.
    Image sheet = blank(15, 15, kRed);
    for (int y = 5; y < 10; ++y) {
        for (int x = 5; x < 10; ++x)
            set_pixel(sheet, x, y, x == 5 || y == 5 || x == 9 || y == 9 ? kGreen : kBlue);
    }
    const auto t = s.texture(sheet);
    for (const float rotation : {0.0f, 90.0f}) {
        for (const bool flip : {false, true}) {
            s->begin_frame(kBlack);
            SpriteDraw d;
            d.texture = t.get();
            d.region = {5.0f, 5.0f, 5.0f, 5.0f};
            d.position = {32.0f, 32.0f};
            d.size = {30.0f, 30.0f};
            d.flip_x = flip;
            d.rotation = rotation;
            s->draw_sprite(d);
            const Image image = s.shot();
            CHECK(count_pixels(image, kRed) == 0);
            CHECK(count_pixels(image, kBlue) == 18 * 18);
            CHECK(count_pixels(image, kGreen) == 30 * 30 - 18 * 18);
        }
    }
}

TEST_CASE("sprites: tint and transparency") {
    Screen s;
    const auto t = s.texture(blank(4, 4, kWhite));
    s->begin_frame(kBlack);
    SpriteDraw d;
    d.texture = t.get();
    d.pivot = {};
    d.size = {8.0f, 8.0f};
    d.color = {200, 100, 50, 255};
    s->draw_sprite(d);
    d.position = {16.0f, 0.0f};
    d.color = {255, 255, 255, 128};
    s->draw_sprite(d);
    d.position = {32.0f, 0.0f};
    d.color.a = 0;
    s->draw_sprite(d);
    const Image image = s.shot();
    const Color tinted = pixel(image, 4, 4), half = pixel(image, 20, 4);
    CHECK(std::abs(tinted.r - 200) <= 1);
    CHECK(std::abs(tinted.g - 100) <= 1);
    CHECK(std::abs(tinted.b - 50) <= 1);
    CHECK(std::abs(half.r - 128) <= 2);
    CHECK(pixel(image, 36, 4) == kBlack);
}

TEST_CASE("the virtual screen is scaled with bars, and drawing stays inside") {
    Screen s(200, 100, 50, 50);
    CHECK(s->virtual_size() == Vec2{50.0f, 50.0f});
    CHECK(s->screen_rect_in_window() == Rect{50.0f, 0.0f, 100.0f, 100.0f});
    s->begin_frame({10, 20, 30, 255});
    s->fill_rect({-20.0f, 10.0f, 90.0f, 10.0f}, 0.0f, kRed);
    const Image image = s.shot("bars");
    CHECK(image.width == 200);
    CHECK(pixel(image, 10, 30) == kBlack);
    CHECK(pixel(image, 49, 30) == kBlack);
    CHECK(pixel(image, 50, 30) == kRed);
    CHECK(pixel(image, 149, 39) == kRed);
    CHECK(pixel(image, 150, 30) == kBlack);
    CHECK(pixel(image, 60, 19) == Color{10, 20, 30, 255});
    CHECK(pixel(image, 60, 40) == Color{10, 20, 30, 255});

    s->begin_overlay();
    s->fill_rect({0.0f, 0.0f, 10.0f, 10.0f}, 0.0f, kGreen);
    CHECK(pixel(s.shot(), 9, 9) == kGreen);
    s->present();
}

TEST_CASE("a screen that fills the window has more units on the longer side") {
    Screen s(200, 100, 50, 50, ScreenFit::Expand);
    CHECK(s->virtual_size() == Vec2{100.0f, 50.0f});
    CHECK(s->screen_rect_in_window() == Rect{0.0f, 0.0f, 200.0f, 100.0f});
    s->begin_frame({10, 20, 30, 255});
    s->fill_rect({-20.0f, 10.0f, 115.0f, 10.0f}, 0.0f, kRed);
    const Image image = s.shot("expand");
    CHECK(pixel(image, 0, 30) == kRed);
    CHECK(pixel(image, 189, 39) == kRed);
    CHECK(pixel(image, 190, 30) == Color{10, 20, 30, 255});
    CHECK(pixel(image, 199, 99) == Color{10, 20, 30, 255});
    s->present();

    CHECK(Screen(90, 120, 30, 20, ScreenFit::Expand)->virtual_size() == Vec2{30.0f, 40.0f});
    CHECK(Screen(192, 108, 128, 72, ScreenFit::Expand)->virtual_size() == Vec2{128.0f, 72.0f});
    // No rounding on the side that keeps its size.
    CHECK(Screen(683, 384, 1280, 720, ScreenFit::Expand)->virtual_size().y == 720.0f);
}

TEST_CASE("views: centre and zoom, then back to the screen") {
    Screen s;
    s->begin_frame(kBlack);
    s->set_view({{100.0f, 100.0f}, 2.0f, 0.0f, {64.0f, 64.0f}});
    s->fill_rect({100.0f, 100.0f, 4.0f, 4.0f}, 0.0f, kRed);        // 32..40
    s->set_screen_space();
    s->fill_rect({0.0f, 0.0f, 4.0f, 4.0f}, 0.0f, kGreen);
    const Image image = s.shot();
    CHECK(pixel(image, 32, 32) == kRed);
    CHECK(pixel(image, 39, 39) == kRed);
    CHECK(pixel(image, 40, 39) == kBlack);
    CHECK(count_pixels(image, kRed) == 64);
    CHECK(count_pixels(image, kGreen) == 16);
}

TEST_CASE("shapes") {
    Screen s(100, 100);
    s->begin_frame(kBlack);
    s->outline_rect({10.0f, 10.0f, 20.0f, 10.0f}, 0.0f, kRed);
    s->fill_circle({60.0f, 30.0f}, 15.0f, kGreen);
    s->outline_circle({60.0f, 70.0f}, 15.0f, kBlue);
    s->draw_line({5.0f, 50.0f}, {25.0f, 50.0f}, kYellow);
    s->draw_line({5.0f, 60.0f}, {5.0f, 80.0f}, kYellow);
    s->draw_line({10.0f, 60.0f}, {30.0f, 75.0f}, kWhite);
    s->fill_rect({80.0f, 5.0f, 10.0f, 10.0f}, 45.0f, kWhite);
    const Image image = s.shot("shapes");
    CHECK(count_pixels(image, kRed) == 2 * 20 + 2 * 8);
    CHECK(pixel(image, 10, 10) == kRed);
    CHECK(pixel(image, 29, 19) == kRed);
    CHECK(pixel(image, 15, 15) == kBlack);
    CHECK(std::abs(count_pixels(image, kGreen) - 707) < 40);
    CHECK(pixel(image, 60, 30) == kGreen);
    CHECK(pixel(image, 60, 70) == kBlack);
    CHECK(pixel(image, 74, 70) == kBlue);
    CHECK(count_pixels(image, kBlue) > 60);
    CHECK(count_pixels(image, kBlue) < 160);
    CHECK(pixel(image, 15, 50) == kYellow);
    CHECK(pixel(image, 5, 70) == kYellow);
    CHECK(std::abs(count_pixels(image, kYellow) - 40) <= 2);
}

TEST_CASE("many sprites with one texture are one draw call") {
    Screen s;
    const auto a = s.texture(blank(4, 4, kRed));
    const auto b = s.texture(blank(4, 4, kGreen));
    s->begin_frame(kBlack);
    SpriteDraw d;
    d.size = {4.0f, 4.0f};
    d.texture = a.get();
    for (int i = 0; i < 5000; ++i) {
        d.position = {static_cast<float>(i % 64), static_cast<float>(i / 64 % 64)};
        d.rotation = static_cast<float>(i);
        s->draw_sprite(d);
    }
    s->flush();
    CHECK(s->stats().draw_calls == 1);
    CHECK(s->stats().sprites == 5000);
    // A change of texture ends the batch; a change of the view does not.
    d.texture = b.get();
    s->draw_sprite(d);
    s->set_view({{0.0f, 0.0f}, 2.0f, 0.0f, {64.0f, 64.0f}});
    s->draw_sprite(d);
    d.texture = a.get();
    s->draw_sprite(d);
    s->flush();
    s->flush();
    CHECK(s->stats().draw_calls == 3);
    s->begin_frame(kBlack);
    CHECK(s->stats().draw_calls == 0);
}

TEST_CASE("render targets") {
    Screen s(100, 100, 50, 50);
    auto created = s->create_target(20, 10);
    REQUIRE(created.ok());
    const std::unique_ptr<RenderTarget> target = std::move(created).value();
    CHECK(target->texture().width() == 20);
    CHECK_FALSE(s->create_target(0, 10).ok());

    s->begin_frame(kBlack);
    s->set_target(target.get());
    s->clear({0, 0, 0, 0});
    s->fill_rect({0.0f, 0.0f, 10.0f, 10.0f}, 0.0f, kRed);           // one unit is one pixel here
    const Image inside = s.shot();
    CHECK(inside.width == 20);
    CHECK(inside.height == 10);
    CHECK(count_pixels(inside, kRed) == 100);
    CHECK(pixel(inside, 15, 5).a == 0);

    s->set_target(nullptr);
    SpriteDraw d;
    d.texture = &target->texture();
    d.pivot = {};
    d.position = {10.0f, 10.0f};
    d.size = {20.0f, 10.0f};
    s->draw_sprite(d);
    const Image image = s.shot();
    CHECK(pixel(image, 20, 20) == kRed);
    CHECK(pixel(image, 39, 39) == kRed);
    CHECK(pixel(image, 41, 20) == kBlack);
    s->present();
}

TEST_CASE("textures and fonts may outlive the renderer, and may go while they are in a batch") {
    std::unique_ptr<Texture> texture;
    std::unique_ptr<Font> font;
    {
        Screen s;
        s->begin_frame(kBlack);
        {
            const auto gone = s.texture(blank(4, 4, kRed));
            SpriteDraw d;
            d.texture = gone.get();
            d.pivot = {};
            d.size = {4.0f, 4.0f};
            s->draw_sprite(d);
        }
        CHECK(count_pixels(s.shot(), kRed) == 16);
        {
            auto target = s->create_target(8, 8);
            REQUIRE(target.ok());
            s->set_target(target.value().get());
        }
        s->fill_rect({0.0f, 0.0f, 64.0f, 64.0f}, 0.0f, kGreen);       // back on the window
        CHECK(count_pixels(s.shot(), kGreen) == 64 * 64);
        texture = s.texture(blank(4, 4));
        font = s.font();
        s->measure_text(*font, "abc", 16.0f, 0.0f);
        TextDraw t;
        t.font = font.get();
        t.text = "abc";
        s->draw_text(t);
        s->present();
    }
    CHECK(texture->width() == 4);
    texture.reset();
    font.reset();
}

TEST_CASE("images: PNG round trip and errors") {
    const Image image = quarters(8);
    REQUIRE(write_png(image, "round.png").ok());
    const auto bytes = read_bytes("round.png");
    REQUIRE(bytes.ok());
    const auto back = decode_image(bytes.value().data(), bytes.value().size());
    REQUIRE(back.ok());
    CHECK(back.value().width == 8);
    CHECK(back.value().rgba == image.rgba);
    const std::byte junk[4]{};
    CHECK_FALSE(decode_image(junk, sizeof junk).ok());
    CHECK_FALSE(decode_image(nullptr, 0).ok());
    CHECK_FALSE(write_png(Image{2, 2, {}}, "bad.png").ok());
    CHECK_FALSE(write_png(image, "no/such/folder/x.png").ok());
    Screen s;
    CHECK_FALSE(s->create_texture(Image{}, TextureFilter::Nearest).ok());
    CHECK_FALSE(s->create_font({}).ok());
    CHECK_FALSE(s->create_font(std::vector<std::byte>(100)).ok());
}

TEST_CASE("images: a broken file fails, also on another thread") {
    bool failed = false;
    std::thread worker([&] {
        const std::vector<std::byte> junk(64, std::byte{7});
        failed = !decode_image(junk.data(), junk.size()).ok();  // the address sanitizer looks for leaks here
    });
    worker.join();
    CHECK(failed);
}

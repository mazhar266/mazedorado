#include "fixture.hpp"

using namespace test;

namespace {

// Bounds of all pixels that are not black.
Rect ink(const Image& image) {
    int x0 = image.width, y0 = image.height, x1 = -1, y1 = -1;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const Color c = pixel(image, x, y);
            if (c.r < 40 && c.g < 40 && c.b < 40) continue;
            x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        }
    }
    if (x1 < 0) return {};
    return {static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(x1 - x0 + 1),
            static_cast<float>(y1 - y0 + 1)};
}

}  // namespace

TEST_CASE("text: measuring, lines and wrapping") {
    Screen s;
    const auto font = s.font();
    const auto size = [&](std::string_view text, float wrap = 0.0f, float height = 16.0f) {
        return s->measure_text(*font, text, height, wrap);
    };
    const Vec2 one = size("mm");
    CHECK(one.x > 8.0f);
    CHECK(one.y >= 10.0f);
    CHECK(size("") == Vec2{});
    CHECK(size("mmmm").x == doctest::Approx(one.x * 2.0f));             // a font with equal widths
    CHECK(size("mm\nm").x == one.x);
    const float line = size("m\nm").y - one.y;
    CHECK(line > 8.0f);
    CHECK(size("m\n\nm").y == doctest::Approx(one.y + 2.0f * line));

    // "aaa bbb ccc" with room for seven letters: two lines.
    const float letter = one.x / 2.0f;
    CHECK(size("aaa bbb ccc", letter * 7.5f) == Vec2{letter * 7.0f, one.y + line});
    CHECK(size("aaa bbb ccc", letter * 3.5f) == Vec2{letter * 3.0f, one.y + 2.0f * line});
    CHECK(size("aaa bbb ccc", 1000.0f) == size("aaa bbb ccc"));
    // A word that is too long is cut.
    CHECK(size("aaaaaa", letter * 2.5f) == Vec2{letter * 2.0f, one.y + 2.0f * line});
    CHECK(size("a aaaa", letter * 2.5f) == Vec2{letter * 2.0f, one.y + 2.0f * line});
    // Even with no room at all, every letter gets a line and the loop ends.
    CHECK(size("abc", 0.5f).y == doctest::Approx(one.y + 2.0f * line));
    CHECK(size("mm", 0.0f, 32.0f).x == doctest::Approx(one.x * 2.0f).epsilon(0.1));
    CHECK(size("mm", 0.0f, 0.0f) == Vec2{});
    size("\xff\xfe broken \xc3");                                       // wrong UTF-8 does not crash
}

TEST_CASE("text: drawn where it was measured, with color and pivot") {
    Screen s(200, 100);
    const auto font = s.font();
    TextDraw t;
    t.font = font.get();
    t.text = "Hello";
    t.position = {20.0f, 30.0f};
    t.color = kGreen;
    const Vec2 size = s->measure_text(*font, t.text, t.size, 0.0f);
    s->begin_frame(kBlack);
    s->draw_text(t);
    const Rect plain = ink(s.shot("text"));
    REQUIRE_FALSE(plain.empty());
    CHECK(plain.x >= 20.0f);
    CHECK(plain.x < 24.0f);
    CHECK(plain.y >= 30.0f);
    CHECK(plain.x + plain.w <= 20.0f + size.x + 1.0f);
    CHECK(plain.y + plain.h <= 30.0f + size.y + 1.0f);
    const Image image = s.shot();
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            REQUIRE(pixel(image, x, y).r == 0);
            REQUIRE(pixel(image, x, y).b == 0);
        }
    }
    CHECK(s->stats().sprites == 5);
    CHECK(s->stats().draw_calls == 1);

    t.pivot = {1.0f, 1.0f};
    t.position = Vec2{20.0f, 30.0f} + size;
    s->begin_frame(kBlack);
    s->draw_text(t);
    CHECK(ink(s.shot()) == plain);
}

TEST_CASE("text: zoom gives sharp, larger letters in the same place") {
    Screen s(200, 100);
    const auto font = s.font();
    TextDraw t;
    t.font = font.get();
    t.text = "Hello";
    s->begin_frame(kBlack);
    s->draw_text(t);
    const Rect small = ink(s.shot());
    s->begin_frame(kBlack);
    s->set_view({{50.0f, 25.0f}, 2.0f, 0.0f, {200.0f, 100.0f}});        // the same top left corner
    s->draw_text(t);
    const Rect large = ink(s.shot("text_zoom"));
    CHECK(std::abs(large.w - 2.0f * small.w) <= 3.0f);
    CHECK(std::abs(large.h - 2.0f * small.h) <= 3.0f);
    CHECK(std::abs(large.x - 2.0f * small.x) <= 2.0f);

    s->begin_frame(kBlack);
    t.position = {100.0f, 20.0f};
    t.rotation = 90.0f;
    s->draw_text(t);
    const Rect turned = ink(s.shot("text_turned"));
    CHECK(std::abs(turned.h - small.w) <= 2.0f);
    CHECK(std::abs(turned.w - small.h) <= 2.0f);
    CHECK(turned.x + turned.w <= 101.0f);
}

TEST_CASE("text: many sizes and letters do not break the glyph atlas") {
    Screen s(200, 100);
    const auto font = s.font();
    std::string all;
    for (char c = 33; c < 127; ++c)
        all += c;
    TextDraw t;
    t.font = font.get();
    t.text = all;
    s->begin_frame(kBlack);
    for (int size = 8; size < 260; size += 6) {                          // more than fits on all pages
        t.size = static_cast<float>(size);
        s->draw_text(t);
    }
    s->present();
    s->begin_frame(kBlack);
    t.text = "Hello";
    t.size = 16.0f;
    s->draw_text(t);
    const Rect after = ink(s.shot());
    Screen fresh(200, 100);
    const auto other = fresh.font();
    t.font = other.get();
    fresh->begin_frame(kBlack);
    fresh->draw_text(t);
    CHECK(ink(fresh.shot()) == after);
}

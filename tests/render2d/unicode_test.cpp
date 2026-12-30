// Text in many scripts. The fonts are parts of Noto Sans; see data/Noto-README.txt.
#include <chrono>
#include <map>
#include <random>
#include <set>

#include "fixture.hpp"
#include "font.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/render2d/default_font.hpp"
#include "maze/render2d/scene_renderer.hpp"
#include "maze/render2d/text.hpp"

using namespace test;

namespace {

const char* const kSans = "NotoSans-Test.ttf";
const char* const kBengali = "NotoSansBengali-Test.ttf";
const char* const kArabic = "NotoSansArabic-Test.ttf";
const char* const kHebrew = "NotoSansHebrew-Test.ttf";
const char* const kDevanagari = "NotoSansDevanagari-Test.ttf";
const char* const kHan = "NotoSansSC-Test.otf";
const char* const kEmoji = "NotoEmoji-Test.ttf";

std::shared_ptr<Font> open_font(Screen& s, const std::string& file) {
    auto bytes = read_bytes(std::string(MAZE_TEST_DATA_DIR) + "/" + file);
    REQUIRE(bytes.ok());
    auto font = s->create_font(std::move(bytes).value());
    REQUIRE(font.ok());
    return std::shared_ptr<Font>(std::move(font).value());
}

// A main font with fallbacks, as the asset loader makes it.
struct Fonts {
    std::shared_ptr<Font> main;
    explicit Fonts(Screen& s, const std::string& first = kSans,
                   const std::vector<std::string>& others = {kBengali, kArabic, kHebrew, kDevanagari, kHan, kEmoji})
        : main(open_font(s, first)) {
        std::vector<AssetHandle<Font>> handles;
        for (const std::string& file : others) {
            auto slot = std::make_shared<AssetSlot>();
            slot->state = AssetState::Ready;
            slot->data = std::shared_ptr<const Font>(open_font(s, file));
            handles.emplace_back(slot);
        }
        file().set_fallbacks(std::move(handles));
    }
    FontFile& file() const { return dynamic_cast<FontFile&>(*main); }
    TextLayout layout(std::string_view text, float wrap = 0.0f, TextDirection direction = TextDirection::Auto,
                      float size = 32.0f) const {
        return *file().layout(text, size, wrap, direction);
    }
};

std::vector<std::uint32_t> indices(const TextLayout& layout) {
    std::vector<std::uint32_t> out;
    for (const PlacedGlyph& g : layout.glyphs)
        out.push_back(g.index);
    return out;
}

// The characters of the text in the order in which they are seen, spaces left out. Only for text in which each
// character is one glyph.
std::string seen(const TextLayout& layout, std::string_view text) {
    std::vector<PlacedGlyph> glyphs = layout.glyphs;
    std::stable_sort(glyphs.begin(), glyphs.end(),
                     [](const PlacedGlyph& a, const PlacedGlyph& b) { return a.pen.x < b.pen.x; });
    std::string out;
    for (const PlacedGlyph& g : glyphs) {
        std::size_t end = g.source + 1;
        while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
            ++end;
        out += text.substr(g.source, end - g.source);
    }
    return out;
}

std::set<std::uint32_t> sources(const TextLayout& layout) {
    std::set<std::uint32_t> out;
    for (const PlacedGlyph& g : layout.glyphs)
        out.insert(g.source);
    return out;
}

Image draw(Screen& s, const Font& font, std::string_view text, float size, float wrap = 0.0f,
           TextDirection direction = TextDirection::Auto, const std::string& name = {}) {
    TextDraw t;
    t.font = &font;
    t.text = text;
    t.size = size;
    t.position = {4.0f, 4.0f};
    t.wrap_width = wrap;
    t.direction = direction;
    s->begin_frame(kBlack);
    s->draw_text(t);
    return s.shot(name);
}

const char* const kBengaliText =
    "আমার সোনার বাংলা, আমি তোমায় ভালোবাসি। চিরদিন তোমার আকাশ, তোমার বাতাস, আমার প্রাণে বাজায় বাঁশি॥";
const char* const kArabicText = "يولد جميع الناس أحرارا متساوين في الكرامة والحقوق. وقد وهبوا عقلا وضميرا";
const char* const kHebrewText = "כל בני אדם נולדו בני חורין ושווים בערכם ובזכויותיהם";
const char* const kHindiText = "सभी मनुष्यों को गौरव और अधिकारों के मामले में जन्मजात स्वतन्त्रता प्राप्त है";
const char* const kHanText = "我们在这里写中文没有空格的很长句子也要换行。";

}  // namespace

TEST_CASE("unicode: the same glyphs as the reference program of HarfBuzz") {
    // Made with uharfbuzz from the same font files, not with this engine. In the order seen, from left to right.
    struct Case {
        const char* font;
        const char* text;
        std::vector<std::uint32_t> glyphs;
    };
    const std::vector<Case> cases = {
        {kBengali, "কি", {60, 25}},
        {kBengali, "ক্ষ", {135}},
        {kBengali, "স্ত্র", {251, 305}},
        {kBengali, "বাংলা", {47, 59, 11, 52, 59}},
        {kBengali, "কো", {398, 25, 59}},
        {kBengali, "র্ক", {25, 132}},
        {kBengali, "ন্দ্র", {349, 224, 324, 288}},
        {kArabic, "ب", {172, 9}},
        {kArabic, "ببب", {172, 10, 172, 11, 172, 13}},
        {kArabic, "لا", {5, 58}},
        {kArabic, "سلام", {59, 6, 56, 28}},
        {kArabic, "مرحبا", {4, 172, 11, 20, 24, 64}},
        {kArabic, "بِ", {196, 172, 9}},
        {kDevanagari, "कि", {447, 52}},
        {kDevanagari, "क्ष", {86}},
        {kDevanagari, "र्क", {52, 408}},
        {kDevanagari, "हिन्दी", {446, 84, 150, 69, 29}},
        {kHebrew, "שלום", {23, 124, 55, 96}},
        {kHebrew, "שָׁ", {79, 100, 96}},
        {kEmoji, "👨‍👩‍👧", {66}},
        {kEmoji, "👍🏽", {35}},
        {kEmoji, "🇧🇩", {150}},
        {kEmoji, "😀", {41}},
    };
    Screen s;
    for (const Case& c : cases) {
        CAPTURE(c.text);
        const Fonts alone(s, c.font, {});
        CHECK(indices(alone.layout(c.text)) == c.glyphs);
        // Also as a fallback, and between other letters.
        const Fonts mixed(s);
        CHECK(indices(mixed.layout(c.text)) == c.glyphs);
        const auto all = indices(mixed.layout(std::string("a ") + c.text + " b"));
        REQUIRE(all.size() == c.glyphs.size() + 2);
        CHECK(std::vector(all.begin() + 1, all.end() - 1) == c.glyphs);
    }
}

TEST_CASE("unicode: a Bengali vowel sign stands before its consonant, and a conjunct is one shape") {
    Screen s(200, 80);
    const Fonts fonts(s, kBengali, {});
    const TextLayout ki = fonts.layout("কি"), k = fonts.layout("ক");
    REQUIRE(ki.glyphs.size() == 2);
    CHECK(ki.glyphs[1].index == k.glyphs[0].index);       // the letter comes second
    CHECK(ki.glyphs[0].pen.x < ki.glyphs[1].pen.x);
    CHECK(fonts.layout("ক্ষ").glyphs.size() == 1);
    CHECK(fonts.layout("ক্ষ").size.x < fonts.layout("ক").size.x + fonts.layout("ষ").size.x);
}

TEST_CASE("unicode: the parts of joined letters meet") {
    // Every column between the first and the last pixel of the word has ink: no gaps in the line on which Bengali and
    // Hindi letters hang, nor between joined Arabic letters.
    // Only words whose letters fill that line: the last sign of "বাং" and the first letter of "भारत" leave it open.
    Screen s(400, 160);
    const Fonts fonts(s);
    for (const std::string word : {"মামলা", "সমস্ত", "समान", "हिन्दी", "بببببب", "سلسلة"}) {
        for (const float size : {12.0f, 16.0f, 20.0f, 27.0f, 40.0f, 64.0f}) {
            CAPTURE(word);
            CAPTURE(size);
            const Image image = draw(s, *fonts.main, word, size);
            int first = -1, last = -1;
            std::vector<int> column(static_cast<std::size_t>(image.width));
            for (int x = 0; x < image.width; ++x) {
                for (int y = 0; y < image.height; ++y)
                    column[static_cast<std::size_t>(x)] =
                        std::max<int>(column[static_cast<std::size_t>(x)], pixel(image, x, y).r);
                if (column[static_cast<std::size_t>(x)] > 60) {
                    if (first < 0) first = x;
                    last = x;
                }
            }
            REQUIRE(first >= 0);
            for (int x = first; x <= last; ++x)
                CHECK(column[static_cast<std::size_t>(x)] > 60);
        }
    }
}

TEST_CASE("unicode: order of mixed directions") {
    Screen s;
    const Fonts fonts(s);
    const auto order = [&](const std::string& text, TextDirection d = TextDirection::Auto) {
        return seen(fonts.layout(text, 0.0f, d), text);
    };
    CHECK(order("abc") == "abc");
    CHECK(order("אבג") == "גבא");
    CHECK(order("abc אבג def") == "abcגבאdef");
    CHECK(order("אבג abc דהו") == "והדabcגבא");  // starts with Hebrew: reads from the right
    CHECK(order("abc אבג 123 def") == "abc123גבאdef");  // the number belongs to the Hebrew part
    CHECK(order("אבג 123") == "123גבא");
    CHECK(order("١٢٣") == "١٢٣");  // Arabic digits read from the left
    CHECK(order("abc!") == "abc!");
    CHECK(order("abc!", TextDirection::Rtl) == "!abc");
    CHECK(order("אבג!") == "!גבא");
    CHECK(order("אבג!", TextDirection::Ltr) == "גבא!");
    CHECK(order("123 אבג", TextDirection::Ltr) == "123גבא");
    CHECK(order("(אב)") == ")בא(");
    // Mirrored: the glyph of the first bracket in a right-to-left text is the one that opens to the left.
    const auto brackets = indices(fonts.layout("(א)")), plain = indices(fonts.layout("()"));
    REQUIRE(brackets.size() == 3);
    CHECK(brackets[0] == plain[0]);
    CHECK(brackets[2] == plain[1]);

    // Every paragraph has its own direction.
    const TextLayout two = fonts.layout("ab!\nאב!");
    REQUIRE(two.glyphs.size() == 6);
    CHECK(two.glyphs[2].source == 2);
    CHECK(two.glyphs[3].source == 8);

    // Control characters work and are not seen.
    CHECK(order("\u202Eabc\u202C") == "cba");
    CHECK(indices(fonts.layout("a\u2067bc\u2069d")) == indices(fonts.layout("abcd")));
    CHECK(order("\u200Fabc!") == "!abc");
    CHECK(fonts.layout("\u202Eabc\u202C").size == fonts.layout("abc").size);
    std::string deep;
    for (int i = 0; i < 1000; ++i)
        deep += "\u202B\u2067\u202A";
    CHECK(order(deep + "abc") == "abc");
}

TEST_CASE("unicode: lines at the left, in the middle and at the right") {
    Screen s(300, 200);
    const Fonts fonts(s);
    // Left and right end of each line, without the bearings of its letters.
    const auto lines = [&](std::string_view text, float wrap, TextAlign align, TextDirection d = TextDirection::Auto) {
        const auto l = fonts.file().layout(text, 32.0f, wrap, d, align);
        std::map<float, float> starts;
        for (const PlacedGlyph& g : l->glyphs) {
            const auto [it, added] = starts.emplace(g.pen.y, g.pen.x);
            if (!added) it->second = std::min(it->second, g.pen.x);
        }
        std::vector<float> out;
        for (const auto& [y, x] : starts)
            out.push_back(x);
        return std::pair{out, l->size.x};
    };
    using Starts = std::vector<float>;
    const float ab = fonts.layout("ab").size.x, abcd = fonts.layout("abcd").size.x, he = fonts.layout("אב").size.x;

    // Without wrap_width: within the longest line.
    CHECK(lines("abcd\nab", 0.0f, TextAlign::Start) == std::pair{Starts{0, 0}, abcd});
    CHECK(lines("abcd\nab", 0.0f, TextAlign::Left) == std::pair{Starts{0, 0}, abcd});
    CHECK(lines("abcd\nab", 0.0f, TextAlign::Center) == std::pair{Starts{0, std::floor((abcd - ab) / 2)}, abcd});
    CHECK(lines("abcd\nab", 0.0f, TextAlign::Right) == std::pair{Starts{0, abcd - ab}, abcd});

    // Within wrap_width.
    CHECK(lines("abcd\nab", 200.0f, TextAlign::Start) == std::pair{Starts{0, 0}, abcd});
    CHECK(lines("abcd\nab", 200.0f, TextAlign::Right) == std::pair{Starts{200 - abcd, 200 - ab}, 200.0f});
    CHECK(lines("ab", 200.0f, TextAlign::Center) == std::pair{Starts{std::floor((200 - ab) / 2)}, 200.0f});
    CHECK(lines("ab abcd", abcd + 1.0f, TextAlign::Right).first == Starts{abcd + 1 - ab, 1});  // space left out

    // Each paragraph starts at its own edge.
    CHECK(lines("abcd\nאב\nab", 0.0f, TextAlign::Start).first == Starts{0, abcd - he, 0});
    CHECK(lines("abcd\nאב\nab", 200.0f, TextAlign::Start).first == Starts{0, 200 - he, 0});
    CHECK(lines("abcd\nאב", 200.0f, TextAlign::Left).first == Starts{0, 0});
    CHECK(lines("ab אב\nאב ab", 200.0f, TextAlign::Start).first[0] == 0.0f);
    CHECK(lines("ab אב\nאב ab", 200.0f, TextAlign::Start).first[1] > 0.0f);
    CHECK(lines("ab", 200.0f, TextAlign::Start, TextDirection::Rtl).first == Starts{200 - ab});
    CHECK(lines("אב", 200.0f, TextAlign::Start, TextDirection::Ltr).first == Starts{0});
    CHECK(lines("אב", 0.0f, TextAlign::Start) == std::pair{Starts{0}, he});

    // A line longer than wrap_width does not leave the block.
    CHECK(lines("abcd", 5.0f, TextAlign::Right).first.front() >= 0.0f);

    // The size is in proportion for text that is drawn larger than any glyph picture.
    const TextLayout huge = *fonts.file().layout("ab", 1000.0f, 5000.0f, TextDirection::Auto, TextAlign::Right);
    CHECK(huge.size.x == doctest::Approx(5000.0f));

    // In pixels, through the component. The pivot places the block.
    Project project("align", *s.renderer);
    std::filesystem::copy_file(std::string(MAZE_TEST_DATA_DIR) + "/" + kSans, project.root / kSans);
    project.add("main", "font", kSans);
    project.open();
    const auto font = project.assets->load<Font>(AssetId("main"));
    project.assets->wait_all();
    Registry registry;
    const Entity e = spawn(registry, {150.0f, 100.0f});
    Text& text = registry.add<Text>(e);
    text.font = AssetId("main");
    text.text = "HHHH\nH";
    text.size = 32.0f;
    text.wrap_width = 200.0f;
    text.pivot = {0.5f, 0.5f};
    const auto ink = [&](TextAlign align) {
        text.align = align;
        s->begin_frame(kBlack);
        render_scene(*s.renderer, *project.assets, registry, {{150.0f, 100.0f}, 1.0f, 0.0f, {300.0f, 200.0f}}, 1.0f);
        const Image image = s.shot(align == TextAlign::Right ? "align_right" : "");
        int first = image.width, last = -1;
        for (int y = 0; y < image.height; ++y) {
            for (int x = 0; x < image.width; ++x) {
                if (pixel(image, x, y).r < 128) continue;
                first = std::min(first, x);
                last = std::max(last, x);
            }
        }
        return std::pair{first, last};
    };
    const auto right = ink(TextAlign::Right), center = ink(TextAlign::Center);
    CHECK(right.second < 250);
    CHECK(right.second > 240);
    CHECK(std::abs(center.first + center.second - 299) <= 2);
    CHECK(ink(TextAlign::Start) == ink(TextAlign::Left));

    ComponentRegistry components;
    register_render_components(components);
    const ComponentInfo& info = *components.find("Text");
    text.align = TextAlign::Start;
    CHECK(components.save(registry, e, info).at("align") == "start");
    REQUIRE(components.apply(registry, e, info, {{"align", "center"}}).ok());
    CHECK(text.align == TextAlign::Center);
    CHECK(components.save(registry, e, info).at("align") == "center");
    CHECK_FALSE(components.apply(registry, e, info, {{"align", "middle"}}).ok());
}

TEST_CASE("unicode: lines in Chinese and Japanese break between the letters") {
    Screen s;
    const Fonts fonts(s, kHan, {});
    const std::string text = "我们在这里写中文。没有空格";
    const float letter = fonts.layout("我").size.x;
    const TextLayout wrapped = fonts.layout(text, letter * 4.5f);
    CHECK(wrapped.glyphs.size() == 13);
    CHECK(wrapped.lines == 4);
    CHECK(wrapped.size.x <= letter * 4.5f);
    // A full stop does not start a line: the letter before it comes along.
    const TextLayout stop = fonts.layout(text, letter * 8.5f);
    REQUIRE(stop.glyphs.size() == 13);
    CHECK(stop.glyphs[6].pen.y < stop.glyphs[7].pen.y);
    CHECK(stop.glyphs[7].pen.y == stop.glyphs[8].pen.y);
}

TEST_CASE("unicode: what belongs together stays together") {
    Screen s;
    const Fonts fonts(s);
    struct Case {
        std::string text;
        int letters;
    };
    for (const Case& c : {Case{"x\u0301y\u0323\u0302", 2}, Case{"👨‍👩‍👧👍🏽🇧🇩😀", 4},
                          Case{"ক্ষস্ত্রকি", 3}, Case{"क्षहिन्दी", 3}, Case{"שָׁלו", 3}}) {
        CAPTURE(c.text);
        const TextLayout one = fonts.layout(c.text), narrow = fonts.layout(c.text, 0.5f);
        CHECK(one.lines == 1);
        CHECK(narrow.lines == c.letters);
        CHECK(sources(one) == sources(narrow));
        CHECK(one.glyphs.size() == narrow.glyphs.size());
    }
    // An accent on a space is drawn as well.
    CHECK(fonts.layout("a \u0301b").glyphs.size() == 4);
    // Lam and alef share a shape, so no line ends between them.
    CHECK(fonts.layout("لالا", 0.5f).lines == 2);
}

TEST_CASE("unicode: wrapping at every width loses nothing and keeps to the width") {
    Screen s;
    const Fonts fonts(s);
    const std::string mixed =
        std::string("Hello, ") + kArabicText + " (123) " + kBengaliText + " x\u0301 👍🏽 " + kHanText;
    for (const std::string& text : {std::string(kBengaliText), std::string(kArabicText), std::string(kHebrewText),
                                    std::string(kHindiText), std::string(kHanText), mixed}) {
        CAPTURE(text);
        const TextLayout whole = fonts.layout(text);
        const std::set<std::uint32_t> all = sources(whole);
        for (float width = 1.0f; width < whole.size.x + 40.0f; width += 7.0f) {
            CAPTURE(width);
            const TextLayout l = fonts.layout(text, width);
            REQUIRE(sources(l) == all);
            REQUIRE(l.glyphs.size() == whole.glyphs.size());
            if (width > 80.0f) REQUIRE(l.size.x <= width + 1.0f);
            if (width > whole.size.x) REQUIRE(l.lines == 1);
            for (const PlacedGlyph& g : l.glyphs) {
                REQUIRE(g.pen.x > -20.0f);
                REQUIRE(g.pen.x <= l.size.x + 20.0f);
            }
        }
    }
}

TEST_CASE("unicode: composed and decomposed letters look the same") {
    Screen s(200, 60);
    const Fonts fonts(s);
    for (const auto& [composed, decomposed] :
         {std::pair{"café ÅñÇü", "cafe\u0301 A\u030An\u0303C\u0327u\u0308"}, std::pair{"কো", "ক\u09C7\u09BE"}}) {
        CHECK(std::string(composed) != decomposed);
        CHECK(indices(fonts.layout(composed)) == indices(fonts.layout(decomposed)));
        CHECK(draw(s, *fonts.main, composed, 20.0f).rgba == draw(s, *fonts.main, decomposed, 20.0f).rgba);
    }
}

TEST_CASE("unicode: fallback fonts are tried in order, for whole letters") {
    Screen s;
    const Fonts fonts(s, "ProggyClean.ttf", {kHebrew, kSans, kBengali});
    const auto font_of = [&](std::string_view text) {
        std::vector<int> out;
        for (const PlacedGlyph& g : fonts.layout(text).glyphs)
            out.push_back(g.font);
        return out;
    };
    CHECK(font_of("a") == std::vector{0});
    CHECK(font_of("aאΩক") == std::vector{0, 1, 2, 3});
    CHECK(font_of("x\u0301") == std::vector{2, 2});  // the first font has x but not the accent
    CHECK(font_of("é") == std::vector{0});
    CHECK(font_of("e\u0301") == std::vector{0});  // it has the ready-made letter

    // A line with a taller fallback font gets more room; others keep theirs.
    const float plain = fonts.layout("a\na").size.y;
    CHECK(fonts.layout("a\nক").size.y > plain);
    CHECK(fonts.layout("a\nক\na").size.y > fonts.layout("a\na\na").size.y);

    // In no font: one sign for each letter, not one for each code.
    CHECK(fonts.layout("👨‍👩‍👧").glyphs.size() == 1);
    CHECK(fonts.layout("a☃b").glyphs.size() == 3);
}

TEST_CASE("unicode: wrong UTF-8 shows a sign and harms nothing") {
    Screen s;
    const Fonts fonts(s);
    const auto sign = indices(fonts.layout("\uFFFD"));
    REQUIRE(sign.size() == 1);
    for (const std::string& bad :
         {std::string("a\xFF") + "b", std::string("a\xC3") + "b", std::string("a\x80") + "b",
          std::string("a\xC0\x80") + "b", std::string("a\xED\xA0\x80") + "b", std::string("a\xF5\x80\x80\x80") + "b"}) {
        const auto found = indices(fonts.layout(bad));
        REQUIRE(found.size() >= 3);
        CHECK(found.front() == indices(fonts.layout("a"))[0]);
        CHECK(found.back() == indices(fonts.layout("b"))[0]);
        CHECK(std::count(found.begin(), found.end(), sign[0]) == static_cast<int>(found.size()) - 2);
    }
    CHECK(indices(fonts.layout("a\xE0\xA6")).size() >= 2);  // ends in the middle of a letter
}

TEST_CASE("unicode: grapheme_ends finds the visible characters, and the layout splits text the same way") {
    using Ends = std::vector<std::size_t>;
    CHECK(grapheme_ends("").empty());
    CHECK(grapheme_ends("abc") == Ends{1, 2, 3});
    CHECK(grapheme_ends("e\u0301x") == Ends{3, 4});
    CHECK(grapheme_ends("কি") == Ends{6});
    CHECK(grapheme_ends("ক্ষ") == Ends{9});
    CHECK(grapheme_ends("বাংলা") == Ends{9, 15});
    CHECK(grapheme_ends("سلام") == Ends{2, 4, 6, 8});
    CHECK(grapheme_ends("👨‍👩‍👧👍🏽🇧🇩") == Ends{18, 26, 34});
    CHECK(grapheme_ends("a\r\nb") == Ends{1, 3, 4});
    CHECK(grapheme_ends("a\xFF\xC3") == Ends{1, 2, 3});
    CHECK(grapheme_ends("\xF0\x9F\x98") == Ends{1, 2, 3});
    CHECK(grapheme_ends(std::string_view("a\0b", 3)) == Ends{1, 2, 3});

    // In a font without any of the letters there is one sign for each visible character.
    Screen s;
    const Fonts none(s, "ProggyClean.ttf", {});
    for (const std::string text :
         {"কি", "ক্ষস্ত্র", "বাংলা", "سلام", "👨‍👩‍👧👍🏽🇧🇩", "हिन्दी", "\xE0\xA6", "\xED\xA0\x80"}) {
        CAPTURE(text);
        const TextLayout l = none.layout(text);
        const auto ends = grapheme_ends(text);
        REQUIRE(l.glyphs.size() == ends.size());
        for (std::size_t i = 1; i < ends.size(); ++i)
            CHECK(sources(l).count(static_cast<std::uint32_t>(ends[i - 1])) == 1);
    }
}

TEST_CASE("unicode: Latin text has the widths that SDL_ttf gives") {
    Screen s;
    for (const char* file : {"ProggyClean.ttf", kSans}) {
        const Fonts fonts(s, file, {kBengali});
        for (const float size : {8.0f, 13.0f, 16.0f, 21.5f, 32.0f, 100.0f}) {
            TTF_Font* ttf = fonts.file().face(size)->hinted.get();
            for (char c = '!'; c < 127; ++c) {
                int advance = 0;
                REQUIRE(TTF_GetGlyphMetrics(ttf, static_cast<Uint32>(c), nullptr, nullptr, nullptr, nullptr, &advance));
                CHECK(fonts.layout(std::string(1, c), 0.0f, TextDirection::Auto, size).size.x ==
                      static_cast<float>(advance));
            }
            // No ligatures, and every letter on a whole pixel.
            const TextLayout l = fonts.layout("office fi fl AV To", 0.0f, TextDirection::Auto, size);
            CHECK(l.glyphs.size() == 14);
            for (const PlacedGlyph& g : l.glyphs)
                CHECK(g.pen.x == std::round(g.pen.x));
        }
    }
}

TEST_CASE("unicode: glyphs lie where they belong") {
    // The place of glyphs that have no character of their own is worked out from their outline. Compare with letters
    // for which SDL_ttf knows it: the picture must fill exactly that box.
    Screen s;
    for (const char* file : {kSans, kBengali, kArabic, kHan}) {
        const Fonts fonts(s, file, {});
        FontFile& font = fonts.file();
        for (const float size : {11.0f, 16.0f, 24.5f, 60.0f}) {
            std::unique_ptr<TTF_Font, FontFace::Close> ttf(TTF_CopyFont(font.face(size)->hinted.get()));
            REQUIRE(ttf);
            TTF_SetFontHinting(ttf.get(), TTF_HINTING_NONE);
            for (std::uint32_t glyph = 1; glyph < 60; ++glyph) {
                CAPTURE(file);
                CAPTURE(glyph);
                const FontFile::Picture made = font.outline_picture(ttf.get(), size, glyph);
                const std::uint32_t character = font.character_of(glyph);
                if (!made.surface || character == 0) continue;
                int x = 0, y = 0, right = 0, low = 0;
                REQUIRE(TTF_GetGlyphMetrics(ttf.get(), character, &x, &right, &low, &y, nullptr));
                CHECK(made.offset == Vec2{static_cast<float>(x), static_cast<float>(-y)});
                CHECK(made.surface->w == right - x);
                CHECK(made.surface->h == y - low);
            }
        }
    }
}

TEST_CASE("unicode: small joined glyphs move by a quarter of a pixel and keep their weight") {
    Screen s;
    const Fonts fonts(s, kBengali, {});
    FontFace& face = *fonts.file().face(14.0f);
    const std::uint32_t ka = fonts.layout("ক").glyphs[0].index;
    // Sum of the ink, and its middle.
    const auto ink = [&](int shift) {
        const FontFile::Picture p = fonts.file().picture(face, ka, false, shift);
        REQUIRE(p.surface);
        double sum = 0.0, middle = 0.0;
        for (int y = 0; y < p.surface->h; ++y) {
            for (int x = 0; x < p.surface->w; ++x) {
                Uint8 a = 0;
                REQUIRE(SDL_ReadSurfacePixel(p.surface.get(), x, y, nullptr, nullptr, nullptr, &a));
                sum += a;
                middle += a * (x + 0.5 + static_cast<double>(p.offset.x));
            }
        }
        return std::pair{sum, middle / sum};
    };
    const auto [weight, middle] = ink(0);
    for (int shift = 1; shift < FontFace::kFine; ++shift) {
        CHECK(ink(shift).first == doctest::Approx(weight).epsilon(0.01));
        CHECK(ink(shift).second - middle == doctest::Approx(shift * 0.25).epsilon(0.04));
    }
}

TEST_CASE("unicode: pictures of real sentences") {
    Screen s(700, 330);
    const Fonts fonts(s);
    const Image bengali = draw(s, *fonts.main, kBengaliText, 32.0f, 680.0f, TextDirection::Auto, "unicode_bengali");
    CHECK(count_pixels(bengali, kBlack) < 700 * 330 - 5000);
    draw(s, *fonts.main, kArabicText, 32.0f, 680.0f, TextDirection::Auto, "unicode_arabic");
    draw(s, *fonts.main,
         std::string("Score: ১২৩ points, স্ত্রী ক্ষমা\nHello שלום 123 (עולם) مرحبا ٤٥٦ end\n") + kHindiText + "\n" +
             kHanText + "\ncafe\u0301 Ωμέγα Привет 👍🏽 👨‍👩‍👧 😀",
         28.0f, 680.0f, TextDirection::Auto, "unicode_mixed");
    draw(s, *fonts.main,
         "আমার সোনার বাংলা, আমি তোমায় ভালোবাসি। (১৬)\nيولد جميع الناس أحرارا متساوين في الكرامة\nसभी मनुष्यों को गौरव और "
         "अधिकारों",
         16.0f, 0.0f, TextDirection::Auto, "unicode_small");
}

TEST_CASE("unicode: very long text") {
    Screen s;
    const Fonts fonts(s);
    std::string text;
    while (text.size() < 1'000'000)
        text += std::string(kBengaliText) + " Hello " + kArabicText + " ";
    const auto start = std::chrono::steady_clock::now();
    const TextLayout l = fonts.layout(text, 500.0f);
    const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - start;
    MESSAGE("1 MB in one paragraph: ", seconds.count(), " s, ", l.glyphs.size(), " glyphs, ", l.lines, " lines");
    CHECK(l.lines > 1000);
    CHECK(l.glyphs.size() > 300'000);
    CHECK(seconds.count() < 60.0);  // not quadratic
    CHECK(fonts.layout(std::string(300'000, 'a'), 100.0f).glyphs.size() == 300'000);
    CHECK(fonts.layout(std::string(300'000, ' '), 100.0f).glyphs.empty());
}

TEST_CASE("unicode: random bytes and characters") {
    Screen s;
    const Fonts fonts(s);
    std::mt19937 random(20);
    const std::vector<std::uint32_t> special = {
        '\n',   ' ',    '\t',   '\r',   0x200D,  0x200C, 0x200F, 0x202A, 0x202B,  0x202C,  0x202D,
        0x202E, 0x2066, 0x2067, 0x2068, 0x2069,  0x2028, 0x2029, 0x0301, 0x0323,  0x09CD,  0x09BF,
        0x09B0, 0x0995, 0x0628, 0x0644, 0x0627,  0x05D0, 0x094D, 0x0930, 0x1F468, 0x1F3FD, 0x1F1E7,
        0xFE0F, 0x4E00, 0xAD,   0xFEFF, 0xE0020, 0x1C,   0x85,   0x1100, 0x1161,  0xAC01,  0x10FFFF};
    const int rounds = std::getenv("MAZE_TEST_LONG") ? 200'000 : 3'000;
    for (int round = 0; round < rounds; ++round) {
        std::string text;
        const std::size_t length = random() % 40;
        for (std::size_t i = 0; i < length; ++i) {
            const std::uint32_t kind = random() % 8;
            if (kind == 0) {
                text += static_cast<char>(random() % 256);
                continue;
            }
            std::uint32_t c = kind < 5    ? special[random() % special.size()]
                              : kind == 5 ? 0x0900 + random() % 0x200
                              : kind == 6 ? 0x0590 + random() % 0x170
                                          : random() % 0x110000;
            if (c >= 0xD800 && c < 0xE000) c = 'x';
            char bytes[5] = {};
            const char* end = SDL_UCS4ToUTF8(c, bytes);
            text.append(static_cast<const char*>(bytes), end);
        }
        const float wrap = random() % 3 == 0 ? 0.0f : static_cast<float>(random() % 300);
        const auto direction = static_cast<TextDirection>(random() % 3);
        const auto align = static_cast<TextAlign>(random() % 4);
        const TextLayout l = *fonts.file().layout(text, static_cast<float>(1 + random() % 40), wrap, direction, align);
        REQUIRE(std::isfinite(l.size.x));
        REQUIRE(l.size.x >= 0.0f);
        REQUIRE(l.lines <= static_cast<int>(text.size()) + 1);
        for (const PlacedGlyph& g : l.glyphs) {
            REQUIRE(std::isfinite(g.pen.x));
            REQUIRE(g.source < text.size());
            REQUIRE(g.font < 7);
        }
        if (round % 50 == 0) draw(s, *fonts.main, text, 20.0f, wrap, direction);
    }
}

TEST_CASE("unicode: a scene with thousands of texts lays each out only once") {
    Screen s(640, 360);
    Project project("many_texts", *s.renderer);
    std::filesystem::create_directories(project.root / "fonts");
    for (const char* file : {kSans, kBengali, kArabic})
        std::filesystem::copy_file(std::string(MAZE_TEST_DATA_DIR) + "/" + file, project.root / "fonts" / file);
    project.add("fonts/main", "font", std::string("fonts/") + kSans, {{"fallbacks", {"fonts/bn", "fonts/ar"}}});
    project.add("fonts/bn", "font", std::string("fonts/") + kBengali);
    project.add("fonts/ar", "font", std::string("fonts/") + kArabic);
    project.open();
    Registry registry;
    for (int i = 0; i < 3000; ++i) {
        const Entity e = spawn(registry, {static_cast<float>(i % 60) * 10.0f, static_cast<float>(i / 60) * 7.0f});
        Text& text = registry.add<Text>(e);
        text.font = AssetId("fonts/main");
        text.text = std::to_string(i) + (i % 3 == 0 ? " বাংলাদেশ" : i % 3 == 1 ? " مرحبا" : " Hello");
        text.size = 10.0f;
    }
    const CameraView view{{320.0f, 180.0f}, 1.0f, 0.0f, {640.0f, 360.0f}};
    const auto handle = project.assets->load<Font>(AssetId("fonts/main"));
    project.assets->wait_all();
    REQUIRE(handle);
    const auto& file = dynamic_cast<const FontFile&>(*handle);
    CHECK_FALSE(file.fallbacks_loading());
    const auto frame = [&] {
        const auto start = std::chrono::steady_clock::now();
        s->begin_frame(kBlack);
        render_scene(*s.renderer, *project.assets, registry, view, 1.0f);
        s->flush();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    };
    const double first = frame();
    CHECK(file.fonts().size() == 3);
    CHECK(file.cached_layouts() == 3000);
    CHECK(s->stats().sprites > 3000 * 5);
    CHECK(s->stats().draw_calls <= 3);
    double later = 1e9;
    for (int i = 0; i < 10; ++i)
        later = std::min(later, frame());
    CHECK(file.cached_layouts() == 3000);

    const auto time = [&](auto&& work) {
        const auto from = std::chrono::steady_clock::now();
        work();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    };
    std::vector<std::string> texts;
    registry.view<Text>().each([&](Entity, const Text& t) { texts.push_back(t.text); });
    FontFile& font = *file.fonts()[0];
    const double cached = time([&] {
        for (const std::string& t : texts)
            font.layout(t, 10.0f, 0.0f);
    });
    const double fresh = time([&] {
        for (const std::string& t : texts)
            lay_out_text(font.fonts(), t, 10.0f, 0.0f, TextDirection::Auto);
    });
    MESSAGE("3000 texts: first frame ", first, " ms, later ", later, " ms; layouts ", fresh, " ms, from the cache ",
            cached, " ms");
    CHECK(cached * 5.0 < fresh);

    // Text that changes in every frame does not fill the memory.
    for (int i = 0; i < 20'000; ++i)
        font.layout("n " + std::to_string(i), 10.0f, 0.0f);
    CHECK(font.cached_layouts() <= 4096);
}

TEST_CASE("unicode: fallbacks and direction from files") {
    Screen s(200, 80);
    Project project("fallbacks", *s.renderer);
    for (const char* file : {kSans, kHebrew})
        std::filesystem::copy_file(std::string(MAZE_TEST_DATA_DIR) + "/" + file, project.root / file);
    project.add("main", "font", kSans, {{"fallbacks", {"hebrew"}}});
    project.add("hebrew", "font", kHebrew);
    project.add("no_list", "font", kSans, {{"fallbacks", "hebrew"}});
    project.add("no_option", "font", kSans, {{"fallback", {"hebrew"}}});
    project.add("no_asset", "font", kSans, {{"fallbacks", {"nothing"}}});
    project.add("itself", "font", kSans, {{"fallbacks", {"itself"}}});
    project.add("circle_a", "font", kSans, {{"fallbacks", {"hebrew", "circle_b"}}});
    project.add("circle_b", "font", kSans, {{"fallbacks", {"circle_a"}}});
    project.open();
    for (const char* id : {"no_list", "no_option", "no_asset", "itself", "circle_a"}) {
        CAPTURE(id);
        const auto slot = project.assets->preload(AssetId(id));
        project.assets->wait_all();
        CHECK(slot->state == AssetState::Failed);
        CHECK(slot->error.find("fallback") != std::string::npos);
    }
    Registry registry;
    const Entity e = spawn(registry, {100.0f, 20.0f});
    Text& text = registry.add<Text>(e);
    text.font = AssetId("main");
    text.text = "שלום!";
    text.size = 24.0f;
    const CameraView view{{100.0f, 40.0f}, 1.0f, 0.0f, {200.0f, 80.0f}};
    const auto shot = [&] {
        s->begin_frame(kBlack);
        render_scene(*s.renderer, *project.assets, registry, view, 1.0f);
        return s.shot();
    };
    shot();
    project.assets->wait_all();
    const Image right = shot();
    CHECK(count_pixels(right, kBlack) < 200 * 80);
    text.direction = TextDirection::Rtl;
    CHECK(shot().rgba == right.rgba);  // what auto finds, too
    text.direction = TextDirection::Ltr;
    CHECK(shot().rgba != right.rgba);  // the exclamation mark goes to the other end

    ComponentRegistry components;
    register_render_components(components);
    const ComponentInfo& info = *components.find("Text");
    CHECK(components.save(registry, e, info).at("direction") == "ltr");
    REQUIRE(components.apply(registry, e, info, {{"direction", "rtl"}}).ok());
    CHECK(registry.get<Text>(e).direction == TextDirection::Rtl);
    CHECK_FALSE(components.apply(registry, e, info, {{"direction", "up"}}).ok());
    CHECK(Text{}.direction == TextDirection::Auto);

    // Reloading a fallback changes what is drawn, without old layouts.
    project.assets->reload(AssetId("hebrew"));
    project.assets->wait_all();
    text.direction = TextDirection::Rtl;
    CHECK(shot().rgba == right.rgba);
}

TEST_CASE("which texts the font inside the program can show") {
    Screen s;
    const auto font = s->create_font(default_font_file());
    REQUIRE(font.ok());
    const auto& file = dynamic_cast<const FontFile&>(*font.value());
    const auto text = [](std::uint32_t c) {
        std::string out;
        if (c < 0x80) return std::string(1, static_cast<char>(c));
        if (c >= 0x800) out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(c >= 0x800 ? 0x80 | ((c >> 6) & 0x3F) : 0xC0 | (c >> 6));
        return out + static_cast<char>(0x80 | (c & 0x3F));
    };
    int wrong = 0;
    for (std::uint32_t c = 0x20; c < 0xD800; ++c)
        wrong += file.has(c) != default_font_has(text(c)) ? 1 : 0;
    CHECK(wrong == 0);
    CHECK(default_font_has(""));
    CHECK(default_font_has("Kadamati Rally \xE2\x80\x93 1971"));
    CHECK_FALSE(default_font_has("Kadamati \xE0\xA6\x95"));
    CHECK_FALSE(default_font_has("not UTF-8: \xFF"));
}

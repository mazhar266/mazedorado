// The fonts of the panels.
#include <imgui.h>

#include "test_support.hpp"
#include "ui/fonts/font_files.hpp"
#include "ui/fonts/noto_fonts.hpp"

using namespace maze;
using namespace maze::editor;

TEST_CASE("the fonts in the program have the letters they are for") {
    ImGui::CreateContext();
    ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
    ImFont* font = atlas.AddFontDefaultVector();
    ImFontConfig config;
    config.MergeMode = true;
    for (const CompressedFont& part : noto_fonts())
        CHECK(atlas.AddFontFromMemoryCompressedTTF(part.data, part.size, 0.0f, &config) == font);
    // Latin, Greek, Cyrillic, Vietnamese, Hebrew, Arabic, Hindi, Bengali
    for (const int letter : {0x41, 0xE9, 0x159, 0x3A9, 0x416, 0x1EC7, 0x5D0, 0x639, 0x915, 0x995, 0x9BE, 0x9CD})
        CHECK_MESSAGE(font->IsGlyphInFont(static_cast<ImWchar>(letter)), letter);
    ImGui::DestroyContext();
}

TEST_CASE("files that are not fonts are refused") {
    TempDir dir("fonts");
    const auto usable = [&](const std::filesystem::path& file) { return usable_font(read_bytes(file).value()); };
    CHECK_FALSE(usable(dir.write("empty.ttf", "")));
    CHECK_FALSE(usable(dir.write("text.ttf", "this is not a font, only a text file with its ending")));
    CHECK_FALSE(usable(dir.write("short.TTC", std::string("ttcf\0\1\0\0\0\0\0\1\0\0\0\x10", 16))));
    dir.write("notes.txt", "");
    CHECK(fonts_in(dir.path()).size() == 3);
    CHECK(fonts_in(dir.path() / "missing").empty());
}

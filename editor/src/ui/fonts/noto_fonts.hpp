#pragma once
// Fonts inside the program, for scripts that Dear ImGui's own font does not have.
#include <cstdint>
#include <span>

namespace maze::editor {

struct CompressedFont {
    const char* name;
    const std::uint32_t* data;  // for ImFontAtlas::AddFontFromMemoryCompressedTTF
    int size;
    float line_height;  // see font_line_height()
};

std::span<const CompressedFont> noto_fonts();

}  // namespace maze::editor

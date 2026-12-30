#include "maze/render2d/default_font.hpp"
#include "utf8.hpp"

namespace maze {

// The characters of the command in default_font.cpp, without 2212, which that font does not have. A test compares them
// with the font.
bool default_font_has(std::string_view text) {
    constexpr struct {
        std::uint32_t first, last;
    } kRanges[] = {{0x20, 0x7E},     {0xA0, 0x17F},    {0x218, 0x21B},   {0x1E9E, 0x1E9E}, {0x2010, 0x2015},
                   {0x2018, 0x201E}, {0x2020, 0x2022}, {0x2026, 0x2026}, {0x2030, 0x2030}, {0x2032, 0x2033},
                   {0x2039, 0x203A}, {0x20AC, 0x20AC}, {0x2122, 0x2122}};
    for (std::size_t i = 0; i < text.size();) {
        const Decoded c = decode_utf8(text, i);
        bool known = false;
        for (const auto& range : kRanges)
            known = known || (c.code >= range.first && c.code <= range.last);
        if (!known) return false;
        i += c.length;
    }
    return true;
}

}  // namespace maze

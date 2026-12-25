#include <graphemebreak.h>

#include "maze/render2d/text.hpp"

namespace maze {
namespace {

struct Decoded {
    utf32_t code = 0xFFFD;
    std::size_t length = 1;
};

Decoded decode(std::string_view text, std::size_t i) {
    const auto byte = [&](std::size_t at) { return static_cast<unsigned char>(text[at]); };
    const unsigned char first = byte(i);
    if (first < 0x80) return {first, 1};
    const std::size_t extra = (first >> 5) == 6 ? 1 : (first >> 4) == 14 ? 2 : (first >> 3) == 30 ? 3 : 0;
    if (extra == 0 || i + extra >= text.size()) return {};
    utf32_t code = first & (0x3Fu >> extra);
    for (std::size_t k = 1; k <= extra; ++k) {
        if ((byte(i + k) & 0xC0) != 0x80) return {};
        code = (code << 6) | (byte(i + k) & 0x3Fu);
    }
    constexpr utf32_t kSmallest[] = {0, 0x80, 0x800, 0x10000};
    if (code < kSmallest[extra] || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) return {};
    return {code, extra + 1};
}

}  // namespace

std::vector<std::size_t> grapheme_ends(std::string_view text) {
    std::vector<utf32_t> codes;
    std::vector<std::size_t> ends;
    codes.reserve(text.size());
    ends.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const Decoded c = decode(text, i);
        i += c.length;
        codes.push_back(c.code);
        ends.push_back(i);
    }
    if (codes.empty()) return ends;

    std::vector<char> breaks(codes.size());
    set_graphemebreaks_utf32(codes.data(), codes.size(), "", breaks.data());
    breaks.back() = GRAPHEMEBREAK_BREAK;
    std::size_t count = 0;
    for (std::size_t i = 0; i < ends.size(); ++i) {
        if (breaks[i] == GRAPHEMEBREAK_BREAK) ends[count++] = ends[i];
    }
    ends.resize(count);
    return ends;
}

}  // namespace maze

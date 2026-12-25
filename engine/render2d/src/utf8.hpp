#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace maze {

struct Decoded {
    std::uint32_t code = 0xFFFD;
    std::size_t length = 1;  // in bytes
};

// The character at byte i. Each byte that is not part of valid UTF-8 is a U+FFFD.
inline Decoded decode_utf8(std::string_view text, std::size_t i) {
    const auto byte = [&](std::size_t at) { return static_cast<unsigned char>(text[at]); };
    const unsigned char first = byte(i);
    if (first < 0x80) return {first, 1};
    const std::size_t extra = (first >> 5) == 6 ? 1 : (first >> 4) == 14 ? 2 : (first >> 3) == 30 ? 3 : 0;
    if (extra == 0 || i + extra >= text.size()) return {};
    std::uint32_t code = first & (0x3Fu >> extra);
    for (std::size_t k = 1; k <= extra; ++k) {
        if ((byte(i + k) & 0xC0) != 0x80) return {};
        code = (code << 6) | (byte(i + k) & 0x3Fu);
    }
    constexpr std::uint32_t kSmallest[] = {0, 0x80, 0x800, 0x10000};
    if (code < kSmallest[extra] || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) return {};
    return {code, extra + 1};
}

}  // namespace maze

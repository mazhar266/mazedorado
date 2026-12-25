#include <graphemebreak.h>
#include <linebreak.h>

#include "maze/render2d/text.hpp"
#include "utf8.hpp"

namespace maze {

std::vector<std::size_t> grapheme_ends(std::string_view text) {
    // Once for all threads. The layout of text starts here as well.
    [[maybe_unused]] static const bool ready = (init_linebreak(), init_graphemebreak(), true);
    std::vector<utf32_t> codes;
    std::vector<std::size_t> ends;
    codes.reserve(text.size());
    ends.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const Decoded c = decode_utf8(text, i);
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

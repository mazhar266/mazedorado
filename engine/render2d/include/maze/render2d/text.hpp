#pragma once
// Unicode text without fonts.
#include <cstddef>
#include <string_view>
#include <vector>

namespace maze {

// Where each visible character of UTF-8 text ends, as byte offsets; the last one is text.size(). A visible
// character is a grapheme cluster: a letter with its accents and vowel signs, a conjunct, a joined emoji.
// Each invalid byte counts like U+FFFD.
std::vector<std::size_t> grapheme_ends(std::string_view text);

}  // namespace maze

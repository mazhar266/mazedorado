#include "ui/fonts/font_files.hpp"

#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include "maze/core/path.hpp"

namespace fs = std::filesystem;

namespace maze::editor {

namespace {

// Numbers in font files have the high byte first. Bytes behind the end count as 0.
std::size_t number(std::span<const std::byte> data, std::size_t at, int bytes) {
    std::size_t value = 0;
    for (int i = 0; i < bytes; ++i) {
        const std::size_t index = at + static_cast<std::size_t>(i);
        value = value << 8 | (index < data.size() ? std::to_integer<std::size_t>(data[index]) : 0);
    }
    return value;
}

std::size_t tag(std::string_view text) {
    std::size_t value = 0;
    for (const char c : text)
        value = value << 8 | static_cast<unsigned char>(c);
    return value;
}

// No more than fit into the data, whatever the file says.
std::size_t table_count(std::span<const std::byte> data, std::size_t start) {
    return std::min(number(data, start + 4, 2), data.size() / 16);
}

// Of a font, or of the first font in a collection.
std::size_t tables_start(std::span<const std::byte> data) {
    return number(data, 0, 4) == tag("ttcf") ? number(data, 12, 4) : 0;
}

std::optional<std::size_t> find_table(std::span<const std::byte> data, std::string_view name) {
    const std::size_t start = tables_start(data);
    for (std::size_t i = 0; i < table_count(data, start); ++i) {
        const std::size_t entry = start + 12 + i * 16;
        if (number(data, entry, 4) == tag(name)) return number(data, entry + 8, 4);
    }
    return std::nullopt;
}

}  // namespace

std::vector<fs::path> system_fonts() {
#if defined(_WIN32)
    const char* windows = SDL_getenv("WINDIR");
    const fs::path root = path_from_utf8(windows ? windows : "C:/Windows") / "Fonts";
    const char* const names[] = {"msyh.ttc", "YuGothM.ttc", "malgun.ttf"};
#elif defined(__APPLE__)
    const fs::path root = "/System/Library/Fonts";
    const char* const names[] = {"Hiragino Sans GB.ttc", "AppleSDGothicNeo.ttc", "Supplemental/Arial Unicode.ttf"};
#else
    const fs::path root = "/usr/share/fonts";
    const char* const names[] = {"opentype/noto/NotoSansCJK-Regular.ttc",   "noto-cjk/NotoSansCJK-Regular.ttc",
                                 "google-noto-cjk/NotoSansCJK-Regular.ttc", "truetype/wqy/wqy-microhei.ttc",
                                 "wenquanyi/wqy-microhei/wqy-microhei.ttc", "truetype/droid/DroidSansFallbackFull.ttf",
                                 "truetype/nanum/NanumGothic.ttf"};
#endif
    std::vector<fs::path> found;
    std::error_code error;
    for (const char* name : names)
        if (fs::is_regular_file(root / name, error)) found.push_back(root / name);
    return found;
}

std::vector<fs::path> fonts_in(const fs::path& folder) {
    std::vector<fs::path> found;
    std::error_code error;
    if (folder.empty()) return found;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        std::string extension = path_to_utf8(it->path().extension());
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
        if (extension == ".ttf" || extension == ".otf" || extension == ".ttc") found.push_back(it->path());
    }
    std::sort(found.begin(), found.end());
    return found;
}

bool usable_font(std::span<const std::byte> data) {
    const std::size_t start = tables_start(data);
    const std::size_t version = number(data, start, 4);
    if (version != 0x00010000 && version != tag("true") && version != tag("OTTO")) return false;
    for (std::size_t i = 0; i < table_count(data, start); ++i) {
        const std::size_t entry = start + 12 + i * 16;
        if (number(data, entry + 8, 4) + number(data, entry + 12, 4) > data.size()) return false;  // cut off
    }
    for (const char* name : {"cmap", "head", "hhea", "hmtx"})
        if (!find_table(data, name)) return false;
    return find_table(data, "glyf") || find_table(data, "CFF ");
}

float font_line_height(std::span<const std::byte> data) {
    const std::size_t hhea = find_table(data, "hhea").value_or(data.size());
    const std::size_t head = find_table(data, "head").value_or(data.size());
    const auto ascent = static_cast<std::int16_t>(number(data, hhea + 4, 2));
    const auto descent = static_cast<std::int16_t>(number(data, hhea + 6, 2));  // below zero
    const std::size_t em = number(data, head + 18, 2);
    if (em == 0) return 1.0f;
    return std::clamp(static_cast<float>(ascent - descent) / static_cast<float>(em), 0.5f, 3.0f);
}

}  // namespace maze::editor

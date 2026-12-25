#pragma once
// Font files for the panels that are not part of the program. Chinese, Japanese and Korean fonts take many
// megabytes, so the editor uses those of the system.
#include <cstddef>
#include <filesystem>
#include <span>
#include <vector>

namespace maze::editor {

// Fonts with Chinese, Japanese and Korean letters that exist on this computer.
std::vector<std::filesystem::path> system_fonts();
// The .ttf, .otf and .ttc files in a folder, by name. Empty if there is no such folder.
std::vector<std::filesystem::path> fonts_in(const std::filesystem::path& folder);
// True for a TrueType or OpenType font, or a collection, with outlines that Dear ImGui can draw. It stops the
// program for other files.
bool usable_font(std::span<const std::byte> data);
// Line height divided by letter size. Dear ImGui makes the line height of all fonts equal, which leaves small
// letters in fonts with tall lines; multiplying by this makes the letters equal. Only for usable fonts.
float font_line_height(std::span<const std::byte> data);

}  // namespace maze::editor

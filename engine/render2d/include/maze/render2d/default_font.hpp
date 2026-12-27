#pragma once
#include <cstddef>
#include <vector>

namespace maze {

// A small TrueType font inside the program with the Latin letters of European languages, digits and common signs, for
// Renderer2D::create_font. The runtime draws texts without a font with it, but only in 3D projects.
std::vector<std::byte> default_font_file();

}  // namespace maze

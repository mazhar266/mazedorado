#include "maze/core/path.hpp"

#include <exception>

namespace maze {

std::filesystem::path path_from_utf8(std::string_view text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string path_to_utf8(const std::filesystem::path& path) {
    try {
        const std::u8string text = path.u8string();
        return {text.begin(), text.end()};
    } catch (const std::exception&) {
        return "(a path that is not valid Unicode)";  // possible for file names on Windows
    }
}

}  // namespace maze

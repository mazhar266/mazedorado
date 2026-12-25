#pragma once
// Text and file paths. Text is UTF-8 in the whole engine, but path.string() and path(const char*) use the
// language setting of the system on Windows, and fail or give wrong names there. Use these instead.
#include <filesystem>
#include <string>
#include <string_view>

namespace maze {

std::filesystem::path path_from_utf8(std::string_view text);
std::string path_to_utf8(const std::filesystem::path& path);   // never throws; for messages, SDL and JSON

}  // namespace maze

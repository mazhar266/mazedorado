#pragma once
// File access. Safe to use from any thread.
#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "maze/core/result.hpp"

namespace maze {

using Bytes = std::vector<std::byte>;

Result<std::string> read_text(const std::filesystem::path& path);
Result<Bytes> read_bytes(const std::filesystem::path& path);
// Writes to a temporary file in the same folder, then renames it, so a crash cannot leave half a file.
// Creates missing folders.
Result<void> write_text(const std::filesystem::path& path, std::string_view text);
Result<void> write_bytes(const std::filesystem::path& path, std::span<const std::byte> data);

// root / relative, or an error if the result (after following links) would be outside root.
Result<std::filesystem::path> join_inside(const std::filesystem::path& root, std::string_view relative);

std::filesystem::path executable_dir();
// Folder for a game's own data, created if missing. MAZE_PREF_DIR replaces the system location in tests.
Result<std::filesystem::path> preference_dir(std::string_view organization, std::string_view app);

}  // namespace maze

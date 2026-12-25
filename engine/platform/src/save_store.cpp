#include "maze/platform/save_store.hpp"

#include <algorithm>
#include <format>

#include "maze/platform/files.hpp"

namespace maze {
namespace {

// Windows opens a device instead of a file for these names, whatever the extension is. Refused on every system,
// so that a game does not work on one and fail on another.
bool is_device_name(std::string_view slot) {
    std::string name(slot);
    for (char& c : name)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    if (name == "CON" || name == "PRN" || name == "AUX" || name == "NUL") return true;
    return name.size() == 4 && (name.starts_with("COM") || name.starts_with("LPT")) && name[3] >= '1' && name[3] <= '9';
}

Error bad_slot(std::string_view slot) {
    return Error{std::format("\"{}\" is not a valid slot name (1 to 64 characters from A-Z a-z 0-9 _ -, and "
                             "not a Windows device name such as CON)",
                             slot)};
}

std::string file_name(std::string_view slot) { return std::string(slot) + ".json"; }

}  // namespace

SaveStore::SaveStore(std::filesystem::path dir) : dir_(std::move(dir)) {}

bool SaveStore::is_valid_slot(std::string_view slot) {
    return !slot.empty() && slot.size() <= 64 && !is_device_name(slot) &&
           std::all_of(slot.begin(), slot.end(), [](char c) {
               return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
                      c == '-';
           });
}

Result<void> SaveStore::write(std::string_view slot, std::string_view text) {
    if (!is_valid_slot(slot)) return bad_slot(slot);
    return write_text(dir_ / file_name(slot), text);
}

Result<std::optional<std::string>> SaveStore::read(std::string_view slot) const {
    if (!is_valid_slot(slot)) return bad_slot(slot);
    if (!exists(slot)) return std::optional<std::string>();
    Result<std::string> text = read_text(dir_ / file_name(slot));
    if (!text) return Error{text.error()};
    return std::optional<std::string>(std::move(text).value());
}

bool SaveStore::exists(std::string_view slot) const {
    std::error_code error;
    return is_valid_slot(slot) && std::filesystem::is_regular_file(dir_ / file_name(slot), error);
}

Result<void> SaveStore::remove(std::string_view slot) {
    if (!is_valid_slot(slot)) return bad_slot(slot);
    std::error_code error;
    std::filesystem::remove(dir_ / file_name(slot), error);
    if (error) return Error{std::format("cannot delete save \"{}\": {}", slot, error.message())};
    return {};
}

std::vector<std::string> SaveStore::list() const {
    std::vector<std::string> result;
    std::error_code error;
    std::filesystem::directory_iterator it(dir_, error);
    for (; !error && it != std::filesystem::directory_iterator(); it.increment(error)) {
        const std::filesystem::path& path = it->path();
        if (path.extension() != ".json") continue;
        const std::u8string stem = path.stem().u8string();
        std::string slot(stem.begin(), stem.end());
        if (exists(slot)) result.push_back(std::move(slot));
    }
    std::sort(result.begin(), result.end());
    return result;
}

}  // namespace maze

#pragma once
// Save games: named text blobs in one folder. A slot name has 1-64 characters from A-Z a-z 0-9 _ -,
// so it can never leave the folder. Windows device names (CON, NUL, COM1, ...) are refused on every system.
// Each slot is the file <dir>/<slot>.json.
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "maze/core/result.hpp"

namespace maze {

class SaveStore {
public:
    explicit SaveStore(std::filesystem::path dir);  // created on the first write

    static bool is_valid_slot(std::string_view slot);
    Result<void> write(std::string_view slot, std::string_view text);
    Result<std::optional<std::string>> read(std::string_view slot) const;  // empty optional: no such slot
    bool exists(std::string_view slot) const;
    Result<void> remove(std::string_view slot);  // succeeds if there is no such slot
    std::vector<std::string> list() const;  // sorted

private:
    std::filesystem::path dir_;
};

}  // namespace maze

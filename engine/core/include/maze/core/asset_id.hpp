#pragma once
// Stable name of an asset, for example "textures/tank". It is not a path: the asset manifest maps
// IDs to files. Allowed characters: a-z 0-9 _ - . /
// IDs are interned, so copying and comparing are as cheap as for an integer. Thread safe.
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "maze/core/json.hpp"

namespace maze {

class AssetId {
public:
    AssetId() = default;                      // empty: "no asset"
    explicit AssetId(std::string_view text);

    const std::string& str() const;           // valid for the whole run
    bool empty() const { return index_ == 0; }
    std::uint32_t index() const { return index_; }
    bool operator==(const AssetId&) const = default;

    static bool is_valid_text(std::string_view text);

private:
    std::uint32_t index_ = 0;
};

void to_json(Json& j, const AssetId& id);     // a string, "" when empty
void from_json(const Json& j, AssetId& id);   // throws if the text is not a valid ID

}  // namespace maze

template <>
struct std::hash<maze::AssetId> {
    std::size_t operator()(const maze::AssetId& id) const noexcept {
        return std::hash<std::uint32_t>{}(id.index());
    }
};

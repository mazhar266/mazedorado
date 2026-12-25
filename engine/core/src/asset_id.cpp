#include "maze/core/asset_id.hpp"

#include <deque>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>

namespace maze {
namespace {

struct Table {
    std::shared_mutex mutex;
    std::deque<std::string> texts{std::string()};  // a deque never moves its elements
    std::unordered_map<std::string_view, std::uint32_t> indices{{std::string_view(texts.front()), 0}};
};

// Never destroyed, so IDs work in destructors of static objects too.
Table& table() {
    static Table* t = new Table;
    return *t;
}

}  // namespace

AssetId::AssetId(std::string_view text) {
    if (text.empty()) return;
    Table& t = table();
    {
        std::shared_lock lock(t.mutex);
        if (auto it = t.indices.find(text); it != t.indices.end()) {
            index_ = it->second;
            return;
        }
    }
    std::unique_lock lock(t.mutex);
    if (auto it = t.indices.find(text); it != t.indices.end()) {
        index_ = it->second;
        return;
    }
    index_ = static_cast<std::uint32_t>(t.texts.size());
    t.texts.emplace_back(text);
    t.indices.emplace(t.texts.back(), index_);
}

const std::string& AssetId::str() const {
    Table& t = table();
    std::shared_lock lock(t.mutex);
    return t.texts[index_];
}

bool AssetId::is_valid_text(std::string_view text) {
    if (text.empty()) return false;
    for (char c : text) {
        const bool ok =
            (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == '/';
        if (!ok) return false;
    }
    return true;
}

void to_json(Json& j, const AssetId& id) { j = id.str(); }

void from_json(const Json& j, AssetId& id) {
    const auto& text = j.get_ref<const std::string&>();
    if (!text.empty() && !AssetId::is_valid_text(text)) {
        throw Json::other_error::create(501, "\"" + text + "\" is not a valid asset ID (allowed: a-z 0-9 _ - . /)", &j);
    }
    id = AssetId(text);
}

}  // namespace maze

#pragma once
#include <cstdint>
#include <functional>

namespace maze {

// Handle of an entity. The generation makes handles of destroyed entities invalid, also when the index is reused.
struct Entity {
    std::uint32_t index = 0xFFFFFFFFu;
    std::uint32_t generation = 0;
    bool operator==(const Entity&) const = default;
    explicit operator bool() const { return index != 0xFFFFFFFFu; }   // not null; use Registry::valid for alive
};

inline constexpr Entity kNullEntity{};

}  // namespace maze

template <>
struct std::hash<maze::Entity> {
    std::size_t operator()(const maze::Entity& e) const noexcept {
        return std::hash<std::uint64_t>{}((std::uint64_t{e.generation} << 32) | e.index);
    }
};

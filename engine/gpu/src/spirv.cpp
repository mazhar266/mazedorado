#include "spirv.hpp"

#include <cstring>

namespace maze::gpu {

std::vector<std::uint32_t> with_invariant_position(std::span<const std::byte> spirv) {
    constexpr std::size_t kHeader = 5;
    constexpr std::uint32_t kDecorate = 71, kBuiltIn = 11, kPosition = 0, kInvariant = 18;
    std::vector<std::uint32_t> code(spirv.size() / sizeof(std::uint32_t));
    if (!code.empty()) std::memcpy(code.data(), spirv.data(), code.size() * sizeof(std::uint32_t));
    std::size_t after = 0;  // where the decoration of the position ends
    std::uint32_t position = 0;
    for (std::size_t i = kHeader; i < code.size();) {
        const std::size_t length = code[i] >> 16;
        if (length == 0 || length > code.size() - i) return code;  // not SPIR-V; the driver will say so
        if ((code[i] & 0xffff) == kDecorate) {
            if (length == 4 && code[i + 2] == kBuiltIn && code[i + 3] == kPosition) {
                position = code[i + 1];
                after = i + length;
            } else if (length == 3 && code[i + 2] == kInvariant) {
                return code;
            }
        }
        i += length;
    }
    if (after == 0) return code;
    const std::uint32_t mark[] = {3u << 16 | kDecorate, position, kInvariant};
    code.insert(code.begin() + static_cast<std::ptrdiff_t>(after), std::begin(mark), std::end(mark));
    return code;
}

}  // namespace maze::gpu

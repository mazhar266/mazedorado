#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace maze::gpu {

// The code of a vertex shader whose position is marked as "Invariant". Without the mark, two shaders that calculate the
// same position may round it differently, so that a surface fails the depth test against its own depth from an earlier
// pass: seen on Macs, and allowed everywhere. Slang has no way to write it ("precise" does nothing there).
// Other shaders and code that already has the mark come back as they are.
std::vector<std::uint32_t> with_invariant_position(std::span<const std::byte> spirv);

}  // namespace maze::gpu

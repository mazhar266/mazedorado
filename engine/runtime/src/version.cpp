#include "maze/runtime/version.hpp"

#include <SDL3/SDL_platform.h>

#include <format>

namespace maze {

std::string engine_version_text() {
#ifdef NDEBUG
    const char* build = "Release";
#else
    const char* build = "Debug";
#endif
#ifdef MAZE_ENABLE_3D
    const char* kind = "3D";
#else
    const char* kind = "without 3D";
#endif
    return std::format("Mazedorado {} ({}, {}, {})", MAZE_VERSION, build, kind, SDL_GetPlatform());
}

}  // namespace maze

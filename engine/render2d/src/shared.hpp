#pragma once
// What fonts share with their renderer, so that both can be destroyed in any order.
#include <unordered_set>

namespace maze {

class FontFile;

struct RendererShared {
    RendererShared() = default;
    ~RendererShared();
    RendererShared(const RendererShared&) = delete;
    RendererShared& operator=(const RendererShared&) = delete;

    bool ttf_started = false;
    std::unordered_set<FontFile*> fonts;
};

}  // namespace maze

#pragma once
// State that textures and fonts share with their renderer, so that they can be destroyed in any order.
#include <unordered_set>

struct SDL_Texture;

namespace maze {

class FontFile;
class SdlRenderer;

struct RendererShared {
    RendererShared() = default;
    ~RendererShared();
    RendererShared(const RendererShared&) = delete;
    RendererShared& operator=(const RendererShared&) = delete;

    SdlRenderer* renderer = nullptr;            // nullptr once the renderer is gone
    bool ttf_started = false;
    std::unordered_set<FontFile*> fonts;
};

}  // namespace maze

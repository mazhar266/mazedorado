#pragma once
// What the window shows while the first scene is loading: the name of the project and a bar. It needs no assets.
#include <cstddef>
#include <string>

#include "maze/core/time.hpp"
#include "maze/render2d/renderer.hpp"

namespace maze {

class LoadingPicture {
public:
    // Appears after so many seconds. All arguments must outlive it.
    LoadingPicture(Renderer2D& renderer, const Font& font, std::string name, double after);
    // For AssetManager::wait_all. Draws some times per second.
    void update(std::size_t finished, std::size_t left);
    // What the bar shows: finished assets of all that are known. Assets that others ask for do not bring it back.
    float share() const { return share_; }
    int pictures() const { return pictures_; }

private:
    void draw();
    Renderer2D& renderer_;
    const Font& font_;
    std::string name_;
    double after_;
    Clock start_, last_;
    float share_ = 0;
    int pictures_ = 0;
};

}  // namespace maze

#include "loading_picture.hpp"

#include <algorithm>
#include <utility>

#include "maze/render2d/default_font.hpp"
#include "maze/runtime/systems3d.hpp"

namespace maze {
namespace {

constexpr double kBetween = 0.04;  // seconds between two pictures: the main thread also uploads
constexpr Color kBackground{16, 18, 22}, kText{214, 216, 220}, kRest{44, 48, 56}, kDone{196, 200, 208};

}  // namespace

LoadingPicture::LoadingPicture(Renderer2D& renderer, const Font& font, std::string name, double after)
    : renderer_(renderer), font_(font), name_(std::move(name)), after_(after) {
    // The font inside the program has no other scripts than Latin. No name is better than empty boxes, and the title
    // of the window shows it with the fonts of the system.
    if (!default_font_has(name_)) name_.clear();
}

void LoadingPicture::update(std::size_t finished, std::size_t left) {
    const auto all = static_cast<float>(finished + left);
    if (all > 0) share_ = std::max(share_, static_cast<float>(finished) / all);
    if (start_.elapsed() < after_ || (pictures_ > 0 && last_.elapsed() < kBetween)) return;
    if (!graphics_working(renderer_)) return;  // the first frame finds out and reports it
    draw();
    last_.restart();
    ++pictures_;
}

void LoadingPicture::draw() {
    renderer_.begin_frame(kBackground);
    const Vec2 screen = renderer_.virtual_size();
    const Vec2 bar{screen.x * 0.36f, std::max(2.0f, screen.y * 0.006f)};
    const Vec2 corner{(screen.x - bar.x) * 0.5f, screen.y * 0.56f};
    if (!name_.empty()) {
        float size = screen.y * 0.06f;
        const float width = renderer_.measure_text(font_, name_, size, 0).x;
        size *= std::min(1.0f, screen.x * 0.8f / std::max(width, 1.0f));
        renderer_.draw_text({.font = &font_,
                             .text = name_,
                             .size = size,
                             .position = {screen.x * 0.5f, corner.y - screen.y * 0.04f},
                             .pivot = {0.5f, 1.0f},
                             .color = kText});
    }
    renderer_.fill_rect({corner.x, corner.y, bar.x, bar.y}, 0, kRest);
    renderer_.fill_rect({corner.x, corner.y, bar.x * share_, bar.y}, 0, kDone);
    renderer_.present();
}

}  // namespace maze

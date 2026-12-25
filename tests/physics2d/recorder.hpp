#pragma once
// A renderer that only counts calls.
#include "maze/render2d/renderer.hpp"

namespace test {

class Recorder final : public maze::Renderer2D {
public:
    int rects = 0, circles = 0, lines = 0;

    maze::Result<std::unique_ptr<maze::Texture>> create_texture(const maze::Image&, maze::TextureFilter) override {
        return none();
    }
    maze::Result<std::unique_ptr<maze::RenderTarget>> create_target(int, int) override { return none(); }
    maze::Result<std::unique_ptr<maze::Font>> create_font(std::vector<std::byte>) override { return none(); }
    void begin_frame(maze::Color) override {}
    void set_target(maze::RenderTarget*) override {}
    void clear(maze::Color) override {}
    void set_view(const maze::CameraView&) override {}
    void set_screen_space() override {}
    void begin_overlay() override {}
    void flush() override {}
    void present() override {}
    void draw_sprite(const maze::SpriteDraw&) override {}
    void draw_text(const maze::TextDraw&) override {}
    void fill_rect(const maze::Rect&, float, maze::Color) override {}
    void outline_rect(const maze::Rect&, float, maze::Color) override { ++rects; }
    void fill_circle(maze::Vec2, float, maze::Color) override {}
    void outline_circle(maze::Vec2, float, maze::Color) override { ++circles; }
    void draw_line(maze::Vec2, maze::Vec2, maze::Color) override { ++lines; }
    maze::Vec2 measure_text(const maze::Font&, std::string_view, float, float) override { return {}; }
    maze::Vec2 virtual_size() const override { return {}; }
    maze::Rect screen_rect_in_window() const override { return {}; }
    maze::RenderStats& stats() override { return stats_; }
    maze::Result<maze::Image> read_pixels() override { return none(); }
    void* native() const override { return nullptr; }

private:
    static maze::Error none() { return {"not available"}; }
    maze::RenderStats stats_;
};

}  // namespace test

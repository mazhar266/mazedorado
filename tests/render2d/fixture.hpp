#pragma once
#include <doctest/doctest.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/event_bus.hpp"
#include "maze/core/jobs.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/platform/files.hpp"
#include "maze/platform/window.hpp"
#include "maze/render2d/components.hpp"
#include "maze/render2d/renderer.hpp"

namespace test {

using namespace maze;

inline constexpr Color kBlack{0, 0, 0, 255}, kRed{255, 0, 0, 255}, kGreen{0, 255, 0, 255}, kBlue{0, 0, 255, 255};
inline constexpr Color kWhite{255, 255, 255, 255}, kYellow{255, 255, 0, 255};

inline Color pixel(const Image& image, int x, int y) {
    REQUIRE(x >= 0);
    REQUIRE(y >= 0);
    REQUIRE(x < image.width);
    REQUIRE(y < image.height);
    const std::uint8_t* p =
        image.rgba.data() +
        (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x)) * 4;
    return {p[0], p[1], p[2], p[3]};
}

inline void set_pixel(Image& image, int x, int y, Color c) {
    std::uint8_t* p =
        image.rgba.data() +
        (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x)) * 4;
    p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = c.a;
}

inline Image blank(int w, int h, Color c = kBlack) {
    Image image{w, h, std::vector<std::uint8_t>(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4)};
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x)
            set_pixel(image, x, y, c);
    }
    return image;
}

// Quarters: red, green above blue, white.
inline Image quarters(int size) {
    Image image = blank(size, size);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const bool right = x >= size / 2, low = y >= size / 2;
            set_pixel(image, x, y, low ? (right ? kWhite : kBlue) : (right ? kGreen : kRed));
        }
    }
    return image;
}

inline int count_pixels(const Image& image, Color c) {
    int n = 0;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x)
            n += pixel(image, x, y) == c ? 1 : 0;
    }
    return n;
}

struct Screen {
    std::unique_ptr<Window> window;
    std::unique_ptr<Renderer2D> renderer;

    explicit Screen(int width = 64, int height = 64, int virtual_width = 0, int virtual_height = 0,
                    ScreenFit fit = ScreenFit::Bars) {
        // Environment variables come first: with SDL_RENDER_DRIVER=opengl the same tests check a real GPU driver.
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
        WindowConfig config;
        config.width = width;
        config.height = height;
        config.hidden = true;
        auto w = Window::create(config);
        REQUIRE_MESSAGE(w.ok(), (w.ok() ? std::string() : w.error()));
        window = std::move(w).value();
        RendererConfig r;
        r.virtual_width = virtual_width ? virtual_width : width;
        r.virtual_height = virtual_height ? virtual_height : height;
        r.vsync = false;
        r.fit = fit;
        auto created = create_renderer(*window, r);
        REQUIRE_MESSAGE(created.ok(), (created.ok() ? std::string() : created.error()));
        renderer = std::move(created).value();
    }
    Renderer2D* operator->() const { return renderer.get(); }

    std::unique_ptr<Texture> texture(const Image& image, TextureFilter filter = TextureFilter::Nearest) const {
        auto t = renderer->create_texture(image, filter);
        REQUIRE(t.ok());
        return std::move(t).value();
    }
    std::unique_ptr<Font> font() const {
        auto bytes = read_bytes(std::string(MAZE_TEST_DATA_DIR) + "/ProggyClean.ttf");
        REQUIRE(bytes.ok());
        auto f = renderer->create_font(std::move(bytes).value());
        REQUIRE(f.ok());
        return std::move(f).value();
    }
    // With MAZE_TEST_PICTURES set to a folder, also writes a PNG there to look at.
    Image shot(const std::string& name = {}) const {
        auto image = renderer->read_pixels();
        REQUIRE(image.ok());
        if (const char* folder = std::getenv("MAZE_TEST_PICTURES"); folder && !name.empty()) {
            CHECK(write_png(image.value(), std::string(folder) + "/" + name + ".png").ok());
        }
        return std::move(image).value();
    }
};

// A project folder with a manifest, and everything needed to load from it.
struct Project {
    std::filesystem::path root;
    Json manifest = {{"version", 1}, {"assets", Json::array()}};
    JobSystem jobs{2};
    EventBus events;
    std::unique_ptr<AssetManager> assets;

    explicit Project(const std::string& name, Renderer2D& renderer)
        : root(std::filesystem::absolute("project_" + name)) {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root);
        assets = std::make_unique<AssetManager>(jobs, events);
        register_render_assets(*assets, renderer);
    }
    void add(const std::string& id, const std::string& type, const std::string& path, Json options = Json::object()) {
        manifest["assets"].push_back({{"id", id}, {"type", type}, {"path", path}, {"options", std::move(options)}});
    }
    void add_image(const std::string& id, const std::string& path, const Image& image) {
        std::filesystem::create_directories((root / path).parent_path());
        REQUIRE(write_png(image, (root / path).string()).ok());
        add(id, "texture", path);
    }
    void add_text(const std::string& id, const std::string& type, const std::string& path, const std::string& text) {
        REQUIRE(write_text(root / path, text).ok());
        add(id, type, path);
    }
    void open() {
        REQUIRE(write_text(root / "assets.json", manifest.dump()).ok());
        const auto r = assets->open_manifest(root, "assets.json");
        REQUIRE_MESSAGE(r.ok(), r.error());
    }
};

inline Entity spawn(Registry& registry, Vec2 position, float rotation = 0.0f) {
    const Entity e = registry.create();
    Transform t;
    t.position = {position.x, position.y, 0.0f};
    t.rotation.z = rotation;
    registry.add<Transform>(e, t);
    return e;
}

}  // namespace test

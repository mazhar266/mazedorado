// The whole engine with the real 3D modules, on the small project in tests/render3d/data/cube.
#include <filesystem>

#include "../support/temp_dir.hpp"
#include "maze/core/log.hpp"
#include "maze/runtime/engine.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"
#include "support.hpp"

using namespace test;

namespace {

struct Cube {
    std::unique_ptr<Engine> engine;
    std::filesystem::path picture = std::filesystem::absolute("cube.png");

    explicit Cube(std::optional<Vec2> size = {}) {
        EngineConfig config;
        config.project_dir = MAZE_CUBE_PROJECT;
        config.hidden_window = true;
        config.one_step_per_frame = true;
        config.hot_reload = false;
        config.window_size = size;
        auto created = Engine::create(config);
        REQUIRE_MESSAGE(created.ok(), (created.ok() ? std::string() : created.error()));
        engine = std::move(created).value();
    }
    // The picture as --screenshot saves it.
    Image shot() {
        std::filesystem::remove(picture);
        engine->request_screenshot(picture);
        CHECK(engine->frame());
        auto data = read_bytes(picture);
        REQUIRE(data.ok());
        auto image = decode_image(data.value().data(), data.value().size());
        REQUIRE(image.ok());
        return std::move(image).value();
    }
    void frames(int count) {
        for (int i = 0; i < count; ++i)
            REQUIRE(engine->frame());
    }
};

// Places are in units of the virtual screen, 320 x 180. The exact colours belong to the scene renderer's tests.
void check_picture(const Image& image, float scale) {
    const auto at = [&](float x, float y) {
        return pixel(image, static_cast<int>(x * scale), static_cast<int>(y * scale));
    };
    const Color sky = at(280, 20), cube = at(160, 100), ground = at(60, 150), panel = at(14, 12);
    CHECK(sky.b > sky.r + 40);
    CHECK(cube.r > cube.g + 40);
    CHECK(cube.r > cube.b + 40);
    CHECK(std::abs(ground.r - ground.g) < 40);
    CHECK(ground.r > 30);
    // The dark, transparent panel lies over the sky, and the text over the panel.
    CHECK(panel.b < sky.b);
    CHECK(panel.b > 10);
    CHECK(count_pixels(image, {255, 220, 0, 255}) > static_cast<int>(100 * scale));  // not tone mapped
}

}  // namespace

TEST_CASE("engine: a 3D project draws its scene with 2D elements on top") {
    Cube game;
    game.frames(5);
    const Image image = game.shot();
    CHECK(image.width == 320);
    check_picture(image, 1.0f);
    CHECK(game.engine->world_3d()->physics() != nullptr);
    CHECK(graphics_working(game.engine->renderer()));
    const GraphicsInfo info = graphics_info(game.engine->renderer());
    CHECK(info.adapter == device().capabilities().adapter);
    CHECK(info.width == 320);

    // The window becomes larger while the game runs.
    SDL_SetWindowSize(game.engine->window().native(), 640, 400);
    SDL_SyncWindow(game.engine->window().native());
    game.frames(3);
    const Image large = game.shot();
    CHECK(large.width == 640);
    CHECK(large.height == 400);
    CHECK(pixel(large, 5, 5) == kBlack);  // bars of 20 pixels above and below
    CHECK(pixel(large, 5, 395) == kBlack);
    CHECK(pixel(large, 600, 60).b > 40);
}

TEST_CASE("engine: a larger window gets more pixels, not larger ones") {
    Cube game(Vec2{960, 540});
    game.frames(5);
    const Image image = game.shot();
    CHECK(image.width == 960);
    check_picture(image, 3.0f);
}

TEST_CASE("engine: edit mode, play and scene switches") {
    Cube game;
    REQUIRE(game.engine->stop().ok() == false);  // it did not start with play()
    for (int i = 0; i < 3; ++i) {
        REQUIRE(game.engine->scenes().load_now(AssetId("scenes/cube")).ok());
        game.frames(2);
    }
    check_picture(game.shot(), 1.0f);
    // Into a target, as in the editor.
    auto target = game.engine->renderer().create_target(200, 100);
    REQUIRE(target.ok());
    game.engine->set_scene_target(target.value().get());
    game.frames(2);
    game.engine->renderer().set_target(target.value().get());
    const auto image = game.engine->renderer().read_pixels();
    REQUIRE(image.ok());
    CHECK(image.value().width == 200);
    CHECK(pixel(image.value(), 190, 5).b > 60);
    game.engine->set_scene_target(nullptr);
    game.frames(1);
}

TEST_CASE("engine: scripts hear of contacts in a 3D scene") {
    const TempDir dir;
    dir.write("project.json", R"({"version": 2, "dimension": "3d", "name": "Fall", "id": "test-fall",
        "start_scene": "scenes/main", "window": {"width": 64, "height": 64}})");
    dir.write("assets.json", R"({"version": 1, "assets": [
        {"id": "scenes/main", "type": "scene", "path": "main.json"},
        {"id": "scripts/box", "type": "script", "path": "box.lua"}]})");
    dir.write("main.json", R"({"version": 2, "dimension": "3d", "entities": [
        {"name": "ground", "components": {"Transform": {"position": [0, -0.5, 0]}, "Collider3D": {"size": [9, 1, 9]}}},
        {"name": "box", "components": {"Transform": {"position": [0, 1, 0]}, "Collider3D": {}, "RigidBody3D": {},
            "Script": {"script": "scripts/box"}}}]})");
    dir.write("box.lua", R"(
        local Box = {}
        function Box:on_contact_begin(other, contact)
            maze.log.info("box met " .. other:name() .. (contact.normal_y > 0.9 and " from above" or ""))
        end
        return Box)");
    EngineConfig config;
    config.project_dir = dir.path();
    config.hidden_window = true;
    config.one_step_per_frame = true;
    auto created = Engine::create(config);
    REQUIRE_MESSAGE(created.ok(), (created.ok() ? std::string() : created.error()));
    for (int i = 0; i < 60; ++i)
        REQUIRE(created.value()->frame());
    CHECK(created.value()->scripts().error_count() == 0);
    int heard = 0;
    for (const log::Message& message : log::recent())
        heard += message.text.find("box met ground from above") != std::string::npos ? 1 : 0;
    CHECK(heard == 1);
}

TEST_CASE("engine: particles move with the game, stand still while it is paused, and start again with the scene") {
    const TempDir dir;
    dir.write("project.json", R"({"version": 2, "dimension": "3d", "name": "Sparks", "id": "test-sparks",
        "start_scene": "scenes/main", "window": {"width": 160, "height": 120}, "graphics": {"anti_aliasing": "none"}})");
    dir.write("assets.json", R"({"version": 1, "assets": [
        {"id": "scenes/main", "type": "scene", "path": "main.json"},
        {"id": "scenes/empty", "type": "scene", "path": "empty.json"}]})");
    const std::string start = R"({"version": 2, "dimension": "3d", "entities": [
        {"name": "camera", "components": {"Transform": {"position": [0, 1, 5]}, "Camera3D": {}}},
        {"name": "sky", "components": {"Environment": {"sky": "color", "sky_color": [0, 0, 0]}}})";
    dir.write("empty.json", start + "]}");
    dir.write("main.json", start + R"(,
        {"name": "fire", "components": {"Transform": {}, "ParticleEmitter3D":
            {"rate": 200, "speed": 2, "size_start": 0.5, "color_end": [255, 0, 0, 255]}}}]})");
    EngineConfig config;
    config.project_dir = dir.path();
    config.hidden_window = true;
    config.one_step_per_frame = true;
    auto created = Engine::create(config);
    REQUIRE_MESSAGE(created.ok(), (created.ok() ? std::string() : created.error()));
    Engine& engine = *created.value();
    const auto picture = [&](int frames) {
        const std::filesystem::path file = dir.path() / "shot.png";
        engine.request_screenshot(file);
        for (int i = 0; i < frames; ++i)
            REQUIRE(engine.frame());
        const auto data = read_bytes(file);
        REQUIRE(data.ok());
        return decode_image(data.value().data(), data.value().size()).value().rgba;
    };
    const auto bright = [](const std::vector<std::uint8_t>& rgba) {
        int count = 0;
        for (std::size_t i = 0; i < rgba.size(); i += 4)
            count += rgba[i] > 60;
        return count;
    };
    const auto advance = [&](int frames) {
        for (int i = 0; i < frames; ++i)
            REQUIRE(engine.frame());
    };
    REQUIRE(engine.scenes().load_now(AssetId("scenes/main")).ok());
    advance(30);
    const std::vector<std::uint8_t> first = picture(1);
    CHECK(bright(first) > 200);
    engine.set_paused(true);
    const std::vector<std::uint8_t> paused = picture(1);
    advance(20);
    CHECK(picture(1) == paused);
    engine.set_paused(false);
    advance(5);
    CHECK(picture(1) != paused);

    REQUIRE(engine.scenes().load_now(AssetId("scenes/empty")).ok());
    CHECK(bright(picture(1)) == 0);  // nothing is left of them
    REQUIRE(engine.scenes().load_now(AssetId("scenes/main")).ok());
    advance(30);
    CHECK(picture(1) == first);
    REQUIRE(engine.scenes().load_now(AssetId("scenes/main")).ok());  // the same scene again
    CHECK(bright(picture(1)) < bright(first) / 2);
}

TEST_CASE("engine: the quality changes while the game runs") {
    Cube game;
    World3D& world = *game.engine->world_3d();
    CHECK(world.graphics_settings() == Json::object());
    game.frames(3);
    const auto passes = [&] {
        game.frames(4);
        std::vector<std::string> names;
        for (const GraphicsPass& pass : graphics_timings(game.engine->renderer()).passes)
            names.push_back(pass.name);
        return names;
    };
    const bool measured = measure_graphics(game.engine->renderer(), true);
    const std::vector<std::string> high = passes();
    REQUIRE(world.set_graphics_settings({{"quality", "low"}}).ok());
    const std::vector<std::string> low = passes();
    if (measured) CHECK(low.size() < high.size());  // no occlusion and no bloom
    check_picture(game.shot(), 1.0f);

    const auto wrong = world.set_graphics_settings({{"quality", "low"}, {"glow", 1}});
    REQUIRE_FALSE(wrong.ok());
    CHECK(wrong.error() == "glow: unknown key");
    CHECK(world.graphics_settings() == Json({{"quality", "low"}}));
    // A scene switch keeps the choice of the player.
    REQUIRE(game.engine->scenes().load_now(AssetId("scenes/cube")).ok());
    game.frames(1);
    CHECK(world.graphics_settings() == Json({{"quality", "low"}}));
    world.reset();
    CHECK(world.graphics_settings() == Json::object());
}

TEST_CASE("engine: passes are measured") {
    if (!device().capabilities().timestamps) return;
    Cube game;
    REQUIRE(measure_graphics(game.engine->renderer(), true));
    game.frames(5);
    const GraphicsTimings timings = graphics_timings(game.engine->renderer());
    CHECK(timings.frame > 0);
    REQUIRE(timings.passes.size() > 2);
    CHECK(timings.passes[0].name == "frame");
    CHECK(timings.passes[0].gpu_ms > 0.0);
}

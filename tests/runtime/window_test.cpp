// Full screen, the focus and the speed of the frames, with a window that SDL's video driver "dummy" only pretends to
// show.
#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>

#include "game.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/platform/input.hpp"
#include "maze/platform/window.hpp"
#include "maze/render2d/renderer.hpp"
#include "maze/runtime/engine.hpp"
#include "maze/runtime/player.hpp"
#include "maze/runtime/version.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"

using namespace maze;

namespace {

struct Fixture : Game {
    std::unique_ptr<Engine> engine;

    Fixture() { REQUIRE(log::configure({.console = false}).ok()); }
    Engine& start(EngineConfig config = {}) {
        config.project_dir = dir.path();
        Result<std::unique_ptr<Engine>> r = Engine::create(config);
        REQUIRE_MESSAGE(r.ok(), (r.ok() ? "" : r.error()));
        engine = std::move(r).value();
        return *engine;
    }
    void window(const std::string& more) const {
        std::string text = dir.read("project.json");
        text.replace(text.find("\"height\": 100"), 13, "\"height\": 100, " + more);
        dir.write("project.json", text);
    }
};

void send(SDL_EventType type) {
    SDL_Event event = {};
    event.type = type;
    SDL_PushEvent(&event);
}

struct NoWorld : World3D {
    void reset() override {}
    void step_physics(float) override {}
    void dispatch_contacts(ScriptSystem&) override {}
    void step_animations(float) override {}
    void dispatch_animations(ScriptSystem&) override {}
    std::optional<View3D> camera_view(Vec2, float) const override { return std::nullopt; }
    void draw(const Draw3D&) override {}
};

struct SlowGraphics : Graphics3D {
    double limit;
    std::unique_ptr<Renderer2D> renderer;
    explicit SlowGraphics(double l) : limit(l) {}
    Renderer2D& renderer_2d() override { return *renderer; }
    void register_components(ComponentRegistry&) override {}
    void register_assets(AssetManager&) override {}
    Result<std::unique_ptr<World3D>> create_world(const World3DServices& services) override {
        CHECK(services.graphics == Json{{"quality", "low"}});
        return std::unique_ptr<World3D>(new NoWorld);
    }
    double frame_limit() const override { return limit; }
};

double seconds_of(Engine& engine, int frames) {
    engine.frame();
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < frames; ++i)
        engine.frame();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

}  // namespace

TEST_CASE_FIXTURE(Fixture, "scripts, keys and the window agree about full screen") {
    script(R"(
        self.steps = (self.steps or 0) + 1
        if self.steps == 2 then maze.window.set_fullscreen(true) assert(maze.window.fullscreen()) end
        maze.state.fullscreen = maze.window.fullscreen()
    )");
    Engine& e = start({.one_step_per_frame = true});
    e.frame();
    CHECK_FALSE(e.window().fullscreen());
    e.frame();
    CHECK(e.window().fullscreen());
    CHECK(e.window().size() != Vec2{200, 100});
    CHECK(e.renderer().virtual_size() == Vec2{200, 100});
    e.scenes().request(AssetId("scenes/other"));
    e.frame();
    CHECK(e.scenes().current() == AssetId("scenes/other"));
    CHECK(e.window().fullscreen());  // a new scene changes nothing

    SDL_Event key = {};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.scancode = SDL_SCANCODE_F11;
    key.key.down = true;
    SDL_PushEvent(&key);
    e.frame();
    CHECK_FALSE(e.window().fullscreen());
    CHECK_FALSE(e.state().fullscreen);
    CHECK(e.window().size() == Vec2{200, 100});
    e.state().fullscreen = true;
    e.frame();
    CHECK(e.window().fullscreen());
    CHECK(e.state().fullscreen);
    CHECK(e.scripts().error_count() == 0);
}

TEST_CASE_FIXTURE(Fixture, "the start in full screen") {
    CHECK_FALSE(start().window().fullscreen());
    engine.reset();
    CHECK(start({.fullscreen = true}).window().fullscreen());
    engine.reset();
    window("\"fullscreen\": true");
    CHECK(start().window().fullscreen());
    engine.reset();
    CHECK_FALSE(start({.fullscreen = false}).window().fullscreen());
    CHECK_FALSE(engine->state().fullscreen);
}

TEST_CASE_FIXTURE(Fixture, "the window of the editor and hidden windows do not change") {
    script("maze.window.set_fullscreen(true)");
    Engine& e = start({.mode = EngineMode::Edit});
    REQUIRE(e.play().ok());
    for (int i = 0; i < 5; ++i)
        e.frame();
    SDL_Event key = {};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.scancode = SDL_SCANCODE_F11;
    key.key.down = true;
    SDL_PushEvent(&key);
    for (int i = 0; i < 50 && !e.state().fullscreen; ++i)
        e.frame();
    CHECK(e.state().fullscreen);  // what the game sees
    CHECK_FALSE(e.window().fullscreen());
    REQUIRE(e.stop().ok());
    CHECK_FALSE(e.state().fullscreen);

    engine.reset();
    Engine& hidden = start({.hidden_window = true, .one_step_per_frame = true, .fullscreen = true});
    hidden.frame();
    CHECK(hidden.state().fullscreen);
    CHECK_FALSE(hidden.window().fullscreen());
}

TEST_CASE_FIXTURE(Fixture, "scripts learn that the window lost the focus") {
    script(R"(
        if not self.known then
            self.known = true
            maze.events.on("window:focus_lost", function() maze.state.lost = (maze.state.lost or 0) + 1 end)
            maze.events.on("window:focus_gained", function() maze.state.gained = (maze.state.gained or 0) + 1 end)
        end
        maze.window.set_fullscreen(maze.state.lost == 1 and maze.state.gained == nil)
    )");
    Engine& e = start({.one_step_per_frame = true});
    e.frame();
    e.frame();
    CHECK_FALSE(e.state().fullscreen);
    send(SDL_EVENT_WINDOW_FOCUS_LOST);
    e.frame();
    CHECK_FALSE(e.state().focused);
    CHECK(e.state().fullscreen);
    send(SDL_EVENT_WINDOW_FOCUS_GAINED);
    e.frame();
    CHECK(e.state().focused);
    CHECK_FALSE(e.state().fullscreen);
}

TEST_CASE_FIXTURE(Fixture, "a 3D game does not draw faster than anybody can see") {
    dir.write("project.json", R"({"version": 2, "dimension": "3d", "name": "Test", "id": "test",
        "start_scene": "scenes/main", "window": {"width": 200, "height": 100, "vsync": false}})");
    EngineConfig config;
    config.graphics = {{"quality", "low"}};
    config.hidden_window = true;
    double limit = 0.0;
    config.graphics_3d = [&](const Graphics3DConfig& g) -> Result<std::unique_ptr<Graphics3D>> {
        auto graphics = std::make_unique<SlowGraphics>(limit);
        Result<std::unique_ptr<Renderer2D>> renderer = create_renderer(g.window, g.renderer);
        if (!renderer) return Error{renderer.error()};
        graphics->renderer = std::move(renderer).value();
        return std::unique_ptr<Graphics3D>(std::move(graphics));
    };
    // Such a project also has a font for texts that name none.
    dir.write("main.json", R"({"version": 1, "entities": [{"components": {
        "Transform": {"position": [100, 50]}, "Text": {"text": "Hello", "size": 32}}}]})");
    {
        Engine& e = start(config);
        REQUIRE(e.default_font());
        e.frame();
        const Result<Image> picture = e.renderer().read_pixels();
        REQUIRE(picture.ok());
        CHECK(std::any_of(picture.value().rgba.begin(), picture.value().rgba.end(),
                          [n = 0](std::uint8_t v) mutable { return n++ % 4 != 3 && v > 200; }));
        engine.reset();
    }
    limit = 60.0;
    CHECK(seconds_of(start(config), 100) >= 1.5);
    engine.reset();
    config.one_step_per_frame = true;  // as in a benchmark
    CHECK(seconds_of(start(config), 100) < 1.5);
}

TEST_CASE_FIXTURE(Fixture, "graphics settings for a run need a 3D project") {
    EngineConfig config;
    config.project_dir = dir.path();
    config.graphics = {{"quality", "low"}};
    CHECK(Engine::create(config).error() == "graphics settings are only for 3D projects");
}

TEST_CASE_FIXTURE(Fixture, "which game runs without an argument") {
    namespace fs = std::filesystem;
    const fs::path empty = dir / "program";
    fs::create_directories(empty);
    CHECK(game_beside(empty).empty());
    fs::create_directories(empty / "game" / "project.json");  // a folder is no project
    CHECK(game_beside(empty).empty());
    fs::remove(empty / "game" / "project.json");
    fs::copy_file(dir / "project.json", empty / "game" / "project.json");
    CHECK(game_beside(empty) == empty / "game");
    fs::copy_file(dir / "project.json", empty / "project.json");
    CHECK(game_beside(empty) == empty);
}

TEST_CASE_FIXTURE(Fixture, "options of the player for the window and the version") {
    const std::string game = path_to_utf8(dir.path());
    CHECK(run_player({"--version"}) == 0);
    CHECK(engine_version_text().starts_with("Mazedorado "));
    script("assert(maze.window.fullscreen())");
    CHECK(run_player({game, "--fixed", "--frames", "3", "--strict", "--fullscreen"}) == 0);
    CHECK(logged(engine_version_text()));
    CHECK(run_player({game, "--fixed", "--frames", "3", "--strict", "--fullscreen", "--windowed"}) == 3);
    window("\"fullscreen\": true");
    CHECK(run_player({game, "--fixed", "--frames", "3", "--strict"}) == 0);
    CHECK(run_player({game, "--fixed", "--frames", "3", "--strict", "--windowed"}) == 3);
    for (const char* bad : {"quality", "=low", "quality="})
        CHECK(run_player({game, "--hidden", "--frames", "1", "--graphics", bad}) == 2);
    CHECK(run_player({game, "--hidden", "--frames", "1", "--graphics", "quality=low"}) == 1);  // a 2D project
}

TEST_CASE_FIXTURE(Fixture, "the icon of the game") {
    const auto project_with = [&](const std::string& icon) {
        dir.write("project.json", R"({"version": 2, "dimension": "2d", "name": "Test", "id": "test",
            "start_scene": "scenes/other", "icon": ")" +
                                      icon + "\"}");
    };
    Image image{16, 16, std::vector<std::uint8_t>(16 * 16 * 4, 200)};
    REQUIRE(write_png(image, path_to_utf8(dir / "icon.png")).ok());
    project_with("icon.png");
    start({.hidden_window = true});
    CHECK_FALSE(logged("project.json: icon"));
    engine.reset();
    project_with("missing.png");  // no reason to stop
    start({.hidden_window = true});
    CHECK(logged("project.json: icon: "));
}

TEST_CASE_FIXTURE(Fixture, "a text without a font in a 2D game is reported once") {
    dir.write("other.json", R"({"version": 1, "entities": [
        {"name": "words", "components": {"Transform": {"position": [50, 50]}, "Text": {"text": "Hello"}}},
        {"name": "nothing", "components": {"Transform": {}, "Text": {"text": ""}}}]})");
    Engine& e = start({.hidden_window = true, .one_step_per_frame = true, .start_scene = AssetId("scenes/other")});
    const std::uint64_t before = log::recent().back().sequence;
    for (int i = 0; i < 3; ++i)
        e.frame();
    int count = 0;
    for (const auto& m : log::recent(before))
        count += m.text.find("a Text without a font is not drawn") != std::string::npos;
    CHECK(count == 1);
    CHECK(logged("entity \"words\": a Text without a font is not drawn"));
    CHECK(e.default_font() == nullptr);
}

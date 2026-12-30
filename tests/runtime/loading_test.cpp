// The picture that a 3D game shows while its first scene is loading. The 3D modules are replaced by nothing here.
#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <format>
#include <functional>
#include <thread>
#include <vector>

#include "game.hpp"
#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/platform/input.hpp"
#include "maze/platform/window.hpp"
#include "maze/runtime/engine.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"

using namespace maze;

namespace {

constexpr Color kBackground{16, 18, 22}, kDone{196, 200, 208};  // as in loading_picture.cpp

struct NoWorld : World3D {
    void reset() override {}
    void step_physics(float) override {}
    void dispatch_contacts(ScriptSystem&) override {}
    void step_animations(float) override {}
    void dispatch_animations(ScriptSystem&) override {}
    std::optional<View3D> camera_view(Vec2, float) const override { return std::nullopt; }
    void draw(const Draw3D&) override {}
};

struct NoGraphics : Graphics3D {
    std::unique_ptr<Renderer2D> renderer;
    Renderer2D& renderer_2d() override { return *renderer; }
    void register_components(ComponentRegistry&) override {}
    void register_assets(AssetManager&) override {}
    Result<std::unique_ptr<World3D>> create_world(const World3DServices&) override {
        return std::unique_ptr<World3D>(new NoWorld);
    }
};

struct Slow {};

void send(SDL_EventType type, SDL_Scancode key = SDL_SCANCODE_UNKNOWN) {
    SDL_Event event = {};
    event.type = type;
    if (key != SDL_SCANCODE_UNKNOWN) {
        event.key.scancode = key;
        event.key.down = type == SDL_EVENT_KEY_DOWN;
    }
    SDL_PushEvent(&event);
}

struct Fixture : Game {
    std::unique_ptr<Engine> engine;
    std::atomic<int> loads{0};
    std::function<void(int)> while_loading;  // on a worker, with the number of the asset

    Fixture() {
        REQUIRE(log::configure({.console = false}).ok());
        name("Test");
        std::string manifest = dir.read("assets.json"), scene = dir.read("main.json"), preload;
        for (int i = 0; i < 12; ++i) {
            const std::string id = "slow/" + std::to_string(i);
            preload += (i ? ", \"" : "\"") + id + "\"";
            manifest.insert(manifest.rfind(']'), R"(, {"id": ")" + id + R"(", "type": "slow", "path": "player.lua"})");
        }
        scene.insert(scene.find("\"entities\""), "\"preload\": [" + preload + "], ");
        dir.write("assets.json", manifest);
        dir.write("main.json", scene);
        script(R"(
            self.steps = (self.steps or 0) + 1
            if maze.input.pressed("fire") then maze.log.info("fired in step " .. self.steps) end)");
    }
    void name(const std::string& text) const {
        dir.write("project.json",
                  R"({"version": 2, "dimension": "3d", "id": "test", "start_scene": "scenes/main", "name": ")" + text +
                      R"(", "window": {"width": 200, "height": 100}, "input": {"actions": {"fire": ["key:space"]},
                      "axes": {"move_x": {"positive": ["key:right"]}}}})");
    }
    Engine& start(const EngineConfig& config) {
        Result<std::unique_ptr<Engine>> r = create(config);
        REQUIRE_MESSAGE(r.ok(), (r.ok() ? "" : r.error()));
        engine = std::move(r).value();
        return *engine;
    }
    Result<std::unique_ptr<Engine>> create(EngineConfig config) {
        engine.reset();
        loads = 0;
        config.project_dir = dir.path();
        config.worker_threads = 1;
        config.graphics_3d = [](const Graphics3DConfig& g) -> Result<std::unique_ptr<Graphics3D>> {
            auto graphics = std::make_unique<NoGraphics>();
            Result<std::unique_ptr<Renderer2D>> renderer = create_renderer(g.window, g.renderer);
            if (!renderer) return Error{renderer.error()};
            graphics->renderer = std::move(renderer).value();
            return std::unique_ptr<Graphics3D>(std::move(graphics));
        };
        return Engine::create(config, [this](Engine& e) {
            e.assets().register_type<Slow>("slow", [this](const AssetSource&) -> Result<AssetFinish<Slow>> {
                const int number = ++loads;
                if (while_loading) while_loading(number);
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
                return AssetFinish<Slow>(
                    []() -> Result<std::shared_ptr<const Slow>> { return std::make_shared<const Slow>(); });
            });
        });
    }
    // What the window showed before the first frame.
    struct Seen {
        bool background = false, bar = false, name = false;
    };
    Seen seen() const {
        const Result<Image> picture = engine->renderer().read_pixels();
        REQUIRE(picture.ok());
        const Image& image = picture.value();
        REQUIRE(image.width == 200);
        const auto at = [&](int x, int y) {
            const std::uint8_t* p = &image.rgba[static_cast<std::size_t>(y * image.width + x) * 4];
            return Color{p[0], p[1], p[2], 255};
        };
        Seen result{.background = at(5, 5) == kBackground && at(195, 95) == kBackground, .bar = at(66, 57) == kDone};
        for (int y = 40; y < 54; ++y)
            for (int x = 60; x < 140; ++x)
                result.name = result.name || at(x, y).r > 150;
        return result;
    }
};

}  // namespace

TEST_CASE_FIXTURE(Fixture, "loading: the name and a bar, only when it is asked for") {
    start({.loading_picture = 0.0});
    Seen s = seen();
    CHECK(s.background);
    CHECK(s.bar);
    CHECK(s.name);
    CHECK(loads == 12);
    CHECK(engine->frame_count() == 0);
    CHECK(engine->state().time == 0.0);

    // The font inside the program has no Bangla. Boxes would be wrong; the title of the window has the name.
    name("\xE0\xA7\xA7\xE0\xA7\xAF\xE0\xA7\xAD\xE0\xA7\xA7");
    start({.loading_picture = 0.0});
    s = seen();
    CHECK(s.bar);
    CHECK_FALSE(s.name);

    for (const EngineConfig& config : {EngineConfig{}, EngineConfig{.loading_picture = 60.0},
                                       EngineConfig{.hidden_window = true, .loading_picture = 0.0},
                                       EngineConfig{.mode = EngineMode::Edit, .loading_picture = 0.0}}) {
        start(config);
        s = seen();
        CHECK_FALSE(s.background);
        CHECK_FALSE(s.bar);
    }
}

TEST_CASE_FIXTURE(Fixture, "loading: the game is the same with the picture and without") {
    while_loading = [](int number) {
        if (number == 2) send(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_SPACE);
        if (number == 3) send(SDL_EVENT_KEY_UP, SDL_SCANCODE_SPACE);
        if (number == 4) send(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_RIGHT);
    };
    std::vector<std::string> states[2];
    for (const bool picture : {false, true}) {
        EngineConfig config{.one_step_per_frame = true};  // so that they can be compared; maze_player never has both
        if (picture) config.loading_picture = 0.0;
        const std::uint64_t mark = log::recent().empty() ? 0 : log::recent().back().sequence;
        Engine& e = start(config);
        CHECK(seen().bar == picture);
        std::vector<std::string>& list = states[picture ? 1 : 0];
        for (int i = 0; i < 30; ++i) {
            list.push_back(std::format("{} {} {}", e.frame_count(), e.state().time, e.scenes().save_document().dump()));
            REQUIRE(e.frame());
        }
        for (const auto& message : log::recent(mark))
            if (message.text.find("fired") != std::string::npos) list.push_back(message.text);
        CHECK(e.scripts().error_count() == 0);
        send(SDL_EVENT_KEY_UP, SDL_SCANCODE_RIGHT);
        e.frame();
    }
    CHECK(states[0] == states[1]);
    CHECK(states[0][0] != states[0][29]);  // the key that was pressed while loading still moves it
}

TEST_CASE_FIXTURE(Fixture, "loading: closing the window ends the program without a frame") {
    while_loading = [](int number) {
        if (number == 3) send(SDL_EVENT_QUIT);
    };
    Engine& e = start({.loading_picture = 60.0});  // also before the picture appears
    CHECK_FALSE(e.frame());
    CHECK(e.frame_count() == 0);
    CHECK(e.scenes().current() == AssetId());
    engine.reset();
    CHECK(loads < 8);  // the rest is not loaded any more
    // The next one in the same program is not closed by that.
    while_loading = {};
    CHECK(start({.loading_picture = 0.0}).frame());
}

TEST_CASE_FIXTURE(Fixture, "loading: a mistake in the scene is reported as without the picture") {
    std::string scene = dir.read("main.json");
    const auto error = [&](std::string_view from, std::string_view to, bool picture) {
        std::string text = scene;
        text.replace(text.find(from), from.size(), to);
        dir.write("main.json", text);
        EngineConfig config;
        if (picture) config.loading_picture = 0.0;
        const auto r = create(config);
        return r.ok() ? std::string("none") : r.error();
    };
    for (const auto& [from, to] :
         {std::pair<std::string_view, std::string_view>{"RigidBody", "RigidBodie"},  // before loading
          {"\"gravity_scale\": 0", "\"gravity_scale\": \"x\""}}) {
        const std::string without = error(from, to, false), with = error(from, to, true);
        CHECK(without == with);
        CHECK(with.find("scenes/main") != std::string::npos);
    }
    // An asset that fails is not the end of the game; all others are finished.
    scene.replace(scene.find("\"slow/3\""), 8, "\"slow/none\"");
    CHECK(error("RigidBody", "RigidBody", true) == error("RigidBody", "RigidBody", false));
}

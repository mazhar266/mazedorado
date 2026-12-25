#include "maze/runtime/engine.hpp"

#include <SDL3/SDL.h>

#include <chrono>
#include <thread>

#include "game.hpp"
#include "maze/assets/asset_manager.hpp"
#include "maze/core/profiler.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/physics2d/physics_world.hpp"
#include "maze/platform/input.hpp"
#include "maze/platform/window.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"

using namespace maze;

namespace {

struct Counter {
    int value = 0;
};

struct Fixture : Game {
    std::unique_ptr<Engine> engine;

    Fixture() { REQUIRE(log::configure({.console = false}).ok()); }
    Engine& start(EngineConfig config = {}, const std::function<void(Engine&)>& setup = {}) {
        config.project_dir = dir.path();
        config.hidden_window = true;
        Result<std::unique_ptr<Engine>> r = Engine::create(config, setup);
        REQUIRE_MESSAGE(r.ok(), (r.ok() ? "" : r.error()));
        engine = std::move(r).value();
        return *engine;
    }
    Engine& start_fixed(EngineMode mode = EngineMode::Play) {
        return start({.mode = mode, .one_step_per_frame = true});
    }
    void frames(int n) {
        for (int i = 0; i < n; ++i)
            CHECK(engine->frame());
    }
    float player_x() {
        return engine->registry().get<Transform>(find_by_name(engine->registry(), "player")).position.x;
    }
};

}  // namespace

TEST_CASE_FIXTURE(Fixture, "input moves an entity through script and physics") {
    Engine& e = start_fixed();
    frames(5);
    CHECK(player_x() == doctest::Approx(100));
    REQUIRE(e.input().simulate("key:right", 1).ok());
    frames(60);
    CHECK(player_x() == doctest::Approx(160).epsilon(0.001));
    REQUIRE(e.input().simulate("key:right", 0).ok());
    REQUIRE(e.input().simulate("pad:left_x", -1).ok());
    frames(60);
    CHECK(player_x() == doctest::Approx(100).epsilon(0.001));
    CHECK(e.frame_count() == 125);
    CHECK(e.state().time == doctest::Approx(125.0 / 60.0));
    CHECK(e.scripts().error_count() == 0);
}

TEST_CASE_FIXTURE(Fixture, "steps follow real time, at any frame rate") {
    for (int sleep_ms : {0, 3, 40}) {
        CAPTURE(sleep_ms);
        Engine& e = start();
        frames(1);
        REQUIRE(e.input().simulate("key:right", 1).ok());
        const double from = e.state().time;
        const float x = player_x();
        const auto begin = std::chrono::steady_clock::now();
        while (std::chrono::steady_clock::now() - begin < std::chrono::milliseconds(400)) {
            frames(1);
            std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms));
        }
        const double game_time = e.state().time - from;
        // Speed per game second is the same whatever the frame rate is.
        CHECK(player_x() - x == doctest::Approx(60.0 * game_time).epsilon(0.02));
        // Not faster than real time. Not a lower limit: a busy test machine may drop steps.
        CHECK(game_time <= std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count() + 0.05);
        CHECK(game_time > 0.0);
        engine.reset();
    }
}

TEST_CASE_FIXTURE(Fixture, "systems run in their phase, and own components work in scenes") {
    std::vector<std::string> order;
    dir.write(
        "main.json",
        R"({"version": 1, "entities": [{"name": "player", "components": {"Transform": {}, "Counter": {"value": 5}}}]})");
    Engine& e = start({.one_step_per_frame = true}, [&](Engine& engine) {
        engine.components().add<Counter>("Counter").field("value", &Counter::value);
        engine.add_system(StepPhase::AfterPhysics, "after", [&](Registry&, float) { order.push_back("after"); });
        engine.add_system(StepPhase::BeforeScripts, "scripts", [&](Registry& r, float dt) {
            order.push_back("scripts");
            CHECK(dt == doctest::Approx(1.0 / 60.0));
            r.view<Counter>().each([](Counter& c) { ++c.value; });
        });
        engine.add_system(StepPhase::BeforePhysics, "physics", [&](Registry&, float) { order.push_back("physics"); });
    });
    frames(3);
    CHECK(e.registry().get<Counter>(find_by_name(e.registry(), "player")).value == 8);
    CHECK(std::vector(order.begin(), order.begin() + 3) == std::vector<std::string>{"scripts", "physics", "after"});
    bool profiled = false;
    for (const ProfileEntry& entry : Profiler::instance().last_frame().entries)
        profiled |= entry.name == "after";
    CHECK(profiled);

    e.set_paused(true);
    frames(5);
    CHECK(order.size() == 9);
    const double time = e.state().time;
    e.step_once();
    frames(3);
    CHECK(order.size() == 12);
    CHECK(e.state().time == doctest::Approx(time + 1.0 / 60.0));
    CHECK(e.state().paused);
}

TEST_CASE_FIXTURE(Fixture, "a pause started by a script loses no contact") {
    dir.write("main.json", R"({"version": 1, "entities": [
        {"name": "player", "components": {"Transform": {}, "RigidBody": {}, "Collider": {}, "Script": {"script": "scripts/player"}}},
        {"components": {"Transform": {}, "Collider": {"sensor": true}}}]})");
    dir.write("player.lua", R"(local P = { runs_when_paused = true }
        function P:on_start() maze.scene.set_paused(true); self.steps = 0; maze.state.hits = 0 end
        function P:on_update()
            self.steps = self.steps + 1
            if self.steps == 10 then maze.scene.set_paused(false) end
            if self.steps == 20 then maze.log.info("hits " .. maze.state.hits) end
        end
        function P:on_contact_begin() maze.state.hits = maze.state.hits + 1 end
        return P)");
    Engine& e = start_fixed();
    frames(25);
    CHECK(e.scripts().error_count() == 0);
    CHECK(logged("hits 1"));
}

TEST_CASE_FIXTURE(Fixture, "scene switch from a script") {
    script(R"(if maze.time.now() > 0.05 then maze.scene.set_paused(true); maze.scene.load("scenes/other") end)");
    Engine& e = start_fixed();
    for (int i = 0; i < 500 && e.scenes().current() != AssetId("scenes/other"); ++i) {
        frames(1);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(e.scenes().current() == AssetId("scenes/other"));
    CHECK(e.registry().size() == 1);
    CHECK_FALSE(e.state().paused);  // a new scene ends the pause
    CHECK(e.state().time < 0.05);
}

TEST_CASE_FIXTURE(Fixture, "a replay across a scene switch is the same in every run") {
    // The second scene needs many files, and its player uses a prefab that is not preloaded.
    std::string manifest = R"({"version": 1, "assets": [
        {"id": "scenes/main", "type": "scene", "path": "main.json"},
        {"id": "scenes/other", "type": "scene", "path": "other.json"},
        {"id": "prefabs/shot", "type": "prefab", "path": "shot.json"},
        {"id": "maps/late", "type": "animation", "path": "late.json"},
        {"id": "scripts/player", "type": "script", "path": "player.lua"})";
    std::string preload;
    for (int i = 0; i < 40; ++i) {
        const std::string name = "sheet" + std::to_string(i);
        manifest += R"(, {"id": ")" + name + R"(", "type": "animation", "path": ")" + name + R"(.json"})";
        preload += (i ? ", \"" : "\"") + name + "\"";
        dir.write(name + ".json",
                  R"({"version": 1, "frame_size": [1, 1], "columns": 1, "clips": {"a": {"frames": [0]}}})");
    }
    dir.write("assets.json", manifest + "]}");
    dir.write(
        "late.json",
        R"({"version": 1, "frame_size": [8, 8], "columns": 4, "clips": {"a": {"frames": [0, 1, 2], "fps": 30, "loop": false}}})");
    dir.write("shot.json", R"({"version": 1, "name": "shot", "components": {"Transform": {}, "Sprite": {},
        "SpriteAnimation": {"animation": "maps/late", "clip": "a"}, "RigidBody": {"velocity": [30, 0]}, "Collider": {"sensor": true}}})");
    const std::string entities = R"("entities": [{"name": "player", "components": {"Transform": {"position": [100, 50]},
        "RigidBody": {}, "Collider": {"size": [20, 20]}, "Script": {"script": "scripts/player"}}}]})";
    dir.write("main.json", R"({"version": 1, )" + entities);
    dir.write("other.json", R"({"version": 1, "preload": [)" + preload + "], " + entities);
    script(R"(
        if maze.input.pressed("fire") then
            if maze.scene.current() == "scenes/main" then maze.scene.load("scenes/other")
            else maze.spawn("prefabs/shot", { x = 0, y = 0 }) end
        end)");

    const auto play = [&](unsigned workers) {
        Engine& e = start({.one_step_per_frame = true, .worker_threads = workers});
        CHECK(e.jobs().thread_count() == workers);
        std::string trace;
        for (int frame = 0; frame < 60; ++frame) {
            if (frame == 5) CHECK(e.input().simulate("key:right", 1).ok());
            if (frame == 10 || frame == 25) CHECK(e.input().simulate("key:space", 1).ok());
            if (frame == 12 || frame == 27) CHECK(e.input().simulate("key:space", 0).ok());
            frames(1);
            if (frame == 10) CHECK(e.scenes().current() == AssetId("scenes/main"));
            if (frame == 11) CHECK(e.scenes().current() == AssetId("scenes/other"));
            trace += e.scenes().current().str() + e.scenes().save_document().dump() + "\n";
        }
        CHECK(e.scripts().error_count() == 0);
        CHECK(find_by_name(e.registry(), "shot"));
        engine.reset();
        return trace;
    };
    const std::string expected = play(1);
    CHECK(expected.find("[16.0,0.0,8.0,8.0]") != std::string::npos);  // the late animation reached its last frame
    for (unsigned workers : {1u, 1u, 4u, 4u, 8u})
        CHECK((play(workers) == expected));
}

TEST_CASE_FIXTURE(Fixture, "a load that fails does not block fixed steps") {
    dir.write("other.json", "{ broken");
    script(R"(if maze.input.pressed("fire") then maze.scene.load("scenes/other") end)");
    Engine& e = start_fixed();
    REQUIRE(e.input().simulate("key:space", 1).ok());
    frames(5);
    CHECK_FALSE(e.scenes().loading());
    CHECK(e.scenes().current() == AssetId("scenes/main"));
    e.scenes().request(AssetId("scenes/unknown"));
    frames(2);
    CHECK_FALSE(e.scenes().loading());
    CHECK(e.frame_count() == 7);
}

TEST_CASE_FIXTURE(Fixture, "edit mode, play and stop") {
    project(R"(, "startup_script": "scripts/startup", "physics": {"gravity": [0, 10]})");
    script(R"(maze.physics.set_gravity(1, 2)
        if maze.input.pressed("fire") then maze.log.info("started " .. maze.state.started); self.entity:destroy() end)");
    Engine& e = start_fixed(EngineMode::Edit);
    CHECK(e.mode() == EngineMode::Edit);
    REQUIRE(e.input().simulate("key:right", 1).ok());
    frames(20);
    CHECK(player_x() == 100);  // nothing moves
    e.registry().get<Transform>(find_by_name(e.registry(), "player")).position.x = 30;  // an edit that is not saved
    const Json before = e.scenes().save_document();

    for (int round = 0; round < 2; ++round) {
        REQUIRE(e.play().ok());
        CHECK(e.mode() == EngineMode::Play);
        CHECK(player_x() == 30);
        REQUIRE(e.input().simulate("key:right", 1).ok());
        frames(20);
        CHECK(player_x() > 40);
        CHECK(e.physics().gravity() == Vec2{1, 2});
        REQUIRE(e.input().simulate("key:space", 1).ok());
        frames(3);
        CHECK(e.registry().size() == 0);
        CHECK(e.scripts().error_count() == 0);
        REQUIRE(e.stop().ok());
        CHECK(e.mode() == EngineMode::Edit);
        CHECK(e.scenes().save_document() == before);
        CHECK(e.scenes().current() == AssetId("scenes/main"));
        CHECK(e.physics().gravity() == Vec2{0, 10});
        frames(2);
        CHECK(e.scenes().save_document() == before);
    }
    CHECK(logged("started 1"));
    CHECK_FALSE(logged("started 2"));  // every play starts with a new Lua state
}

TEST_CASE_FIXTURE(Fixture, "play fails cleanly when the startup script is broken") {
    project(R"(, "startup_script": "scripts/startup")");
    dir.write("startup.lua", "error('no')");
    Engine& e = start_fixed(EngineMode::Edit);
    CHECK_FALSE(e.play().ok());
    CHECK(e.mode() == EngineMode::Edit);
    CHECK(player_x() == 100);
    frames(2);
}

TEST_CASE_FIXTURE(Fixture, "a changed script is used while the game runs") {
    Engine& e = start_fixed();
    frames(2);
    script(R"(maze.log.info("the new script runs"))");
    std::filesystem::last_write_time(dir / "player.lua",
                                     std::filesystem::file_time_type::clock::now() + std::chrono::seconds(5));
    for (int i = 0; i < 400 && !logged("the new script runs"); ++i) {
        frames(1);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(logged("the new script runs"));
    CHECK(e.scripts().error_count() == 0);
}

TEST_CASE_FIXTURE(Fixture, "drawing hooks and screenshots") {
    Engine& e = start_fixed();
    Result<std::unique_ptr<RenderTarget>> target = e.renderer().create_target(200, 100);
    REQUIRE(target.ok());
    int overlays = 0;
    e.set_overlay([&] { ++overlays; });
    e.set_scene_target(target.value().get());
    e.state().show_colliders = true;
    frames(2);
    CHECK(overlays == 2);
    e.set_scene_target(nullptr);
    e.set_overlay({});
    e.state().show_colliders = false;

    const auto pixel = [&](int x, int y) {
        e.request_screenshot(dir / "shot.png");
        frames(1);
        const Bytes file = read_bytes(dir / "shot.png").value();
        const Image image = decode_image(file.data(), file.size()).value();
        CHECK(image.width == 200);
        const std::size_t i = static_cast<std::size_t>(y * image.width + x) * 4;
        return Color{image.rgba[i], image.rgba[i + 1], image.rgba[i + 2], 255};
    };
    CHECK(pixel(100, 50) == Color{255, 0, 0, 255});
    CHECK(pixel(5, 5) == Color{0, 0, 0, 255});
    CameraView view;
    view.center = {195, 95};  // the corner of the screen shows what is at 95, 45
    view.viewport = {200, 100};
    e.set_view_override(view);
    CHECK(pixel(5, 5) == Color{255, 0, 0, 255});
    e.set_view_override({});
    CHECK(pixel(5, 5) == Color{0, 0, 0, 255});
}

TEST_CASE_FIXTURE(Fixture, "quit") {
    script("if maze.input.pressed('fire') then maze.quit() end");
    Engine& e = start_fixed();
    frames(2);
    REQUIRE(e.input().simulate("pad:south", 1).ok());
    CHECK_FALSE(e.frame());
    engine.reset();
    Engine& again = start_fixed();
    again.quit();
    CHECK_FALSE(again.frame());
}

TEST_CASE_FIXTURE(Fixture, "a close event that the hook hides has no effect") {
    Engine& e = start_fixed();
    bool hide = true;
    int seen = 0;
    e.set_event_hook([&](const SDL_Event& event) {
        const bool close = event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED;
        seen += close;
        return close && hide;
    });
    const auto send = [&](Uint32 type) {
        SDL_Event event{};
        event.type = type;
        if (type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) event.window.windowID = SDL_GetWindowID(e.window().native());
        REQUIRE(SDL_PushEvent(&event));
    };
    for (const Uint32 type : {SDL_EVENT_QUIT, SDL_EVENT_WINDOW_CLOSE_REQUESTED}) {
        send(type);
        frames(3);  // each one checks that frame() returns true
    }
    CHECK(seen == 2);
    hide = false;
    send(SDL_EVENT_WINDOW_CLOSE_REQUESTED);
    CHECK_FALSE(e.frame());
}

TEST_CASE_FIXTURE(Fixture, "profiler scopes of a step are not doubled") {
    start_fixed();
    frames(2);
    for (const char* name : {"physics", "audio"}) {
        int count = 0;
        for (const ProfileEntry& entry : Profiler::instance().last_frame().entries)
            count += entry.name == name;
        CAPTURE(name);
        CHECK(count == 1);
    }
}

TEST_CASE_FIXTURE(Fixture, "a broken project is an error") {
    const auto fails = [&] { return !Engine::create({.project_dir = dir.path(), .hidden_window = true}).ok(); };
    CHECK_FALSE(fails());
    CHECK_FALSE(Engine::create({.project_dir = dir / "nothing", .hidden_window = true}).ok());
    CHECK_FALSE(
        Engine::create({.project_dir = dir.path(), .hidden_window = true, .start_scene = AssetId("scenes/none")}).ok());
    project(R"(, "assets": "../assets.json")");
    CHECK(fails());
    project("");
    dir.write("main.json", R"({"version": 1, "entities": [{"components": {"Nothing": {}}}]})");
    CHECK(fails());
}

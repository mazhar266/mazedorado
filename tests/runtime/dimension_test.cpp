// 2D and 3D scenes in one engine. The 3D modules are replaced by a recorder, so this also runs without them.
#include <SDL3/SDL.h>

#include "game.hpp"
#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/physics2d/physics_world.hpp"
#include "maze/platform/input.hpp"
#include "maze/platform/window.hpp"
#include "maze/runtime/engine.hpp"
#include "maze/runtime/player.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"

using namespace maze;

namespace {

struct Eye {
    float fov = 60.0f;
};

struct Record {
    std::vector<std::string> calls;
    std::optional<View3D> view;
    bool show_colliders = false;
    int resets = 0;
};

struct FakeWorld : World3D {
    Record& record;
    Registry& registry;
    FakeWorld(Record& r, Registry& reg) : record(r), registry(reg) {}
    void reset() override { ++record.resets; }
    void step_physics(float) override { record.calls.push_back("physics"); }
    void dispatch_contacts(ScriptSystem&) override { record.calls.push_back("contacts"); }
    void step_animations(float) override { record.calls.push_back("animations"); }
    void dispatch_animations(ScriptSystem&) override { record.calls.push_back("finished"); }
    std::optional<View3D> camera_view(Vec2 viewport, float alpha) const override {
        const Entity e = registry.view<Eye>().first();
        if (!e) return std::nullopt;
        return View3D::perspective(interpolated_pose(registry, e, alpha), registry.get<Eye>(e).fov, 0.1f, viewport);
    }
    void draw(const Draw3D& draw) override {
        record.calls.push_back("draw");
        record.view = draw.view;
        record.show_colliders = draw.show_colliders;
    }
};

struct FakeGraphics : Graphics3D {
    Record& record;
    std::unique_ptr<Renderer2D> renderer;
    explicit FakeGraphics(Record& r) : record(r) {}
    Renderer2D& renderer_2d() override { return *renderer; }
    void register_components(ComponentRegistry& components) override {
        components.add<Eye>("Eye").field("fov", &Eye::fov).only_in(Dimension::Three);
    }
    void register_assets(AssetManager&) override { record.calls.push_back("assets"); }
    Result<std::unique_ptr<World3D>> create_world(const World3DServices& services) override {
        CHECK(services.project.gravity_3d == Vec3{0, -5, 0});
        return std::unique_ptr<World3D>(std::make_unique<FakeWorld>(record, services.registry));
    }
};

struct Fixture : Game {
    Record record;
    std::unique_ptr<Engine> engine;

    Fixture() {
        REQUIRE(log::configure({.console = false}).ok());
        project_3d();
        dir.write("other.json", R"({"version": 2, "dimension": "3d", "entities": [
            {"name": "base", "id": "base", "components": {"Transform": {"position": [0, 1, 0], "rotation": [0, 90, 0]}}},
            {"name": "eye", "parent": "base", "components": {"Transform": {"position": [0, 0, 5]}, "Eye": {}}},
            {"name": "label", "components": {"Transform": {"position": [50, 50]},
                "Shape": {"size": [20, 20], "color": [0, 255, 0], "space": "screen"}}}]})");
    }
    void project_3d() const {
        dir.write("project.json", R"({"version": 2, "dimension": "3d", "name": "Test", "id": "test",
            "start_scene": "scenes/main", "window": {"width": 200, "height": 100},
            "input": {"axes": {"move_x": {"positive": ["key:right"]}}}, "physics_3d": {"gravity": [0, -5, 0]}})");
    }
    EngineConfig config(EngineMode mode = EngineMode::Play) {
        EngineConfig c;
        c.project_dir = dir.path();
        c.hidden_window = true;
        c.one_step_per_frame = true;
        c.mode = mode;
        c.graphics_3d = [this](const Graphics3DConfig& g) -> Result<std::unique_ptr<Graphics3D>> {
            CHECK(g.hidden_window);
            auto graphics = std::make_unique<FakeGraphics>(record);
            Result<std::unique_ptr<Renderer2D>> renderer = create_renderer(g.window, g.renderer);
            if (!renderer) return Error{renderer.error()};
            graphics->renderer = std::move(renderer).value();
            return std::unique_ptr<Graphics3D>(std::move(graphics));
        };
        return c;
    }
    Engine& start(const EngineConfig& c) {
        Result<std::unique_ptr<Engine>> r = Engine::create(c);
        REQUIRE_MESSAGE(r.ok(), (r.ok() ? "" : r.error()));
        engine = std::move(r).value();
        return *engine;
    }
};

}  // namespace

TEST_CASE_FIXTURE(Fixture, "each scene decides which world runs") {
    Engine& e = start(config());
    CHECK(record.calls == std::vector<std::string>{"assets"});
    record.calls.clear();
    REQUIRE(e.input().simulate("key:right", 1).ok());
    for (int i = 0; i < 60; ++i)
        e.frame();
    CHECK(record.calls.empty());  // a 2D scene: Box2D moves the player
    CHECK(e.registry().get<Transform>(find_by_name(e.registry(), "player")).position.x == doctest::Approx(160));
    CHECK_FALSE(e.state().view_3d);

    for (const auto phase : {StepPhase::BeforeScripts, StepPhase::BeforePhysics, StepPhase::AfterPhysics}) {
        const char* names[] = {"before scripts", "before physics", "after physics"};
        e.add_system(phase, names[static_cast<int>(phase)],
                     [this, name = names[static_cast<int>(phase)]](Registry&, float) { record.calls.push_back(name); });
    }
    e.scenes().request(AssetId("scenes/other"));
    e.frame();
    CHECK(record.calls == std::vector<std::string>{"before scripts", "before physics", "physics", "contacts",
                                                   "after physics", "animations", "finished", "draw"});
    REQUIRE(record.view);
    CHECK(record.view->position.x == doctest::Approx(5));  // the eye turns with its parent
    CHECK(record.view->position.y == doctest::Approx(1));
    CHECK(record.view->viewport == Vec2{200, 100});
    REQUIRE(e.state().view_3d);
    CHECK(e.state().view_3d->position == record.view->position);
    CHECK(e.state().view.world_to_screen({50, 50}) == Vec2{50, 50});

    // Paused: the picture stays, time does not go on.
    record.calls.clear();
    e.set_paused(true);
    e.frame();
    CHECK(record.calls == std::vector<std::string>{"draw"});
    e.set_paused(false);

    e.scenes().request(AssetId("scenes/main"));
    e.frame();
    record.calls.clear();
    e.frame();
    CHECK(record.calls == std::vector<std::string>{"before scripts", "before physics", "after physics"});
}

TEST_CASE_FIXTURE(Fixture, "2D elements lie on top of the 3D picture, in screen units") {
    EngineConfig c = config();
    c.start_scene = AssetId("scenes/other");
    Engine& e = start(c);
    e.state().show_colliders = true;
    e.request_screenshot(dir / "shot.png");
    e.frame();
    CHECK(record.show_colliders);
    const std::string file = dir.read("shot.png");
    const Result<Image> image = decode_image(reinterpret_cast<const std::byte*>(file.data()), file.size());
    REQUIRE(image.ok());
    const Image& picture = image.value();
    const auto x = static_cast<std::size_t>(picture.width / 4), y = static_cast<std::size_t>(picture.height / 2);
    CHECK(picture.rgba[(y * static_cast<std::size_t>(picture.width) + x) * 4 + 1] == 255);

    const View3D mine = View3D::perspective({{1, 2, 3}, {}, {1, 1, 1}}, 45, 0.1f, {200, 100});
    e.set_view_override_3d(mine);
    e.frame();
    CHECK(record.view->position == Vec3{1, 2, 3});
}

TEST_CASE_FIXTURE(Fixture, "the screen fills the window when the project wants it") {
    std::string text = dir.read("project.json");
    text.replace(text.find("\"height\": 100"), 13, "\"height\": 100, \"fit\": \"expand\"");
    dir.write("project.json", text);
    dir.write("player.lua", R"(
        local Player = { runs_when_paused = true }
        function Player:on_start()
            maze.scene.set_paused(true)
            maze.state.width, maze.state.height = maze.camera.screen_size()
            maze.state.changes = 0
            maze.events.on("screen:resized", function(width, height)
                local w, h = maze.camera.screen_size()
                assert(w == width and h == height)
                maze.state.width, maze.state.height = w, h
                maze.state.changes = maze.state.changes + 1
            end, self.entity)
        end
        function Player:on_update()
            maze.scene.set_paused(true)
            maze.input.capture_mouse(maze.state.changes == 1 and maze.state.width == 200 and maze.state.height == 300)
        end
        return Player)");
    dir.write("other.json", R"({"version": 2, "dimension": "3d", "entities": [
        {"name": "eye", "components": {"Transform": {}, "Eye": {}}},
        {"name": "player", "components": {"Script": {"script": "scripts/player"}}},
        {"name": "label", "components": {"Transform": {"position": [190, 90]},
            "Shape": {"size": [20, 20], "color": [0, 255, 0], "space": "screen", "anchor": [1, 1]}}}]})");
    EngineConfig c = config();
    c.start_scene = AssetId("scenes/other");
    c.window_size = Vec2{400, 100};
    Engine& e = start(c);
    const auto corner = [&] {
        e.request_screenshot(dir / "shot.png");
        e.frame();
        const std::string file = dir.read("shot.png");
        const Image picture = decode_image(reinterpret_cast<const std::byte*>(file.data()), file.size()).value();
        return picture.rgba[picture.rgba.size() - 4 * 5 + 1];
    };
    CHECK(corner() == 255);
    CHECK(record.view->viewport == Vec2{400, 100});
    CHECK(e.state().view.viewport == Vec2{400, 100});
    SDL_Event move = {};
    move.type = SDL_EVENT_MOUSE_MOTION;
    move.motion.x = 390;
    move.motion.y = 50;
    SDL_PushEvent(&move);
    e.frame();
    CHECK(e.input().mouse() == Vec2{390, 50});
    CHECK_FALSE(e.input().mouse_captured());

    // Another shape while the game runs: scripts hear of it once, also in a pause.
    REQUIRE(SDL_SetWindowSize(e.window().native(), 100, 150));
    CHECK(corner() == 255);
    CHECK(record.view->viewport == Vec2{200, 300});
    e.frame();
    CHECK(e.state().view.viewport == Vec2{200, 300});
    CHECK(e.input().mouse_captured());
    e.frame();
    CHECK(e.input().mouse_captured());
    CHECK(e.scripts().error_count() == 0);

    // The editor gives the game the size from the project.
    engine.reset();
    c.mode = EngineMode::Edit;
    CHECK(start(c).renderer().virtual_size() == Vec2{200, 100});
}

TEST_CASE_FIXTURE(Fixture, "edit, play and stop in a 3D scene") {
    EngineConfig c = config(EngineMode::Edit);
    c.start_scene = AssetId("scenes/other");
    Engine& e = start(c);
    record.calls.clear();
    e.frame();
    CHECK(record.calls == std::vector<std::string>{"draw"});
    const Json before = e.scenes().save_document();
    REQUIRE(e.play().ok());
    CHECK(record.resets == 1);
    e.registry().destroy(find_by_name(e.registry(), "base"));
    CHECK_FALSE(find_by_name(e.registry(), "eye"));
    e.frame();
    CHECK_FALSE(record.view);  // no camera is not an error
    REQUIRE(e.stop().ok());
    CHECK(e.scenes().save_document() == before);
    CHECK(e.scenes().dimension() == Dimension::Three);
}

TEST_CASE_FIXTURE(Fixture, "a computer without 3D gives an error, not a crash") {
    EngineConfig c = config();
    c.graphics_3d = [](const Graphics3DConfig&) -> Result<std::unique_ptr<Graphics3D>> {
        return Error{"no graphics card"};
    };
    CHECK(Engine::create(c).error() == "the project is 3D, and 3D graphics could not be started: no graphics card");
}

TEST_CASE_FIXTURE(Fixture, "a 3D scene in a 2D project") {
    project("");
    Engine& e = start(config());
    CHECK(record.calls.empty());
    CHECK(e.world_3d() == nullptr);
    CHECK(e.components().find("Eye") == nullptr);
    e.scenes().request(AssetId("scenes/other"));
    e.frame();
    CHECK(logged("the scene is 3D, but the project is not"));
    CHECK(e.scenes().current() == AssetId("scenes/main"));
    engine.reset();
    CHECK(run_player({path_to_utf8(dir.path()), "--hidden", "--frames", "2", "--scene", "scenes/other"}) == 1);
}

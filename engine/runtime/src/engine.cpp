#include "maze/runtime/engine.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <unordered_set>
#include <utility>
#include <vector>

#include "loading_picture.hpp"
#include "maze/assets/asset_manager.hpp"
#include "maze/audio/audio.hpp"
#include "maze/core/event_bus.hpp"
#include "maze/core/jobs.hpp"
#include "maze/core/log.hpp"
#include "maze/core/path.hpp"
#include "maze/core/profiler.hpp"
#include "maze/core/time.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/physics2d/physics_world.hpp"
#include "maze/platform/files.hpp"
#include "maze/platform/input.hpp"
#include "maze/platform/save_store.hpp"
#include "maze/platform/window.hpp"
#include "maze/render2d/animation.hpp"
#include "maze/render2d/components.hpp"
#include "maze/render2d/default_font.hpp"
#include "maze/render2d/scene_renderer.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"

namespace maze {
namespace {

struct System {
    StepPhase phase;
    std::string name;
    std::function<void(Registry&, float)> run;
};

struct SceneCopy {
    Json document;
    AssetId id;
    bool show_colliders = false;
};

Result<void> set_window_icon(Window& window, const Project& project) {
    const Result<std::filesystem::path> file = join_inside(project.dir, project.icon);
    if (!file) return Error{file.error()};
    const Result<Bytes> data = read_bytes(file.value());
    if (!data) return Error{data.error()};
    const Result<Image> image = decode_image(data.value().data(), data.value().size());
    if (!image) return Error{image.error()};
    window.set_icon(image.value().rgba, image.value().width, image.value().height);
    return {};
}

}  // namespace

struct Engine::Impl {
    Project project;
    EngineMode mode = EngineMode::Edit;
    bool one_step_per_frame = false;
    // Full screen as scripts see it (state.fullscreen) and the window. They follow each other, except when the window
    // belongs to the editor or is hidden: then scripts only change the value.
    bool window_follows = false;
    bool fullscreen_asked = false;  // what the window was told last
    bool fullscreen_seen = false;  // what it said last
    std::uint64_t draw_every = 1, draw_from = UINT64_MAX;

    // Destroyed from the last to the first: what uses a service goes before the service.
    EventBus events;
    std::unique_ptr<JobSystem> jobs;
    std::unique_ptr<Window> window;
    std::unique_ptr<Input> input;
    std::unique_ptr<Graphics3D> graphics_3d;  // in 3D projects; otherwise sdl_renderer
    std::unique_ptr<Renderer2D> sdl_renderer;
    Renderer2D* renderer = nullptr;  // the one of the two that is used
    std::unique_ptr<Font> default_font;  // in 3D projects
    std::unique_ptr<AudioSystem> audio;
    std::unique_ptr<AssetManager> assets;
    ComponentRegistry components;
    std::unique_ptr<SaveStore> saves;
    RuntimeState state;
    std::unique_ptr<SceneManager> scenes;
    std::unique_ptr<PhysicsWorld> physics;
    std::unique_ptr<World3D> world_3d;
    std::unique_ptr<ScriptSystem> scripts;
    Subscription on_unloading;
    Subscription on_loaded;

    std::vector<std::unique_ptr<System>> systems;  // pointers: the profiler keeps the names during a frame
    FixedTimestep timestep;
    Clock clock;
    bool first_frame = true;
    bool quit = false;
    bool closed = false;  // while the first scene was loading: there is nothing to run
    bool step_requested = false;
    std::uint64_t frames = 0;
    std::unordered_set<Entity> without_font;  // texts that were reported; a new scene starts again
    std::optional<SceneCopy> copy;  // what stop() brings back

    double fps_seconds = 0.0;
    int fps_frames = 0;

    std::function<bool(const SDL_Event&)> event_hook;
    std::function<void()> overlay;
    RenderTarget* scene_target = nullptr;
    std::optional<CameraView> view_override;
    std::optional<View3D> view_override_3d;
    std::filesystem::path screenshot;

    Registry& registry() { return scenes->registry(); }
    bool in_3d() const { return world_3d && scenes->dimension() == Dimension::Three; }

    // Can this project run scenes of that kind? Whether the computer can do 3D is known since Engine::create.
    Result<void> check_dimension(Dimension dimension) const {
        if (dimension == Dimension::Two || world_3d) return {};
        return Error{"the scene is 3D, but the project is not: project.json needs \"version\": 2 and "
                     "\"dimension\": \"3d\""};
    }

    // For scripts: the view after the last step.
    void update_views() {
        const Vec2 size = renderer->virtual_size();
        state.view = scene_view(size, 1.0f);
        state.view_3d = in_3d() ? world_3d->camera_view(size, 1.0f) : std::nullopt;
        std::optional<AudioListener> ears;
        if (state.view_3d) ears = {state.view_3d->position, state.view_3d->view.row(0).xyz()};
        audio->set_listener(ears);
    }

    // How much larger the screen is than project.json says, see ScreenFit::Expand. The editor's target never is.
    Vec2 more_screen() const {
        if (scene_target || project.window.fit == ScreenFit::Bars) return {};
        return renderer->virtual_size() -
               Vec2{static_cast<float>(project.window.width), static_cast<float>(project.window.height)};
    }

    // The 2D camera. In 3D scenes there is none, and 2D elements are placed in screen units.
    CameraView scene_view(Vec2 viewport, float alpha) {
        if (!in_3d()) return active_camera_view(registry(), viewport, alpha);
        CameraView view;
        view.viewport = viewport;
        view.center = viewport * 0.5f;
        return view;
    }

    void scene_loaded() {
        without_font.clear();
        state.time = 0.0;
        state.paused = false;
        timestep.reset();
        // The camera starts at its target instead of sliding there. In edit mode nothing in the scene may move.
        if (mode == EngineMode::Play && !in_3d()) update_cameras(registry(), renderer->virtual_size(), 1e6f);
        update_views();
    }

    // Puts everything that scripts can change outside the scene back to the project's values.
    void reset_game() {
        registry().clear();
        audio->stop_effects();
        audio->stop_music();
        audio->set_master_volume(project.audio.master_volume);
        audio->set_bus_volume(AudioBus::Sfx, project.audio.sfx_volume);
        audio->set_bus_volume(AudioBus::Music, project.audio.music_volume);
        physics->set_gravity(project.physics.gravity);
        if (world_3d) world_3d->reset();
        scripts->reset();
        input->clear();
        if (!window_follows) state.fullscreen = project.window.fullscreen;
        state.paused = false;
        state.time = 0.0;
        step_requested = false;
    }

    Result<void> run_startup() {
        if (project.startup_script.empty()) return {};
        return scripts->run_startup(project.startup_script);
    }

    void run_systems(StepPhase phase, float dt) {
        for (std::size_t i = 0; i < systems.size(); ++i) {
            if (systems[i]->phase != phase) continue;
            MAZE_PROFILE_SCOPE(systems[i]->name.c_str());
            systems[i]->run(registry(), dt);
        }
    }

    // How long loading takes must not change the game when every frame is one step: a replay of the input would
    // give another result each time. So everything that was requested is waited for.
    void update_scene() {
        if (!one_step_per_frame) {
            scenes->update();
            return;
        }
        assets->wait_all();
        // A request loads the scene file first and then what the scene needs. It ends when loading fails.
        while (scenes->loading() && !scenes->update())
            assets->wait_all();
    }

    // The order is documented in docs/architecture.md.
    void step() {
        MAZE_PROFILE_SCOPE("step");
        const float dt = static_cast<float>(timestep.step());
        update_scene();
        input->begin_step();
        if (mode != EngineMode::Play) return;

        // A script that starts or ends the pause does so from the next step on, but no contact may get lost:
        // physics does not run once the pause began.
        const bool paused = state.paused;
        if (!paused) {
            store_previous_transforms(registry());
            run_systems(StepPhase::BeforeScripts, dt);
        }
        {
            MAZE_PROFILE_SCOPE("scripts");
            scripts->update(dt);
        }
        const bool moved_bodies = !paused && !state.paused;
        if (moved_bodies) {
            registry().flush_destroyed();
            run_systems(StepPhase::BeforePhysics, dt);
            const bool is_3d = in_3d();  // stays the same during a step
            if (is_3d)
                world_3d->step_physics(dt);
            else
                physics->step(dt);
            {
                MAZE_PROFILE_SCOPE("contacts");
                if (is_3d)
                    world_3d->dispatch_contacts(*scripts);
                else
                    scripts->dispatch_contacts(physics->contacts());
            }
            run_systems(StepPhase::AfterPhysics, dt);
            MAZE_PROFILE_SCOPE("animations");
            const std::vector<AnimationFinished> finished = update_animations(registry(), *assets, dt);
            if (is_3d) world_3d->step_animations(dt);
            scripts->dispatch_animations(finished);
            if (is_3d) world_3d->dispatch_animations(*scripts);
        }
        {
            MAZE_PROFILE_SCOPE("late scripts");
            scripts->late_update(dt);
        }
        if (moved_bodies && in_3d()) world_3d->finish_step();
        if (!paused) {
            if (!in_3d()) update_cameras(registry(), renderer->virtual_size(), dt);
            state.time += timestep.step();
            audio->advance(timestep.step());
        }
        registry().flush_destroyed();
        update_views();
    }

    void run_steps(double seconds) {
        int steps = one_step_per_frame ? 1 : timestep.advance(seconds);
        if (std::exchange(step_requested, false) && state.paused) {
            state.paused = false;
            step();
            state.paused = true;
            steps = std::max(steps, 1) - 1;
        }
        for (int i = 0; i < steps; ++i)
            step();
    }

    void update_mouse_mapping() {
        if (scene_target) return;  // the editor sets its own
        const Rect screen = renderer->screen_rect_in_window();
        if (screen.empty()) return;
        const Vec2 size = renderer->virtual_size();
        input->set_mouse_mapping({screen.x, screen.y}, {size.x / screen.w, size.y / screen.h});
        if (size != state.view.viewport) update_views();  // the window has another shape since the last picture
    }

    // The player, the system or a key of Window can change it, too.
    void read_window_state() {
        state.focused = window->focused();
        if (!window_follows || window->fullscreen() == fullscreen_seen) return;
        fullscreen_seen = !fullscreen_seen;
        state.fullscreen = fullscreen_asked = fullscreen_seen;
    }

    void apply_fullscreen() {
        if (!window_follows || state.fullscreen == fullscreen_asked) return;
        const bool done = window->set_fullscreen(state.fullscreen);
        fullscreen_seen = window->fullscreen();
        // On some systems it takes longer: then the answer comes with a later event.
        fullscreen_asked = state.fullscreen = done ? state.fullscreen : fullscreen_seen;
    }

    void limit_frame_rate() const {
        if (one_step_per_frame) return;
        if (graphics_3d) {
            const double limit = graphics_3d->frame_limit();
            const double rest = limit > 0.0 ? 1.0 / limit - clock.elapsed() : 0.0;
            if (rest > 0.0) SDL_DelayPrecise(static_cast<Uint64>(rest * 1e9));
        }
        // Without vsync, or with a hidden window, do not use a whole processor core for thousands of frames.
        if (clock.elapsed() < 0.001) SDL_Delay(1);
    }

    // Drawing is what starts to load assets that are not preloaded, and scripts can notice when a model is there. So a
    // frame that is not drawn asks for the same ones: the pictures and fonts of all components, and every asset of
    // those that can be seen. Other systems load what they use themselves.
    void request_drawn_assets() {
        const auto only_drawn = [](const std::string& type) {
            return type == "texture" || type == "font" || type == "image" || type == "material";
        };
        const std::vector<Entity> entities = registry().entities();
        for (const ComponentInfo* info : components.all()) {
            const FieldInfo* visible = info->find_field("visible");
            std::vector<const FieldInfo*> fields;
            for (const FieldInfo& field : info->fields) {
                const std::string& type = field.options.asset_type;
                if (field.asset_ids && !type.empty() && (visible || only_drawn(type))) fields.push_back(&field);
            }
            if (fields.empty()) continue;
            for (const Entity e : entities) {
                const void* component = info->const_data(registry(), e);
                if (!component || (visible && visible->get(component) == false)) continue;
                for (const FieldInfo* field : fields)
                    for (const AssetId id : field->asset_ids(component))
                        if (!id.empty()) assets->preload(id);
            }
        }
    }

    void report_missing_fonts() {
        registry().view<Text>().each([&](Entity e, const Text& text) {
            if (!text.visible || text.text.empty() || !text.font.empty() || !without_font.insert(e).second) return;
            const Name* name = registry().try_get<Name>(e);
            log::warn("entity \"{}\": a Text without a font is not drawn",
                      name && !name->value.empty() ? name->value : std::format("#{}", e.index));
        });
    }

    void draw() {
        MAZE_PROFILE_SCOPE("draw");
        renderer->begin_frame(project.clear_color);
        Vec2 viewport = renderer->virtual_size();
        if (scene_target) {
            renderer->set_target(scene_target);
            renderer->clear(project.clear_color);
            const Texture& texture = scene_target->texture();
            viewport = {static_cast<float>(texture.width()), static_cast<float>(texture.height())};
        }
        // While nothing moves, show the last step itself.
        const bool moving = mode == EngineMode::Play && !state.paused && !one_step_per_frame;
        const float alpha = moving ? timestep.alpha() : 1.0f;
        const bool is_3d = in_3d();
        if (is_3d) {
            MAZE_PROFILE_SCOPE("draw 3D");
            world_3d->draw({view_override_3d ? view_override_3d : world_3d->camera_view(viewport, alpha), alpha,
                            state.show_colliders});
        }
        const CameraView view = view_override && !is_3d ? *view_override : scene_view(viewport, alpha);
        render_scene(*renderer, *assets, registry(), view, alpha, default_font.get(), more_screen());
        if (!default_font && mode == EngineMode::Play) report_missing_fonts();
        if (state.show_colliders && !is_3d) {
            renderer->set_view(view);
            physics->debug_draw(*renderer);
        }
        if (scene_target) renderer->set_target(nullptr);
        if (overlay) {
            MAZE_PROFILE_SCOPE("overlay");
            renderer->begin_overlay();
            overlay();
        }
        if (!screenshot.empty()) save_screenshot(std::exchange(screenshot, {}));
        MAZE_PROFILE_SCOPE("present");
        renderer->present();
    }

    void save_screenshot(const std::filesystem::path& file) {
        const std::string path = path_to_utf8(file);
        Result<Image> image = renderer->read_pixels();
        Result<void> written = image ? write_png(image.value(), path) : Result<void>(Error{image.error()});
        if (written)
            log::info("screenshot saved as {}", path);
        else
            log::error("screenshot failed: {}", written.error());
    }

    void measure_fps(double seconds) {
        fps_seconds += seconds;
        ++fps_frames;
        if (fps_seconds < 0.25) return;
        state.fps = fps_frames / fps_seconds;
        fps_seconds = 0.0;
        fps_frames = 0;
    }
};

Engine::Engine() : impl_(std::make_unique<Impl>()) {}

Engine::~Engine() {
    if (!impl_->jobs) return;
    // Nothing may react to the end of the program as if it were a scene switch.
    impl_->on_unloading.reset();
    impl_->on_loaded.reset();
}

Result<std::unique_ptr<Engine>> Engine::create(const EngineConfig& config, const std::function<void(Engine&)>& setup) {
    Result<Project> project = Project::load(config.project_dir);
    if (!project) return Error{project.error()};

    std::unique_ptr<Engine> engine(new Engine);
    Impl& e = *engine->impl_;
    e.project = std::move(project).value();
    if (!config.start_scene.empty()) e.project.start_scene = config.start_scene;
    const Project& p = e.project;
    e.one_step_per_frame = config.one_step_per_frame;
    e.draw_every = config.draw_every;
    e.draw_from = config.draw_from;
    e.timestep = FixedTimestep(p.step_hz);
    e.state.step_seconds = e.timestep.step();
    log::info("project \"{}\" in {}", p.name, path_to_utf8(p.dir));

    e.jobs = std::make_unique<JobSystem>(config.worker_threads);
    const Vec2 size = config.window_size.value_or(Vec2{static_cast<float>(p.window.width) * p.window.scale,
                                                       static_cast<float>(p.window.height) * p.window.scale});
    WindowConfig window_config;
    window_config.title = config.window_title.value_or(p.name);
    window_config.width = std::max(1, static_cast<int>(std::lround(size.x)));
    window_config.height = std::max(1, static_cast<int>(std::lround(size.y)));
    window_config.resizable = p.window.resizable;
    e.state.fullscreen = config.fullscreen.value_or(p.window.fullscreen);
    e.window_follows = config.mode == EngineMode::Play && !config.hidden_window;
    window_config.fullscreen = e.state.fullscreen && e.window_follows;
    window_config.hidden = config.hidden_window;
    window_config.app_id = config.mode == EngineMode::Play ? p.organization + "." + p.id : "mazedorado.editor";
    Result<std::unique_ptr<Window>> window = Window::create(window_config);
    if (!window) return Error{window.error()};
    e.window = std::move(window).value();
    if (!p.icon.empty() && config.mode == EngineMode::Play) {
        if (const Result<void> done = set_window_icon(*e.window, p); !done)
            log::warn("project.json: icon: {}", done.error());
    }
    e.fullscreen_asked = e.state.fullscreen;
    e.fullscreen_seen = e.window->fullscreen();
    e.window->set_fullscreen_keys(e.window_follows);

    e.input = std::make_unique<Input>();
    if (Result<void> r = e.input->set_map(p.input); !r) return Error{r.error()};

    // In the editor the game has the size from the project: its window says nothing about that of the player.
    const ScreenFit fit = config.mode == EngineMode::Play ? p.window.fit : ScreenFit::Bars;
    RendererConfig renderer_config{p.window.width, p.window.height, p.window.vsync && !config.one_step_per_frame, fit};
    if (!config.graphics.empty() && p.dimension != Dimension::Three)
        return Error{"graphics settings are only for 3D projects"};
    if (p.dimension == Dimension::Three) {
        const Graphics3DConfig graphics_config{*e.window, *e.jobs, renderer_config, config.hidden_window};
        Result<std::unique_ptr<Graphics3D>> graphics =
            config.graphics_3d ? config.graphics_3d(graphics_config) : create_graphics_3d(graphics_config);
        if (!graphics) return Error{"the project is 3D, and 3D graphics could not be started: " + graphics.error()};
        e.graphics_3d = std::move(graphics).value();
        e.renderer = &e.graphics_3d->renderer_2d();
        Result<std::unique_ptr<Font>> font = e.renderer->create_font(default_font_file());
        if (!font) return Error{font.error()};
        e.default_font = std::move(font).value();
    } else {
        Result<std::unique_ptr<Renderer2D>> renderer = create_renderer(*e.window, renderer_config);
        if (!renderer) return Error{renderer.error()};
        e.sdl_renderer = std::move(renderer).value();
        e.renderer = e.sdl_renderer.get();
    }

    e.audio = AudioSystem::create(p.audio);
    e.assets = std::make_unique<AssetManager>(*e.jobs, e.events);
    register_render_assets(*e.assets, *e.renderer);
    e.audio->register_assets(*e.assets);
    register_script_assets(*e.assets);
    register_scene_assets(*e.assets);
    if (e.graphics_3d) e.graphics_3d->register_assets(*e.assets);

    register_ecs_components(e.components);
    register_render_components(e.components);
    register_physics_components(e.components);
    register_audio_components(e.components);
    register_script_components(e.components);
    if (e.graphics_3d) e.graphics_3d->register_components(e.components);

    std::filesystem::path save_dir;
    if (Result<std::filesystem::path> dir = preference_dir(p.organization, p.id); dir) {
        save_dir = dir.value() / "saves";
    } else {
        std::error_code error;
        save_dir = std::filesystem::temp_directory_path(error) / path_from_utf8(p.organization) / p.id / "saves";
        log::warn("{}; saved games go to {}", dir.error(), path_to_utf8(save_dir));
    }
    e.saves = std::make_unique<SaveStore>(save_dir);

    e.scenes = std::make_unique<SceneManager>(*e.assets, e.components, e.events);
    e.scenes->set_dimension_check([&e](Dimension dimension) { return e.check_dimension(dimension); });
    e.on_unloading = e.events.subscribe<SceneUnloading>([&e](const SceneUnloading&) { e.audio->stop_effects(); });
    e.physics = std::make_unique<PhysicsWorld>(e.registry(), *e.assets, p.physics);
    if (e.graphics_3d) {
        Result<std::unique_ptr<World3D>> world = e.graphics_3d->create_world(
            {e.registry(), *e.assets, *e.jobs, e.events, p, config.graphics, e.audio.get()});
        if (!world) return Error{"the 3D world could not be started: " + world.error()};
        e.world_3d = std::move(world).value();
    }
    ScriptServices script_services{*e.scenes, e.components, *e.assets,   *e.input, *e.physics,
                                   *e.audio,  *e.saves,     *e.renderer, e.events, e.state};
    if (World3D* world = e.world_3d.get()) {
        script_services.physics_3d = world->physics();
        script_services.animations_3d = world->animations();
        script_services.graphics_settings = [world] { return world->graphics_settings(); };
        script_services.set_graphics_settings = [world](const Json& json) {
            return world->set_graphics_settings(json);
        };
        script_services.water_at = [world](Vec3 position) { return world->water_at(position); };
    }
    e.scripts = std::make_unique<ScriptSystem>(std::move(script_services));
    e.on_loaded = e.events.subscribe<SceneLoaded>([&e](const SceneLoaded&) { e.scene_loaded(); });

    if (setup) setup(*engine);

    if (Result<void> r = e.assets->open_manifest(p.dir, p.asset_manifest); !r) return Error{r.error()};
    e.assets->set_hot_reload(config.hot_reload);
    e.mode = config.mode;
    if (e.mode == EngineMode::Play) {
        if (Result<void> r = e.run_startup(); !r) return Error{r.error()};
    }
    AssetManager::Meanwhile meanwhile;
    if (config.loading_picture && e.graphics_3d && e.mode == EngineMode::Play && !config.hidden_window) {
        meanwhile =
            [picture = std::make_shared<LoadingPicture>(*e.renderer, *e.default_font, p.name, *config.loading_picture),
             &e](std::size_t finished, std::size_t left) {
                e.closed = !e.window->keep_alive();
                if (!e.closed) picture->update(finished, left);
                return !e.closed;
            };
    }
    const Result<void> loaded = e.scenes->load_now(p.start_scene, meanwhile);
    if (e.closed) {
        e.window->poll_events(*e.input);  // the wish to close is answered: frame() returns false
        return engine;
    }
    if (!loaded) return Error{loaded.error()};
    return engine;
}

bool Engine::frame() {
    Impl& e = *impl_;
    if (e.closed) return false;
    Profiler& profiler = Profiler::instance();
    profiler.begin_frame();
    // Loading before the first frame does not count as game time.
    const double seconds = std::exchange(e.first_frame, false) ? (e.clock.restart(), 0.0) : e.clock.restart();
    e.measure_fps(seconds);

    e.update_mouse_mapping();
    if (!e.window->poll_events(*e.input, e.event_hook)) e.quit = true;
    e.read_window_state();
    {
        MAZE_PROFILE_SCOPE("assets");
        e.jobs->pump_main();
        e.assets->update();
    }
    e.run_steps(seconds);
    e.apply_fullscreen();
    if (e.mode == EngineMode::Play) e.audio->update(e.registry());
    const bool drawn = (e.draw_every != 0 && e.frames % e.draw_every == 0) || e.frames >= e.draw_from;
    if (drawn || !e.screenshot.empty())
        e.draw();
    else
        e.request_drawn_assets();
    ++e.frames;
    e.limit_frame_rate();
    profiler.end_frame();
    return !e.quit && !e.state.quit;
}

void Engine::run() {
    while (frame()) {}
}

void Engine::quit() { impl_->quit = true; }
std::uint64_t Engine::frame_count() const { return impl_->frames; }

void Engine::add_system(StepPhase phase, std::string name, std::function<void(Registry&, float dt)> system) {
    impl_->systems.push_back(std::make_unique<System>(System{phase, std::move(name), std::move(system)}));
}

EngineMode Engine::mode() const { return impl_->mode; }

Result<void> Engine::play() {
    Impl& e = *impl_;
    if (e.mode == EngineMode::Play) return {};
    e.copy = SceneCopy{e.scenes->save_document(), e.scenes->current(), e.state.show_colliders};
    e.reset_game();
    e.mode = EngineMode::Play;
    Result<void> started = e.run_startup();
    if (started) started = e.scenes->load_document(e.copy->document, e.copy->id);
    if (started) return {};
    if (Result<void> r = stop(); !r) log::error("{}", r.error());
    return started;
}

Result<void> Engine::stop() {
    Impl& e = *impl_;
    if (e.mode == EngineMode::Edit) return {};
    if (!e.copy) return Error{"the game was not started with play()"};
    const SceneCopy copy = *std::exchange(e.copy, std::nullopt);
    e.mode = EngineMode::Edit;
    e.reset_game();
    e.state.show_colliders = copy.show_colliders;
    return e.scenes->load_document(copy.document, copy.id);
}

void Engine::set_paused(bool paused) { impl_->state.paused = paused; }
void Engine::step_once() { impl_->step_requested = true; }

void Engine::set_event_hook(std::function<bool(const SDL_Event&)> hook) { impl_->event_hook = std::move(hook); }
void Engine::set_overlay(std::function<void()> overlay) { impl_->overlay = std::move(overlay); }
void Engine::set_scene_target(RenderTarget* target) { impl_->scene_target = target; }
void Engine::set_view_override(std::optional<CameraView> view) { impl_->view_override = view; }
void Engine::set_view_override_3d(std::optional<View3D> view) { impl_->view_override_3d = view; }
void Engine::request_screenshot(std::filesystem::path file) { impl_->screenshot = std::move(file); }

Project& Engine::project() { return impl_->project; }
Window& Engine::window() { return *impl_->window; }
Input& Engine::input() { return *impl_->input; }
Renderer2D& Engine::renderer() { return *impl_->renderer; }
JobSystem& Engine::jobs() { return *impl_->jobs; }
EventBus& Engine::events() { return impl_->events; }
AssetManager& Engine::assets() { return *impl_->assets; }
ComponentRegistry& Engine::components() { return impl_->components; }
SceneManager& Engine::scenes() { return *impl_->scenes; }
Registry& Engine::registry() { return impl_->scenes->registry(); }
PhysicsWorld& Engine::physics() { return *impl_->physics; }
World3D* Engine::world_3d() { return impl_->world_3d.get(); }
const Font* Engine::default_font() const { return impl_->default_font.get(); }
AudioSystem& Engine::audio() { return *impl_->audio; }
ScriptSystem& Engine::scripts() { return *impl_->scripts; }
RuntimeState& Engine::state() { return impl_->state; }

}  // namespace maze

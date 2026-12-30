#include "maze/runtime/systems3d.hpp"

#include <SDL3/SDL.h>

#ifdef MAZE_ENABLE_3D
#include <cstdlib>
#include <filesystem>
#include <format>
#include <string_view>

#ifdef __GLIBC__
#include <malloc.h>
#endif

#include "maze/animation3d/animation_system.hpp"
#include "maze/animation3d/components.hpp"
#include "maze/assets/asset_manager.hpp"
#include "maze/audio/audio.hpp"
#include "maze/core/event_bus.hpp"
#include "maze/core/log.hpp"
#include "maze/core/path.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/model/model.hpp"
#include "maze/physics3d/components.hpp"
#include "maze/physics3d/physics_world.hpp"
#include "maze/platform/window.hpp"
#include "maze/render3d/camera.hpp"
#include "maze/render3d/components.hpp"
#include "maze/render3d/gpu_renderer_2d.hpp"
#include "maze/render3d/scene_renderer.hpp"
#include "maze/render3d/textures.hpp"
#include "maze/render3d/water.hpp"
#include "maze/render3d/wind.hpp"
#include "maze/runtime/project.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"
#endif

namespace maze {

namespace {

GraphicsInfo sdl_info(const Renderer2D& renderer) {
    GraphicsInfo info;
    auto* sdl = static_cast<SDL_Renderer*>(renderer.native());
    const char* name = sdl ? SDL_GetRendererName(sdl) : nullptr;
    if (!name) return info;
    info.backend = name;
    info.software = info.backend == SDL_SOFTWARE_RENDERER;
    SDL_GetRenderOutputSize(sdl, &info.width, &info.height);
    return info;
}

}  // namespace

#ifdef MAZE_ENABLE_3D

// This file is the only place in the runtime that knows the 3D modules.
namespace {

std::string environment(const char* name) {
    // Not std::getenv: on Windows it does not see what was set through SDL.
    const char* value = SDL_getenv_unsafe(name);
    return value ? value : "";
}

class World final : public World3D {
public:
    // `screen` is null when nothing is shown. `vsync`: false when the program wants none, whatever the settings say.
    World(const World3DServices& services, Renderer2D& target, gpu::SwapChain* screen, bool vsync)
        : on_loaded_(services.events.subscribe<SceneLoaded>([this](const SceneLoaded&) {
              scene_->reset();
              if (graphics_working(target_)) scene_->upload_models(registry_);
          })),
          registry_(services.registry), project_(services.project), fixed_settings_(services.graphics), target_(target),
          screen_(screen), vsync_(vsync),
          physics_(services.registry, services.assets, services.jobs, services.project.gravity_3d),
          animations_(services.registry, services.assets, services.jobs, [](const Registry& registry, Entity e) {
              const MeshRenderer* mesh = registry.try_get<MeshRenderer>(e);
              using Shown = AnimationSystem3D::ShownModel;
              return mesh && mesh->shape == MeshShape::Model ? Shown(mesh->model, mesh->offset) : Shown();
          }) {
        AnimationSurroundings around;
        around.ground = [this](Entity e, Vec3 from, Vec3 to, const std::vector<std::string>& layers) {
            return ground_for(e, from, to, layers);
        };
        around.on_ground = [this](Entity e) -> std::optional<bool> {
            for (; e; e = registry_.parent(e))
                if (const auto* body = registry_.try_get<CharacterController3D>(e)) return body->on_ground;
            return std::nullopt;
        };
        around.velocity = [this](Entity e) -> std::optional<Vec3> {
            // Relative to the ground, and what is left after walls: somebody on a boat stands still.
            for (; e; e = registry_.parent(e))
                if (const auto* body = registry_.try_get<CharacterController3D>(e)) return body->velocity;
            return std::nullopt;
        };
        around.viewer = [this]() -> std::optional<Vec3> {
            const std::optional<View3D> view = active_camera_view_3d(registry_, {16.0f, 9.0f}, 1.0f);
            return view ? std::optional(view->position) : std::nullopt;
        };
        around.wind = [this](Vec3 position) { return wind_at(wind_, position); };
        if (services.audio)
            around.voice = [audio = services.audio](std::uint64_t voice, float ahead) {
                return audio->level(voice, ahead);
            };
        animations_.set_surroundings(std::move(around));
    }

    Result<void> init(gpu::Device& device, const World3DServices& services) {
        Result<std::unique_ptr<SceneRenderer3D>> scene = SceneRenderer3D::create(
            device, services.assets, services.jobs,
            [this](Entity e, float alpha) { return animations_.node_matrices(e, alpha); }, RenderSettings3D{});
        if (!scene) return Error{scene.error()};
        scene_ = std::move(scene).value();
        return set_graphics_settings(project_.graphics_3d);
    }

    void reset() override {
        physics_.set_gravity(project_.gravity_3d);
        if (const Result<void> r = set_graphics_settings(project_.graphics_3d); !r)
            log::error("graphics: {}", r.error());
    }

    Json graphics_settings() const override { return settings_; }
    Result<void> set_graphics_settings(const Json& settings) override {
        Json all = settings;
        if (all.is_object()) all.update(fixed_settings_);
        const Result<RenderSettings3D> parsed = parse_render_settings_3d(all);
        if (!parsed) return Error{parsed.error()};
        settings_ = settings;
        scene_->set_settings(parsed.value());
        if (screen_) screen_->set_vsync(vsync_ && parsed.value().vsync);
        return {};
    }

    void step_physics(float dt) override { physics_.step(dt); }
    void dispatch_contacts(ScriptSystem& scripts) override { scripts.dispatch_contacts_3d(physics_.contacts()); }
    void step_animations(float dt) override {
        wind_ = scene_->wind();  // of the step before
        animations_.step(dt);
        scene_->step(registry_, dt);  // particles
    }
    void finish_step() override { animations_.finish_step(); }
    std::optional<WaterPlace> water_at(Vec3 position) const override {
        const std::optional<WaterSurface> found = maze::water_at(registry_, position, scene_->seconds());
        if (!found) return std::nullopt;
        return WaterPlace{found->height, found->normal, found->flow};
    }
    void dispatch_animations(ScriptSystem& scripts) override {
        scripts.dispatch_animations_3d(animations_.events(), animations_.finished());
    }

    std::optional<View3D> camera_view(Vec2 viewport, float alpha) const override {
        const ProjectWindow& window = project_.window;
        const Vec2 least = window.fit == ScreenFit::Expand
                               ? Vec2{static_cast<float>(window.width), static_cast<float>(window.height)}
                               : Vec2{};
        return active_camera_view_3d(registry_, viewport, alpha, least);
    }

    void draw(const Draw3D& draw) override {
        if (!draw.view || !graphics_working(target_)) return;  // without a camera only the clear colour stays
        animations_.prepare_matrices(draw.alpha);
        if (draw.show_colliders) {
            physics_.debug_lines([this](Vec3 from, Vec3 to, Color color) { scene_->debug_line(from, to, color); });
        }
        scene_->draw(registry_, *draw.view, draw.alpha, target_);
    }

    PhysicsWorld3D* physics() override { return &physics_; }
    AnimationSystem3D* animations() override { return &animations_; }

private:
    // What feet can stand on. On several threads at once, while nothing changes: rays only read.
    std::optional<GroundHit> ground_for(Entity e, Vec3 from, Vec3 to, const std::vector<std::string>& layers) const {
        Entity body = e;
        for (Entity up = e; up; up = registry_.parent(up))
            if (registry_.has<CharacterController3D>(up) || registry_.has<RigidBody3D>(up)) body = up;
        constexpr float kStep = 0.001f;
        for (int tries = 0; tries < 8; ++tries) {
            const std::optional<RayHit3D> hit = physics_.raycast(from, to, {layers, {}, false});
            if (!hit) return std::nullopt;
            // Not the own body, nothing that it carries, and not other people.
            bool passes = false;
            for (Entity up = hit->entity; up && !passes; up = registry_.parent(up))
                passes = up == body || registry_.has<CharacterController3D>(up);
            if (!passes) {
                GroundHit ground{hit->point, hit->normal, {}};
                const PreviousTransform* before = registry_.try_get<PreviousTransform>(hit->entity);
                const Transform* now = registry_.try_get<Transform>(hit->entity);
                if (before && now && !(before->value == *now) && !registry_.parent(hit->entity)) {
                    const Pose there = relative(to_pose(*now), Pose{hit->point, {}, {1, 1, 1}});
                    ground.moved = hit->point - combine(to_pose(before->value), there).position;
                }
                return ground;
            }
            const Vec3 way = to - from;
            const float rest = length(way) - hit->distance - kStep;
            if (!(rest > 0.0f)) return std::nullopt;
            from = to - normalize(way) * rest;
        }
        return std::nullopt;
    }

    Subscription on_loaded_;
    Registry& registry_;
    const Project& project_;
    Json fixed_settings_;
    Renderer2D& target_;
    gpu::SwapChain* screen_;
    bool vsync_ = true;
    Json settings_ = Json::object();
    PhysicsWorld3D physics_;
    AnimationSystem3D animations_;
    std::unique_ptr<SceneRenderer3D> scene_;
    WindField wind_;
};

class Graphics final : public Graphics3D {
public:
    ~Graphics() override {
        renderer_.reset();
        screen_.reset();
        if (!device_) return;
        // Tests look for errors in the log.
        const std::size_t mistakes = device_->validation_messages().size();
        if (mistakes > 0) log::error("the validation of the graphics card reported {} mistakes", mistakes);
    }

    Result<void> init(const Graphics3DConfig& config) {
        vsync_ = config.renderer.vsync;
        window_ = &config.window;
#ifdef __GLIBC__
        // Pictures are decoded in blocks of some megabytes that live for a moment. Otherwise the C library learns from
        // them to keep such blocks, about 100 MB in a large game. Other systems give them back by themselves.
        mallopt(M_MMAP_THRESHOLD, 512 * 1024);
#endif
        gpu::DeviceConfig device_config;
        const std::string validation = environment("MAZE_GPU_VALIDATION");
        device_config.validation = !validation.empty() && validation != "0";
        device_config.adapter = environment("MAZE_GPU_ADAPTER");
        const std::string backend = environment("MAZE_GPU_BACKEND");
        if (backend == "vulkan") {
            device_config.backend = gpu::Backend::Vulkan;
        } else if (backend == "d3d12") {
            device_config.backend = gpu::Backend::Direct3D12;
        } else if (!backend.empty()) {
            return Error{std::format("MAZE_GPU_BACKEND is \"{}\", but must be \"vulkan\" or \"d3d12\"", backend)};
        }
        Result<std::unique_ptr<gpu::Device>> device = gpu::Device::create(device_config);
        if (!device) return Error{device.error()};
        device_ = std::move(device).value();
        if (device_->capabilities().adapter_kind == gpu::AdapterKind::Software)
            log::warn("no graphics card with a driver for 3D was found; the processor draws, which is slow");

        const char* driver = SDL_GetCurrentVideoDriver();
        const std::string_view video = driver ? driver : "";
        if (!config.hidden_window && video != "dummy" && video != "offscreen") {
            Result<std::unique_ptr<gpu::SwapChain>> screen =
                device_->create_swap_chain(config.window, {.vsync = config.renderer.vsync});
            if (!screen) return Error{screen.error()};
            screen_ = std::move(screen).value();
        }
        Result<std::unique_ptr<Renderer2D>> renderer =
            create_gpu_renderer_2d(*device_, screen_.get(), config.renderer, &config.window);
        if (!renderer) return Error{renderer.error()};
        renderer_ = std::move(renderer).value();
        return {};
    }

    Renderer2D& renderer_2d() override { return *renderer_; }

    void register_components(ComponentRegistry& components) override {
        register_render3d_components(components);
        register_physics3d_components(components);
        register_animation3d_components(components);
    }
    void register_assets(AssetManager& assets) override {
        // Without a window, as in tests, nothing is compressed and nothing is written to the disk.
        std::filesystem::path cache = screen_ ? default_texture_cache() : std::filesystem::path{};
        if (const std::string folder = environment("MAZE_TEXTURE_CACHE"); !folder.empty())
            cache = path_from_utf8(folder);
        register_model_assets(assets, make_texture_preparer(*device_, std::move(cache)),
                              make_texture_uploader(*device_));
    }

    Result<std::unique_ptr<World3D>> create_world(const World3DServices& services) override {
        auto world = std::make_unique<World>(services, *renderer_, screen_.get(), vsync_);
        if (const Result<void> result = world->init(*device_, services); !result) return Error{result.error()};
        return std::unique_ptr<World3D>(std::move(world));
    }

    double frame_limit() const override {
        constexpr double kUsual = 60.0;
        if (!screen_) return 0.0;  // no window at all, as in tests
        if (!screen_->showing()) return kUsual;
        if (screen_->vsync()) return 0.0;
        const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_->native()));
        return mode && mode->refresh_rate > 0.0f ? static_cast<double>(mode->refresh_rate) : kUsual;
    }

private:
    Window* window_ = nullptr;
    std::unique_ptr<gpu::Device> device_;
    std::unique_ptr<gpu::SwapChain> screen_;  // none while nothing is shown
    std::unique_ptr<Renderer2D> renderer_;
    bool vsync_ = true;
};

const GpuRenderer2D* gpu_renderer(const Renderer2D& renderer) { return dynamic_cast<const GpuRenderer2D*>(&renderer); }

}  // namespace

Result<std::unique_ptr<Graphics3D>> create_graphics_3d(const Graphics3DConfig& config) {
    auto graphics = std::make_unique<Graphics>();
    if (const Result<void> result = graphics->init(config); !result) return Error{result.error()};
    return std::unique_ptr<Graphics3D>(std::move(graphics));
}

Result<void> check_graphics_settings(const Json& settings) {
    const Result<RenderSettings3D> parsed = parse_render_settings_3d(settings);
    if (!parsed) return Error{parsed.error()};
    return {};
}

bool graphics_working(const Renderer2D& renderer) {
    const GpuRenderer2D* gpu = gpu_renderer(renderer);
    return !gpu || gpu->working();
}

GraphicsInfo graphics_info(const Renderer2D& renderer) {
    const GpuRenderer2D* gpu = gpu_renderer(renderer);
    if (!gpu) return sdl_info(renderer);
    const gpu::Capabilities& card = gpu->device().capabilities();
    const Vec2 size = gpu->picture_size();
    return {card.adapter,
            gpu::to_string(card.backend),
            card.video_memory,
            card.adapter_kind == gpu::AdapterKind::Software,
            static_cast<int>(size.x),
            static_cast<int>(size.y)};
}

bool measure_graphics(Renderer2D& renderer, bool on) {
    const GpuRenderer2D* gpu = gpu_renderer(renderer);
    return gpu && gpu->device().set_timing(on);
}

GraphicsTimings graphics_timings(const Renderer2D& renderer) {
    GraphicsTimings result;
    const GpuRenderer2D* gpu = gpu_renderer(renderer);
    if (!gpu) return result;
    const gpu::FrameTimings& timings = gpu->device().timings();
    result.frame = timings.frame;
    for (const gpu::Timing& t : timings.labels)
        result.passes.push_back({t.name, t.depth, t.gpu_ms, t.cpu_ms});
    return result;
}

#else

Result<std::unique_ptr<Graphics3D>> create_graphics_3d(const Graphics3DConfig&) {
    return Error{"this program was built without 3D (MAZE_ENABLE_3D=OFF)"};
}
Result<void> check_graphics_settings(const Json& settings) {
    if (!settings.is_object()) return Error{"must be an object"};
    return {};
}
bool graphics_working(const Renderer2D&) { return true; }
GraphicsInfo graphics_info(const Renderer2D& renderer) { return sdl_info(renderer); }
bool measure_graphics(Renderer2D&, bool) { return false; }
GraphicsTimings graphics_timings(const Renderer2D&) { return {}; }

#endif

}  // namespace maze

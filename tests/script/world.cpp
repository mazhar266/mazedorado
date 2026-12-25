#include "world.hpp"

#include "maze/core/log.hpp"
#include "maze/core/path.hpp"
#include "maze/platform/files.hpp"
#include "maze/render2d/scene_renderer.hpp"

namespace maze::test {
namespace {

std::filesystem::path new_dir() {
    static int count = 0;
    std::filesystem::path dir = std::filesystem::current_path() / ("world-" + std::to_string(++count));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

std::unique_ptr<SceneManager> make_scenes(World& w) {
    log::set_level(log::Level::Debug);
    register_ecs_components(w.components);
    register_render_components(w.components);
    register_physics_components(w.components);
    register_audio_components(w.components);
    register_script_components(w.components);
    register_render_assets(w.assets, w.renderer);
    register_scene_assets(w.assets);
    register_script_assets(w.assets);
    w.audio = AudioSystem::create({});
    w.audio->register_assets(w.assets);
    w.write("assets.json", R"({"version": 1, "assets": []})");
    REQUIRE(w.assets.open_manifest(w.dir, "assets.json").ok());
    return std::make_unique<SceneManager>(w.assets, w.components, w.events);
}

}  // namespace

World::World(ScriptConfig config) : dir(new_dir()), scenes(make_scenes(*this)), registry(scenes->registry()) {
    physics = std::make_unique<PhysicsWorld>(registry, assets, PhysicsConfig{});
    saves = std::make_unique<SaveStore>(dir / "saves");
    state.view.viewport = renderer.virtual_size();
    scripts = std::make_unique<ScriptSystem>(
        ScriptServices{*scenes, components, assets, input, *physics, *audio, *saves, renderer, events, state}, config);
}

World::~World() {
    scripts.reset();
    assets.wait_all();
    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
}

void World::write(const std::string& file, const std::string& text) const {
    REQUIRE(write_text(dir / path_from_utf8(file), text).ok());
}

void World::asset(const std::string& id, const std::string& type, const std::string& file, const std::string& text) {
    write(file, text);
    const Result<void> added = assets.add_entry({AssetId(id), type, file, Json::object()});
    REQUIRE_MESSAGE(added.ok(), added.error());
}

Entity World::actor(const std::string& name, const std::string& lua, const Json& properties) {
    const std::string id = "scripts/" + name;
    if (assets.info(AssetId(id)) == nullptr) script(id, lua);
    const Entity e = registry.create();
    registry.add<Name>(e, {name});
    registry.add<Transform>(e);
    registry.add<Script>(e, {AssetId(id), properties});
    return e;
}

std::string World::error_of(const std::string& lua) {
    const std::string id = "chunks/c" + std::to_string(++next_chunk_);
    script(id, lua);
    const Result<void> result = scripts->run_startup(AssetId(id));
    return result ? "" : result.error();
}

void World::fails(const std::string& code, const std::string& expected) {
    const std::string error = error_of(code);
    CHECK_MESSAGE(error.find(expected) != std::string::npos, "code: ", code, "\nerror: ", error,
                  "\nexpected: ", expected);
}

void World::step(int count) {
    const auto dt = static_cast<float>(state.step_seconds);
    for (int i = 0; i < count; ++i) {
        assets.update();
        if (scenes->update()) {
            state.time = 0.0;
            state.paused = false;
        }
        input.begin_step();
        const bool paused = state.paused;
        if (!paused) {
            state.time += state.step_seconds;
            store_previous_transforms(registry);
        }
        scripts->update(dt);
        if (!paused) {
            registry.flush_destroyed();
            physics->step(dt);
            scripts->dispatch_contacts(physics->contacts());
            scripts->dispatch_animations(update_animations(registry, assets, dt));
        }
        scripts->late_update(dt);
        registry.flush_destroyed();
    }
}

std::string World::last_error() const { return scripts->errors().empty() ? "" : scripts->errors().back().message; }

}  // namespace maze::test

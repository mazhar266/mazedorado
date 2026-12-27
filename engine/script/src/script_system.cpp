#include "maze/script/script_system.hpp"

#include "host.hpp"

#include "maze/ecs/component_registry.hpp"

namespace maze {

struct ScriptSystem::Impl {
    script::Host host;
};

void register_script_components(ComponentRegistry& components) {
    components.add<Script>("Script")
        .field("script", &Script::script, {.asset_type = "script", .help = "The Lua file to run."})
        .field("properties", &Script::properties, {.help = "Replaces values of the script's properties table."});
}

void register_script_assets(AssetManager& assets) {
    assets.register_type<ScriptSource>("script", [](const AssetSource& source) -> Result<AssetFinish<ScriptSource>> {
        std::string text(reinterpret_cast<const char*>(source.data.data()), source.data.size());
        auto script = std::make_shared<const ScriptSource>(ScriptSource{std::move(text)});
        return AssetFinish<ScriptSource>([script]() -> Result<std::shared_ptr<const ScriptSource>> { return script; });
    });
}

ScriptSystem::ScriptSystem(ScriptServices services, ScriptConfig config)
    : impl_(new Impl{script::Host(services, config)}) {}
ScriptSystem::~ScriptSystem() = default;

Result<void> ScriptSystem::run_startup(AssetId script) { return impl_->host.run_startup(script); }
void ScriptSystem::update(float dt) { impl_->host.update(dt); }
void ScriptSystem::late_update(float dt) { impl_->host.late_update(dt); }
void ScriptSystem::dispatch_contacts(std::span<const ContactEvent> contacts) {
    impl_->host.dispatch_contacts(contacts);
}
void ScriptSystem::dispatch_animations(std::span<const AnimationFinished> finished) {
    impl_->host.dispatch_animations(finished);
}
#ifdef MAZE_ENABLE_3D
void ScriptSystem::dispatch_contacts_3d(std::span<const ContactEvent3D> contacts) {
    impl_->host.dispatch_contacts_3d(contacts);
}
void ScriptSystem::dispatch_animations_3d(std::span<const AnimationEvent3D> events,
                                          std::span<const AnimationFinished3D> finished) {
    impl_->host.dispatch_animations_3d(events, finished);
}
#endif

std::span<const ScriptError> ScriptSystem::errors() const { return impl_->host.errors; }
std::uint64_t ScriptSystem::error_count() const { return impl_->host.error_count; }
void ScriptSystem::clear_errors() { impl_->host.errors.clear(); }

Result<void> ScriptSystem::reload(AssetId script) { return impl_->host.reload(script); }
Result<Json> ScriptSystem::script_properties(AssetId script) { return impl_->host.script_properties(script); }
void ScriptSystem::reset() { impl_->host.reset(); }
lua_State* ScriptSystem::state() const { return impl_->host.main_state(); }

}  // namespace maze

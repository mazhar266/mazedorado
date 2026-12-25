#include "model/session.hpp"

#include <algorithm>
#include <optional>
#include <utility>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/platform/files.hpp"
#include "maze/render2d/animation.hpp"
#include "maze/render2d/components.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"
#include "model/project_files.hpp"

namespace maze::editor {

const std::vector<EntityTemplate>& entity_templates() {
    static const std::vector<EntityTemplate> templates = [] {
        const Json empty = Json::object();
        const auto make = [&](const char* name, Json components) {
            components["Transform"] = empty;
            return Json{{"name", name}, {"components", std::move(components)}};
        };
        const Json box = {{"size", {64, 32}}};
        return std::vector<EntityTemplate>{
            {"Empty", "Only a position. Add components in the inspector.", make("entity", empty)},
            {"Sprite", "Shows a texture.", make("sprite", {{"Sprite", empty}})},
            {"Shape", "A coloured rectangle or circle.", make("shape", {{"Shape", empty}})},
            {"Text", "Needs a font asset.", make("text", {{"Text", {{"text", "Text"}}}})},
            {"Solid block", "A rectangle that other things collide with.",
             make("block", {{"Shape", box}, {"Collider", box}})},
            {"Physics body", "A box that falls and collides.",
             make("body", {{"Shape", empty}, {"Collider", empty}, {"RigidBody", empty}})},
            {"Trigger area", "Invisible. Tells scripts when something enters.",
             make("trigger", {{"Collider", {{"sensor", true}}}})},
            {"Tilemap", "A map made with Tiled.", make("map", {{"Tilemap", empty}})},
            {"Camera", "Decides what part of the scene is shown.", make("camera", {{"Camera", empty}})},
            {"Sound", "Plays a sound or music.", make("sound", {{"AudioSource", empty}})},
        };
    }();
    return templates;
}

std::vector<AssetId> font_fallbacks(const AssetInfo& font) {
    std::vector<AssetId> fallbacks;
    const auto it = font.options.find("fallbacks");
    if (it == font.options.end() || !it->is_array()) return fallbacks;
    for (const Json& id : *it)
        if (id.is_string() && AssetId::is_valid_text(id.get<std::string>())) fallbacks.push_back(id.get<AssetId>());
    return fallbacks;
}

bool uses_font(const AssetManager& assets, AssetId font, AssetId other) {
    std::vector<AssetId> found{font};
    for (std::size_t i = 0; i < found.size(); ++i) {
        const AssetInfo* info = assets.info(found[i]);
        if (!info) continue;
        for (const AssetId& next : font_fallbacks(*info)) {
            if (next == other) return true;
            if (std::find(found.begin(), found.end(), next) == found.end()) found.push_back(next);
        }
    }
    return false;
}

EditorSession::~EditorSession() {
    reloaded_.reset();
    document_.reset();
}

Result<std::unique_ptr<EditorSession>> EditorSession::open(const Config& config) {
    if (!is_project(config.project_dir))
        return Error{path_to_utf8(config.project_dir) + " is not a Mazedorado project: it has no project.json"};
    EngineConfig engine_config;
    engine_config.project_dir = config.project_dir;
    engine_config.mode = EngineMode::Edit;
    engine_config.hidden_window = config.hidden_window;
    engine_config.one_step_per_frame = config.one_step_per_frame;
    engine_config.start_scene = config.scene;
    engine_config.window_title = "Mazedorado Editor";
    engine_config.window_size = config.window_size;
    Result<std::unique_ptr<Engine>> engine = Engine::create(engine_config);
    if (!engine) return Error{engine.error()};

    std::unique_ptr<EditorSession> session(new EditorSession());
    session->engine_ = std::move(engine).value();
    Engine& e = *session->engine_;
    if (!config.scene.empty()) {
        // The engine took it as the project's start scene; the settings must keep the real one.
        Result<Project> project = Project::load(config.project_dir);
        if (!project) return Error{project.error()};
        e.project().start_scene = project.value().start_scene;
    }
    session->document_ = std::make_unique<SceneDocument>(e.scenes(), e.assets(), e.components());
    const AssetId scene = config.scene.empty() ? e.project().start_scene : config.scene;
    if (Result<void> opened = session->open_scene(scene); !opened) return Error{opened.error()};

    // Instances follow their prefab when its file changes.
    EditorSession* self = session.get();
    session->reloaded_ = e.events().subscribe<AssetReloaded>([self](const AssetReloaded& event) {
        if (event.type != "prefab" || self->playing()) return;
        if (Result<void> done = self->document_->rebuild(); !done)
            log::error("prefab {}: {}", event.id.str(), done.error());
    });
    return session;
}

Result<void> EditorSession::need_edit_mode() const {
    if (engine_->mode() == EngineMode::Play) return Error{"stop the game first"};
    return {};
}

// --- Scenes ---

std::string EditorSession::scene_title() const { return scene_has_file() ? document_->id().str() : untitled_; }

Result<void> EditorSession::new_scene() {
    if (Result<void> ok = need_edit_mode(); !ok) return ok;
    const ProjectWindow& window = engine_->project().window;
    const Json camera = {
        {"name", "camera"},
        {"components",
         {{"Transform",
           {{"position", {static_cast<float>(window.width) / 2.0f, static_cast<float>(window.height) / 2.0f}}}},
          {"Camera", Json::object()}}}};
    return document_->load({{"version", kSceneVersion}, {"entities", Json::array({camera})}}, {});
}

Result<void> EditorSession::open_scene(AssetId scene) {
    if (Result<void> ok = need_edit_mode(); !ok) return ok;
    const AssetInfo* info = engine_->assets().info(scene);
    if (!info || info->type != "scene") return Error{"there is no scene \"" + scene.str() + "\""};
    // Read the file, not the loaded asset: it can be older than the last save.
    Result<std::string> text = read_text(engine_->assets().root() / path_from_utf8(info->path));
    if (!text) return Error{text.error()};
    Result<Json> json = parse_json(text.value(), info->path);
    if (!json) return Error{json.error()};
    return document_->load(json.value(), scene);
}

Result<void> EditorSession::write_scene(const std::filesystem::path& file) {
    return write_text(file, document_->to_json().dump(2) + "\n");
}

Result<void> EditorSession::save() {
    if (Result<void> ok = need_edit_mode(); !ok) return ok;
    if (!scene_has_file()) return Error{"the scene has no name yet: use Save as"};
    const AssetInfo* info = engine_->assets().info(document_->id());
    if (!info) return Error{"the scene is not in the asset list any more: use Save as"};
    if (Result<void> written = write_scene(engine_->assets().root() / path_from_utf8(info->path)); !written)
        return written;
    document_->mark_saved(document_->id());
    log::info("saved scene {}", document_->id().str());
    return {};
}

Result<void> EditorSession::save_as(std::string_view name) {
    if (Result<void> ok = need_edit_mode(); !ok) return ok;
    if (name.empty()) return Error{"give the scene a name"};
    Result<AssetId> id =
        create_text_asset(engine_->assets(), "scene", name, ".json", document_->to_json().dump(2) + "\n");
    if (!id) return Error{id.error()};
    document_->mark_saved(id.value());
    log::info("saved scene {}", id.value().str());
    return {};
}

// --- Game control ---

bool EditorSession::paused() const { return engine_->state().paused; }

Result<void> EditorSession::play() {
    if (playing()) return {};
    document_->end_merge();
    // Also brings the engine's copy of the preload list up to date.
    if (Result<void> ready = document_->rebuild(); !ready) return ready;
    document_->set_frozen(true);
    if (Result<void> started = engine_->play(); !started) {
        document_->set_frozen(false);
        if (Result<void> restored = document_->rebuild(); !restored) return restored;
        return started;
    }
    return {};
}

Result<void> EditorSession::stop() {
    if (!playing()) return {};
    const Result<void> stopped = engine_->stop();
    engine_->state().quit = false;  // the game may have ended itself
    document_->set_frozen(false);
    if (Result<void> restored = document_->rebuild(); !restored) return restored;
    return stopped;
}

void EditorSession::set_paused(bool paused) {
    if (playing()) engine_->set_paused(paused);
}

void EditorSession::step() {
    if (!playing()) return;
    engine_->set_paused(true);
    engine_->step_once();
}

// --- Entities ---

Result<EntityKey> EditorSession::create_from_template(const EntityTemplate& entity, Vec2 position) {
    Json json = entity.entity;
    json["components"]["Transform"]["position"] = position;
    return document_->create(std::move(json), "Create " + entity.label);
}

Result<EntityKey> EditorSession::place_asset(AssetId asset, Vec2 position) {
    const AssetInfo* info = engine_->assets().info(asset);
    if (!info) return Error{"there is no asset \"" + asset.str() + "\""};
    const std::string& text = asset.str();
    const std::string name = text.substr(text.find_last_of('/') + 1);
    Json components = {{"Transform", {{"position", position}}}};
    const std::string& type = info->type;
    if (type == "prefab")
        return document_->create({{"prefab", text}, {"components", std::move(components)}}, "Place " + name);
    if (type == "texture")
        components["Sprite"] = {{"texture", text}};
    else if (type == "tilemap")
        components["Tilemap"] = {{"map", text}};
    else if (type == "sound")
        components["AudioSource"] = {{"sound", text}};
    else if (type == "script")
        components["Script"] = {{"script", text}};
    else if (type == "font")
        components["Text"] = {{"text", "Text"}, {"font", text}};
    else
        return Error{"an asset of the type " + type + " cannot be placed in a scene"};
    return document_->create({{"name", name}, {"components", std::move(components)}}, "Place " + name);
}

void EditorSession::copy_selection() {
    clipboard_.clear();
    for (std::size_t i = 0; i < document_->size(); ++i)
        if (document_->selected(document_->at(i).key)) clipboard_.push_back(document_->at(i).json);
}

Result<void> EditorSession::paste(Vec2 offset) {
    if (Result<std::vector<EntityKey>> done = document_->paste(clipboard_, offset); !done) return Error{done.error()};
    return {};
}

// --- Prefabs ---

namespace {

// What an instance keeps for itself when everything else comes from the prefab.
Json instance_of(AssetId prefab, const std::string& name, const Transform* transform) {
    Json entity = {{"prefab", prefab.str()}};
    if (!name.empty()) entity["name"] = name;
    if (transform)
        entity["components"]["Transform"] = {
            {"position", transform->position}, {"rotation", transform->rotation}, {"scale", transform->scale}};
    return entity;
}

}  // namespace

Result<AssetId> EditorSession::save_as_prefab(EntityKey entity, std::string_view name) {
    if (Result<void> ok = need_edit_mode(); !ok) return Error{ok.error()};
    Registry& registry = engine_->registry();
    const Entity e = document_->entity(entity);
    if (!registry.valid(e)) return Error{"select an entity first"};
    if (name.empty()) return Error{"give the prefab a name"};
    Json prefab = engine_->scenes().serializer().make_prefab(registry, e);
    if (registry.has<Transform>(e)) prefab["components"]["Transform"].erase("position");  // belongs to the instance
    Result<AssetId> id = create_text_asset(engine_->assets(), "prefab", name, ".json", prefab.dump(2) + "\n");
    if (!id) return id;
    const Transform* transform = registry.try_get<Transform>(e);
    if (Result<void> done =
            document_->replace(entity, instance_of(id.value(), document_->name(entity), transform), "Save as prefab");
        !done)
        return Error{done.error()};
    return id;
}

Result<void> EditorSession::apply_to_prefab(EntityKey instance) {
    if (Result<void> ok = need_edit_mode(); !ok) return ok;
    Registry& registry = engine_->registry();
    const Entity e = document_->entity(instance);
    const AssetId id = document_->prefab(instance);
    const AssetInfo* info = engine_->assets().info(id);
    if (!registry.valid(e) || !info) return Error{"this entity was not made from a prefab"};
    Json prefab = engine_->scenes().serializer().make_prefab(registry, e);
    // The place in the scene and the name belong to the instance.
    const std::optional<Transform> transform =
        registry.has<Transform>(e) ? std::optional(registry.get<Transform>(e)) : std::nullopt;
    const std::string name = document_->name(instance);
    const AssetHandle<PrefabAsset> old = engine_->assets().load_now<PrefabAsset>(id);
    if (old) {
        if (old->document.contains("name"))
            prefab["name"] = old->document["name"];
        else
            prefab.erase("name");
        const Json& components = old->document.value("components", Json::object());
        if (components.contains("Transform")) prefab["components"]["Transform"] = components["Transform"];
    }
    if (Result<void> written = write_text(engine_->assets().root() / path_from_utf8(info->path), prefab.dump(2) + "\n");
        !written)
        return written;
    engine_->assets().reload(id);
    engine_->assets().wait_all();
    engine_->assets().update();
    return document_->replace(instance, instance_of(id, name, transform ? &*transform : nullptr), "Apply to prefab");
}

Result<void> EditorSession::unlink_prefab(EntityKey instance) {
    Registry& registry = engine_->registry();
    const Entity e = document_->entity(instance);
    if (!registry.valid(e) || document_->prefab(instance).empty())
        return Error{"this entity was not made from a prefab"};
    Json entity = engine_->scenes().serializer().make_prefab(registry, e);
    entity.erase("version");
    return document_->replace(instance, std::move(entity), "Unlink prefab");
}

void EditorSession::show_animation_frames(bool show) {
    Registry& registry = engine_->registry();
    for (const auto& [entity, region] : std::exchange(hidden_regions_, {}))
        if (Sprite* sprite = registry.try_get<Sprite>(entity)) sprite->region = region;
    if (!show || playing()) return;
    registry.view<Sprite, SpriteAnimation>().each(
        [&](Entity e, Sprite& sprite, SpriteAnimation&) { hidden_regions_.emplace_back(e, sprite.region); });
    if (!hidden_regions_.empty()) (void)update_animations(registry, engine_->assets(), 0.0f);
}

// --- Assets ---

Result<AssetId> EditorSession::import_file(const std::filesystem::path& file) {
    Result<AssetId> id = import_asset(engine_->assets(), file);
    if (id) log::info("imported {} as {}", path_to_utf8(file.filename()), id.value().str());
    return id;
}

Result<AssetId> EditorSession::create_script(std::string_view name) {
    if (name.empty()) return Error{"give the script a name"};
    return create_text_asset(engine_->assets(), "script", name, ".lua", script_template(name));
}

bool EditorSession::scene_uses(AssetId asset) const {
    const std::vector<AssetId> used = engine_->scenes().serializer().collect_assets(document_->to_json());
    return std::find(used.begin(), used.end(), asset) != used.end();
}

Result<void> EditorSession::remove_asset(AssetId asset) {
    if (Result<void> ok = need_edit_mode(); !ok) return ok;
    if (asset == document_->id()) return Error{"this scene is open"};
    if (asset == engine_->project().start_scene) return Error{"this is the project's start scene"};
    if (scene_uses(asset)) return Error{"the open scene uses " + asset.str()};
    for (const AssetInfo& info : engine_->assets().entries("font"))
        if (uses_font(engine_->assets(), info.id, asset)) return Error{info.id.str() + " uses it as a fallback font"};
    if (Result<void> removed = engine_->assets().remove_entry(asset); !removed) return removed;
    return engine_->assets().save_manifest();
}

Result<void> EditorSession::set_asset_option(AssetId asset, const std::string& name, const Json& value) {
    if (Result<void> ok = need_edit_mode(); !ok) return ok;
    AssetManager& assets = engine_->assets();
    const AssetInfo* found = assets.info(asset);
    if (!found) return Error{"there is no asset " + asset.str()};
    const AssetInfo before = *found;
    AssetInfo after = before;
    if (!after.options.is_object()) after.options = Json::object();
    if (value.is_null())
        after.options.erase(name);
    else
        after.options[name] = value;
    const auto replace = [&](const AssetInfo& info) -> Result<void> {
        if (Result<void> removed = assets.remove_entry(asset); !removed) return removed;
        return assets.add_entry(info);
    };
    Result<void> done = replace(after);
    if (done) done = assets.save_manifest();
    if (!done) (void)replace(before);
    return done;
}

Result<void> EditorSession::save_project(const Project& project) {
    if (project.name.empty()) return Error{"the project needs a name"};
    return project.save();
}

}  // namespace maze::editor

#include "model/session.hpp"

#include <algorithm>
#include <optional>
#include <utility>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/platform/files.hpp"
#include "maze/platform/input.hpp"
#include "maze/render2d/animation.hpp"
#include "maze/render2d/components.hpp"
#include "maze/runtime/project.hpp"
#include "maze/scene/scene.hpp"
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

const std::vector<EntityTemplate>& entity_templates(Dimension dimension) {
    if (dimension == Dimension::Two) return entity_templates();
    static const std::vector<EntityTemplate> templates = [] {
        const Json empty = Json::object();
        const auto make = [&](const char* name, Json components, Json transform = Json::object()) {
            components["Transform"] = std::move(transform);
            return Json{{"name", name}, {"components", std::move(components)}};
        };
        const auto shape = [](const char* kind) { return Json{{"shape", kind}}; };
        return std::vector<EntityTemplate>{
            {"Empty", "Only a position. Holds other entities together, or runs a script.", make("entity", empty)},
            {"Box", "A cube of 1 metre.", make("box", {{"MeshRenderer", shape("box")}}), "Shape"},
            {"Sphere", "A ball of 1 metre.", make("sphere", {{"MeshRenderer", shape("sphere")}}), "Shape"},
            {"Plane", "A flat square of 1 metre that faces up.", make("plane", {{"MeshRenderer", shape("plane")}}),
             "Shape"},
            {"Cylinder", "Stands upright, 1 metre high.", make("cylinder", {{"MeshRenderer", shape("cylinder")}}),
             "Shape"},
            {"Capsule", "Stands upright, 2 metres high.", make("capsule", {{"MeshRenderer", shape("capsule")}}),
             "Shape"},
            {"Model", "Shows a glTF model of the project.", make("model", {{"MeshRenderer", empty}})},
            {"Solid block", "A box that other things collide with.",
             make("block", {{"MeshRenderer", shape("box")}, {"Collider3D", empty}}), "Physics"},
            {"Physics body", "A box that falls and collides.",
             make("body", {{"MeshRenderer", shape("box")}, {"Collider3D", empty}, {"RigidBody3D", empty}}), "Physics"},
            {"Character",
             "Walks and jumps with a script, on slopes and steps. The body below it is what you see.",
             make("character", {{"CharacterController3D", {{"radius", 0.35}, {"gravity_scale", 2}}}}),
             "Physics",
             {make("body", {{"MeshRenderer", {{"shape", "capsule"}, {"color", {232, 120, 84, 255}}}}},
                   {{"position", {0, 0.9, 0}}, {"scale", {0.7, 0.9, 0.7}}})},
             true},
            {"Trigger area", "Invisible. Tells scripts when something enters.",
             make("trigger", {{"Collider3D", {{"sensor", true}}}}), "Physics"},
            {"Sun", "Light from far away. Only its direction matters.",
             make("sun", {{"DirectionalLight", empty}}, {{"rotation", {-50, 30, 0}}}), "Light and sky"},
            {"Point light", "Shines in all directions, like a bulb.", make("light", {{"PointLight", empty}}),
             "Light and sky"},
            {"Spot light", "Shines in a cone.", make("spot light", {{"SpotLight", empty}}, {{"rotation", {-90, 0, 0}}}),
             "Light and sky"},
            {"Camera", "Decides what the game shows. It looks along the blue axis, away from the arrow.",
             make("camera", {{"Camera3D", empty}})},
            {"Environment", "Sky, light from the sky, fog and brightness. A scene uses one.",
             Json{{"name", "environment"}, {"components", {{"Environment", empty}}}}, "Light and sky"},
            {"Sound", "Heard from its place in the scene.",
             make("sound", {{"AudioSource", empty}, {"SpatialSound", empty}})},
            {"Screen text", "Text on top of the picture, such as a score. Needs no font asset, but can have one.",
             make("text", {{"Text", {{"text", "Text"}, {"space", "screen"}}}}, {{"position", {40, 40, 0}}}),
             "On the screen"},
            {"Screen picture", "A picture on top of the 3D picture, such as a heart.",
             make("picture", {{"Sprite", {{"space", "screen"}}}}, {{"position", {40, 40, 0}}}), "On the screen"},
        };
    }();
    return templates;
}

namespace {

// A 2D position keeps the z of a prefab.
Json position_json(Vec3 position, bool is_3d) { return is_3d ? Json(position) : Json(position.xy()); }

Json new_scene_json(Dimension dimension, const ProjectWindow& window) {
    if (dimension == Dimension::Three) return start_scene_3d();
    const Json camera = {
        {"name", "camera"},
        {"components",
         {{"Transform",
           {{"position", {static_cast<float>(window.width) / 2.0f, static_cast<float>(window.height) / 2.0f}}}},
          {"Camera", Json::object()}}}};
    return {{"version", kSceneVersion}, {"entities", Json::array({camera})}};
}

}  // namespace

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
    engine_config.draw_every = config.draw_every;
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
        if (event.type != "prefab" || self->playing() || self->applying_) return;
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

Result<void> EditorSession::new_scene() { return new_scene(document_->dimension()); }

Result<void> EditorSession::new_scene(Dimension dimension) {
    if (Result<void> ok = need_edit_mode(); !ok) return ok;
    return document_->load(new_scene_json(dimension, engine_->project().window), {});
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

Result<EntityKey> EditorSession::create_from_template(const EntityTemplate& entity, Vec3 position, EntityKey parent) {
    Json json = entity.entity;
    Json& components = json["components"];
    // Things on the screen start in its corner, not where the view looks.
    if (components.contains("Transform") && !components["Transform"].contains("position"))
        components["Transform"]["position"] = position_json(position, is_3d());
    if (entity.walks) {
        if (Result<void> ok = need_edit_mode(); !ok) return Error{ok.error()};
        const Result<AssetId> script = need_character_script(engine_->assets(), engine_->project());
        if (!script) return Error{script.error()};
        if (Result<void> set = engine_->input().set_map(engine_->project().input); !set) return Error{set.error()};
        components["Script"] = {{"script", script.value().str()}};
    }
    return document_->create(std::move(json), "Create " + entity.label, parent, entity.below);
}

Result<EntityKey> EditorSession::place_asset(AssetId asset, Vec3 position) {
    const AssetInfo* info = engine_->assets().info(asset);
    if (!info) return Error{"there is no asset \"" + asset.str() + "\""};
    const std::string& text = asset.str();
    const std::string name = text.substr(text.find_last_of('/') + 1);
    const bool in_3d = is_3d();
    const std::string& type = info->type;
    if (in_3d && type == "image") return place_sky(asset);
    Json components = {{"Transform", {{"position", position_json(position, in_3d)}}}};
    if (type == "prefab")
        return document_->create({{"prefab", text}, {"components", std::move(components)}}, "Place " + name);
    if (type == "texture") {
        components["Sprite"] = {{"texture", text}};
    } else if (type == "tilemap" && !in_3d) {
        components["Tilemap"] = {{"map", text}};
    } else if (type == "sound") {
        components["AudioSource"] = {{"sound", text}};
        if (in_3d) components["SpatialSound"] = Json::object();
    } else if (type == "script") {
        components["Script"] = {{"script", text}};
    } else if (type == "font") {
        components["Text"] = {{"text", "Text"}, {"font", text}};
    } else if (type == "model" && in_3d) {
        components["MeshRenderer"] = {{"model", text}};
    } else if (type == "material" && in_3d) {
        return Error{"drop a material onto an entity with a MeshRenderer"};
    } else {
        return Error{
            "an asset of the type " + type + " cannot be placed in " +
            (engine_->project().dimension == Dimension::Three ? in_3d ? "a 3D scene" : "a 2D scene" : "a scene")};
    }
    if (in_3d)
        for (const char* flat : {"Sprite", "Text"})
            if (components.contains(flat)) {
                components[flat]["space"] = "screen";
                components["Transform"]["position"] = {40, 40, 0};
            }
    return document_->create({{"name", name}, {"components", std::move(components)}}, "Place " + name);
}

Result<EntityKey> EditorSession::place_sky(AssetId image) {
    const std::string usage = engine_->assets().info(image)->options.value("usage", "color");
    if (usage != "hdr")
        return Error{"Only .hdr pictures become the sky this way. Use " + image.str() +
                     " in a material, or choose it as sky_texture of an Environment."};
    const Json sky = {{"sky", "texture"}, {"sky_texture", image.str()}};
    for (std::size_t i = 0; i < document_->size(); ++i) {
        const EntityKey key = document_->at(i).key;
        if (!document_->has_component(key, "Environment")) continue;
        if (Result<void> set = document_->set_fields({key}, "Environment", sky, "Change the sky"); !set)
            return Error{set.error()};
        document_->select(key);
        return key;
    }
    return document_->create({{"name", "environment"}, {"components", {{"Environment", sky}}}}, "Change the sky");
}

Result<void> EditorSession::set_material(EntityKey entity, AssetId material, std::size_t slot) {
    const ComponentInfo* info = engine_->components().find("MeshRenderer");
    const Registry& registry = engine_->registry();
    const Entity e = document_->entity(entity);
    if (!info || !registry.valid(e) || !info->has(registry, e))
        return Error{"a material needs an entity with a MeshRenderer"};
    Json materials = info->find_field("materials")->get(info->const_data(registry, e));
    while (materials.size() <= slot)
        materials.push_back("");
    materials[slot] = material.str();
    while (!materials.empty() && materials.back() == "")
        materials.erase(materials.size() - 1);
    return document_->set_field({entity}, "MeshRenderer", "materials", materials);
}

void EditorSession::copy_selection() { clipboard_ = document_->copy(document_->selection()); }

Result<void> EditorSession::paste(Vec3 offset) {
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
    if (document_->is_part(entity)) return Error{"select the whole prefab instance, not a part of it"};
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

void EditorSession::reload_prefab(AssetId prefab) {
    applying_ = true;
    engine_->assets().reload(prefab);
    engine_->assets().wait_all();
    engine_->assets().update();
    applying_ = false;
}

std::vector<std::string> EditorSession::part_paths(AssetId prefab) const {
    std::vector<std::string> paths;
    Registry alone;
    if (engine_->scenes().serializer().spawn_prefab(alone, prefab, Json::object()))
        alone.view<PrefabPart>().each([&](Entity, const PrefabPart& part) { paths.push_back(part.path); });
    return paths;
}

std::optional<std::string> EditorSession::user_of_parts(AssetId prefab, const std::vector<std::string>& paths,
                                                        EntityKey instance) const {
    const auto listed = [&](const std::string& path) {
        return std::find(paths.begin(), paths.end(), path) != paths.end();
    };
    const auto uses = [&](const Json& entities) {
        if (!entities.is_array()) return false;
        std::vector<std::string> ids;  // of the instances
        for (const Json& entity : entities) {
            if (!entity.is_object() || entity.value("prefab", Json()) != prefab.str()) continue;
            if (entity.contains("id")) ids.push_back(entity["id"].dump());
            if (const auto changes = entity.find("overrides"); changes != entity.end() && changes->is_object())
                for (const auto& [path, change] : changes->items())
                    if (listed(path)) return true;
        }
        for (const Json& entity : entities) {
            if (!entity.is_object() || !entity.contains("parent") || !entity["parent"].is_string()) continue;
            const std::string parent = entity["parent"].get<std::string>();
            const std::size_t slash = parent.find('/');
            if (slash == std::string::npos || !listed(parent.substr(slash + 1))) continue;
            if (std::find(ids.begin(), ids.end(), Json(parent.substr(0, slash)).dump()) != ids.end()) return true;
        }
        return false;
    };
    Json open = Json::array();
    for (std::size_t i = 0; i < document_->size(); ++i) {
        const EntityRecord& record = document_->at(i);
        if (record.key != instance && !document_->is_below(record.key, instance)) open.push_back(record.json);
    }
    if (uses(open)) return "another instance in this scene";
    for (const char* type : {"scene", "prefab"})
        for (const AssetInfo& info : engine_->assets().entries(type)) {
            if (info.id == document_->id() || info.id == prefab) continue;
            const Result<std::string> text = read_text(engine_->assets().root() / path_from_utf8(info.path));
            const Result<Json> json = text ? parse_json(text.value(), info.path) : Result<Json>(Error{text.error()});
            if (!json || !json.value().is_object()) continue;
            if (uses(json.value().value(type == std::string_view("scene") ? "entities" : "children", Json())))
                return info.id.str();
        }
    return std::nullopt;
}

Result<void> EditorSession::apply_to_prefab(EntityKey instance) {
    if (Result<void> ok = need_edit_mode(); !ok) return ok;
    Registry& registry = engine_->registry();
    const Entity e = document_->entity(instance);
    const AssetId id = document_->prefab(instance);
    const AssetInfo* info = engine_->assets().info(id);
    if (!registry.valid(e) || !info) return Error{"this entity was not made from a prefab"};
    const SceneSerializer& serializer = engine_->scenes().serializer();
    Json prefab = serializer.make_prefab(registry, e);
    const std::vector<AssetId> inside = serializer.collect_assets(prefab);
    if (std::find(inside.begin(), inside.end(), id) != inside.end())
        return Error{"the prefab would contain itself: there is another instance of it below this entity"};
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
    const std::filesystem::path file = engine_->assets().root() / path_from_utf8(info->path);
    const Result<std::string> old_text = read_text(file);
    if (!old_text) return Error{old_text.error()};
    std::vector<std::string> lost = part_paths(id);
    if (Result<void> written = write_text(file, prefab.dump(2) + "\n"); !written) return written;
    reload_prefab(id);
    Result<void> done;
    const std::vector<std::string> parts = part_paths(id);
    std::erase_if(lost,
                  [&](const std::string& path) { return std::find(parts.begin(), parts.end(), path) != parts.end(); });
    if (const auto user = lost.empty() ? std::nullopt : user_of_parts(id, lost, instance))
        done = Error{*user + " still changes a part of the prefab that would be gone (\"" + lost.front() + "\")"};
    if (done)
        done =
            document_->replace(instance, instance_of(id, name, transform ? &*transform : nullptr), "Apply to prefab");
    // The other instances are made again from the new file. Or from the old one, if something did not work.
    if (!done) {
        if (Result<void> restored = write_text(file, old_text.value()); !restored) return restored;
        reload_prefab(id);
    }
    if (Result<void> rebuilt = document_->rebuild(); !rebuilt) return rebuilt;
    return done;
}

Result<void> EditorSession::unlink_prefab(EntityKey instance) {
    if (Result<void> ok = need_edit_mode(); !ok) return ok;
    return document_->unlink(instance);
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
    Result<AssetId> id = import_asset(engine_->assets(), file, {}, engine_->project().dimension);
    if (id) log::info("imported {} as {}", path_to_utf8(file.filename()), id.value().str());
    return id;
}

Result<AssetId> EditorSession::create_material(std::string_view name) {
    if (name.empty()) return Error{"give the material a name"};
    return create_text_asset(engine_->assets(), "material", name, ".json", material_template());
}

Result<AssetId> EditorSession::create_script(std::string_view name) {
    if (name.empty()) return Error{"give the script a name"};
    return create_text_asset(engine_->assets(), "script", name, ".lua", script_template(name, document_->dimension()));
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

Result<void> EditorSession::set_asset_type(AssetId asset, const std::string& type) {
    if (Result<void> ok = need_edit_mode(); !ok) return ok;
    AssetManager& assets = engine_->assets();
    const AssetInfo* found = assets.info(asset);
    if (!found) return Error{"there is no asset " + asset.str()};
    if (scene_uses(asset)) return Error{"the open scene uses " + asset.str()};
    const AssetInfo before = *found;
    AssetInfo after = before;
    after.type = type;
    after.options = Json::object();  // they mean something else for the other type
    if (Result<void> removed = assets.remove_entry(asset); !removed) return removed;
    Result<void> done = assets.add_entry(after);
    if (!done) (void)assets.add_entry(before);
    return done ? assets.save_manifest() : done;
}

Result<void> EditorSession::save_project(const Project& project) {
    if (project.name.empty()) return Error{"the project needs a name"};
    return project.save();
}

}  // namespace maze::editor

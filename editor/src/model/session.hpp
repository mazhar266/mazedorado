#pragma once
// One open project: the engine in edit or play mode, the scene document and the actions of the editor's menus.
// The user interface, scripted sessions and tests all work through this class.
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "maze/runtime/engine.hpp"
#include "model/scene_document.hpp"

namespace maze::editor {

// Things the "Create" menu offers.
struct EntityTemplate {
    std::string label;
    std::string help;
    Json entity;  // without position
    std::string group = {};  // submenu; empty: none
    std::vector<Json> below = {};  // its children
    bool walks = false;  // gets the script for characters
};
const std::vector<EntityTemplate>& entity_templates();  // for 2D scenes
const std::vector<EntityTemplate>& entity_templates(Dimension dimension);

// The option "fallbacks" of a font.
std::vector<AssetId> font_fallbacks(const AssetInfo& font);
// True if `other` is a fallback of `font`, or of one of its fallbacks. Fonts may not use each other in a circle.
bool uses_font(const AssetManager& assets, AssetId font, AssetId other);

class EditorSession {
public:
    struct Config {
        std::filesystem::path project_dir;
        AssetId scene;  // empty: the project's start scene
        bool hidden_window = false;
        bool one_step_per_frame = false;
        std::uint64_t draw_every = 1;  // as in EngineConfig
        Vec2 window_size{1440.0f, 860.0f};
    };
    static Result<std::unique_ptr<EditorSession>> open(const Config& config);
    ~EditorSession();

    Engine& engine() { return *engine_; }
    SceneDocument& document() { return *document_; }

    // Scenes. Unsaved changes are lost: the caller asks first.
    Result<void> new_scene();  // of the same kind as the open one
    Result<void> new_scene(Dimension dimension);
    bool is_3d() const { return document_->dimension() == Dimension::Three; }  // the open scene
    bool project_is_3d() const { return engine_->project().dimension == Dimension::Three; }
    Result<void> open_scene(AssetId scene);
    Result<void> save();                             // fails when the scene has no file yet: see scene_has_file()
    Result<void> save_as(std::string_view name);     // makes a new scene asset from the name
    bool scene_has_file() const { return !document_->id().empty(); }
    std::string scene_title() const;

    // Game control.
    bool playing() const { return engine_->mode() == EngineMode::Play; }
    bool paused() const;
    Result<void> play();
    Result<void> stop();
    void set_paused(bool paused);
    void step();  // one step; pauses if necessary

    // Entities. Positions are relative to the parent. In 2D scenes z is not used.
    Result<EntityKey> create_from_template(const EntityTemplate& entity, Vec3 position, EntityKey parent = kNoEntity);
    // What dropping an asset into the scene does: an entity that shows, plays or runs it. A picture of the sky changes
    // the Environment of a 3D scene.
    Result<EntityKey> place_asset(AssetId asset, Vec3 position);
    Result<void> set_material(EntityKey entity, AssetId material, std::size_t slot = 0);
    void copy_selection();
    bool can_paste() const { return !clipboard_.empty(); }
    Result<void> paste(Vec3 offset);

    // Prefabs. Everything below the entity is part of the prefab.
    Result<AssetId> save_as_prefab(EntityKey entity, std::string_view name);  // the entity becomes an instance
    Result<void> apply_to_prefab(EntityKey instance);  // its values become the prefab's; other instances follow
    Result<void> unlink_prefab(EntityKey instance);  // an ordinary entity with the same values

    // In edit mode animations stand still, and a sprite would show its whole sheet. This shows the first frame of each
    // clip instead. It changes Sprite::region in the registry, so switch it off before saving or reading the scene.
    void show_animation_frames(bool show);

    // Assets.
    Result<AssetId> import_file(const std::filesystem::path& file);
    Result<AssetId> create_script(std::string_view name);
    Result<AssetId> create_material(std::string_view name);
    Result<void> remove_asset(AssetId asset);
    // Changes one of the "options" in the manifest; null removes it. The asset is loaded again.
    Result<void> set_asset_option(AssetId asset, const std::string& name,
                                  const Json& value);  // from the manifest; the file stays
    // Between "texture" (2D) and "image" (3D). Fails when the open scene uses it.
    Result<void> set_asset_type(AssetId asset, const std::string& type);
    bool scene_uses(AssetId asset) const;

    // Writes project.json. Open the project again to use the new settings.
    Result<void> save_project(const Project& project);

private:
    EditorSession() = default;
    Result<void> need_edit_mode() const;
    Result<EntityKey> place_sky(AssetId image);
    Result<void> write_scene(const std::filesystem::path& file);

    std::unique_ptr<Engine> engine_;
    std::unique_ptr<SceneDocument> document_;
    // Loads the prefab again without telling the document.
    void reload_prefab(AssetId prefab);
    std::vector<std::string> part_paths(AssetId prefab) const;
    // Name of a scene or prefab, other than the instance itself, that changes one of these parts of the prefab.
    std::optional<std::string> user_of_parts(AssetId prefab, const std::vector<std::string>& paths,
                                             EntityKey instance) const;

    Clipboard clipboard_;
    bool applying_ = false;
    std::string untitled_ = "untitled";
    std::vector<std::pair<Entity, Rect>> hidden_regions_;  // real values while animation frames are shown
    Subscription reloaded_;
};

}  // namespace maze::editor

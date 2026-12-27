#pragma once
// Makes and changes the files of a project folder: new projects, imported assets, new scripts.
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/json.hpp"
#include "maze/core/path.hpp"
#include "maze/core/result.hpp"
#include "maze/ecs/component_registry.hpp"

namespace maze {
class AssetManager;
struct Project;
}  // namespace maze

namespace maze::editor {

// "file:///home/a%20b" for an absolute path.
std::string file_url(const std::filesystem::path& path);

struct NewProject {
    std::filesystem::path dir;  // created if missing; must not contain a project
    std::string name;
    int width = 640;
    int height = 360;
    Dimension dimension = Dimension::Two;
};

// An empty 3D scene: camera, sun, ground and environment.
Json start_scene_3d();

// project.json, assets.json and a start scene with a camera. A 3D project starts with a small playground instead: a hero
// who walks and jumps, a camera that follows, and boxes to push.
Result<void> create_project(const NewProject& project);
bool is_project(const std::filesystem::path& dir);

// "My Tank (1)" -> "my-tank-1". Only characters that are allowed in an asset ID; never empty.
std::string make_slug(std::string_view text);
// The same for the ID and folder of a project. A name without Latin letters, such as a Bengali one, gives
// "game-" and a number made from the name, so that two games never share their saved files.
std::string project_slug(std::string_view name);

// Manifest type for a file name, or nullopt. A ".json" file is an animation when imported, or in 3D a material.
std::optional<std::string> asset_type_for(const std::filesystem::path& file, Dimension dimension = Dimension::Two);
// "textures", "sounds", ... : used for the ID and the folder of a new asset.
std::string asset_folder(std::string_view type);
// folder/slug, with a number at the end when the ID or a file of that name exists.
AssetId free_asset_id(const AssetManager& assets, std::string_view folder, std::string_view name,
                      std::string_view extension);

// Copies the file into the project, unless it is already there, adds it to the manifest and saves the manifest.
// `type` empty: decided by the file name. In a 3D project, pictures become images for materials instead of textures.
// A file that is in the manifest already gives its existing ID.
// The images of a Tiled map and its external tilesets are imported too.
// The files a glTF model uses are copied next to it.
Result<AssetId> import_asset(AssetManager& assets, const std::filesystem::path& file, std::string type = {},
                             Dimension dimension = Dimension::Two);

// Writes a new text file into the project and registers it.
Result<AssetId> create_text_asset(AssetManager& assets, const std::string& type, std::string_view name,
                                  std::string_view extension, std::string_view text);
std::string script_template(std::string_view name, Dimension dimension = Dimension::Two);
// The script "scripts/character", and actions and axes for it in project.json. What exists already stays as it is.
Result<AssetId> need_character_script(AssetManager& assets, Project& project);
std::string material_template();
bool is_material(const Json& json);  // or another JSON file, such as an animation
// "color", "data" or "normal", guessed from words in a file name such as "bark_normal".
std::string guess_image_usage(std::string_view file_name);

}  // namespace maze::editor

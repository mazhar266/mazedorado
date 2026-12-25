#pragma once
// Makes and changes the files of a project folder: new projects, imported assets, new scripts.
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/result.hpp"

namespace maze {
class AssetManager;
}

namespace maze::editor {

// UTF-8 text for messages and input fields, on every system.
std::string path_text(const std::filesystem::path& path);
std::filesystem::path path_from_text(std::string_view text);

struct NewProject {
    std::filesystem::path dir;  // created if missing; must not contain a project
    std::string name;
    int width = 640;
    int height = 360;
};

// project.json, assets.json and an empty start scene with a camera.
Result<void> create_project(const NewProject& project);
bool is_project(const std::filesystem::path& dir);

// "My Tank (1)" -> "my-tank-1". Only characters that are allowed in an asset ID; never empty.
std::string make_slug(std::string_view text);

// Manifest type for a file name, or nullopt. Every ".json" file is an animation when imported.
std::optional<std::string> asset_type_for(const std::filesystem::path& file);
// "textures", "sounds", ... : used for the ID and the folder of a new asset.
std::string asset_folder(std::string_view type);
// folder/slug, with a number at the end when the ID or a file of that name exists.
AssetId free_asset_id(const AssetManager& assets, std::string_view folder, std::string_view name,
                      std::string_view extension);

// Copies the file into the project, unless it is already there, adds it to the manifest and saves the manifest.
// `type` empty: decided by the file name. A file that is in the manifest already gives its existing ID.
// The images of a Tiled map and its external tilesets are imported too.
Result<AssetId> import_asset(AssetManager& assets, const std::filesystem::path& file, std::string type = {});

// Writes a new text file into the project and registers it.
Result<AssetId> create_text_asset(AssetManager& assets, const std::string& type, std::string_view name,
                                  std::string_view extension, std::string_view text);
std::string script_template(std::string_view name);

}  // namespace maze::editor

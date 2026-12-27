#pragma once
// The files of a new 3D project, and the scripts that the editor writes. Text as it is written, so that the files are
// easy to read and to change by hand.
#include <string_view>

namespace maze::editor {

std::string_view playground_scene();   // a hero to walk with, and things to push and to climb
std::string_view character_script();   // for a CharacterController3D with an entity "body" below it
std::string_view camera_script();      // follows the entity "hero"
std::string_view playground_input();   // "input" of project.json for these scripts

}  // namespace maze::editor

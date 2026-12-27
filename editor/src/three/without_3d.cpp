// In place of the other files of this folder when the engine is built without 3D (MAZE_ENABLE_3D=OFF). 3D projects
// cannot be opened then, so none of these is used.
#include "maze/assets/asset_manager.hpp"
#include "maze/render2d/renderer.hpp"
#include "three/imgui_gpu.hpp"
#include "three/previews.hpp"
#include "three/scene_3d.hpp"

namespace maze::editor {

bool built_with_3d() { return false; }
std::unique_ptr<SceneQueries3D> SceneQueries3D::create(AssetManager&) { return nullptr; }
std::unique_ptr<Previews3D> Previews3D::create(Engine&) { return nullptr; }
Result<std::unique_ptr<ImGuiGpu>> ImGuiGpu::create(Renderer2D&) { return Error{"this program was built without 3D"}; }
void lose_graphics(Renderer2D&) {}

}  // namespace maze::editor

#pragma once
// A small world for tests of the scene renderer: a registry, assets that are made by functions instead of files, and
// pictures that can be read back.
#include <doctest/doctest.h>

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../support/temp_dir.hpp"
#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/gpu/device.hpp"
#include "maze/model/model.hpp"
#include "maze/render3d/components.hpp"
#include "maze/render3d/scene_renderer.hpp"

namespace maze::test3d {

// The device of all tests in this program, with validation. nullptr if this machine has none: then the test must
// return. With MAZE_GPU_TESTS=require in the environment that is a failure.
gpu::Device* device();
void expect_no_messages(gpu::Device& device);

template <class T> T must(Result<T> result) {
    if (!result) FAIL(result.error());
    return std::move(result).value();
}
inline void must(const Result<void>& result) {
    if (!result) FAIL(result.error());
}

struct Picture {  // linear for the lit picture; 0 to 1 as stored for the finished one
    int width = 0, height = 0;
    std::vector<std::array<float, 4>> pixels;
    Vec3 at(int x, int y) const {
        const auto& p =
            pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
        return {p[0], p[1], p[2]};
    }
    float gray(int x, int y) const {
        const Vec3 c = at(x, y);
        return (c.x + c.y + c.z) / 3.0f;
    }
    void save(const std::string& name) const;  // PNG in the working directory, to look at
};
float difference(const Picture& a, const Picture& b);  // mean over all pixels and channels

// Settings without anything that needs several frames or changes a colour.
RenderSettings3D plain_settings();

class World {
public:
    explicit World(gpu::Device& device, int width = 160, int height = 120,
                   RenderSettings3D settings = plain_settings());
    ~World();

    // Assets: the function runs again at each reload.
    void image(const std::string& id, std::function<Result<ImageData>()> make);
    void material(const std::string& id, std::function<Result<MaterialData>()> make);
    void model(const std::string& id, std::function<Result<ModelData>()> make);
    void open_assets();  // after the last of them, before drawing
    // Loads all of them and keeps them. AssetManager::wait_all only waits for what somebody has asked for already, and
    // the renderer asks when it draws: on a slow machine things are then missing in the first pictures.
    void load_all();

    Entity add(Vec3 position, Vec3 rotation = {}, Vec3 scale = {1, 1, 1});
    Entity shape(MeshShape shape, Vec3 position, Vec3 scale = {1, 1, 1}, const std::string& material = {});
    // No sky, no tone mapping: only the lights count.
    Environment& dark();
    void look(Vec3 from, Vec3 to, float fov = 60.0f);

    void draw(int frames = 1);
    Picture lit();  // before tone mapping, of the last draw
    Picture finished();  // what is shown

    gpu::Device& device;
    int width, height;
    TempDir dir;
    JobSystem jobs{3};
    EventBus events;
    AssetManager assets{jobs, events};
    Registry registry;
    View3D view;
    std::map<std::string, std::function<Result<ImageData>()>> images;
    std::map<std::string, std::function<Result<MaterialData>()>> materials;
    std::map<std::string, std::function<Result<ModelData>()>> models;
    ImagePrepare prepare;  // for assets of type image; set it before they load
    ImageFinish finish;  // the same
    std::function<std::span<const Mat4>(Entity)> node_matrices;
    std::unique_ptr<SceneRenderer3D> renderer;
    gpu::Texture target;
    std::function<void(int)> before_frame;

private:
    std::string list_;
    Entity environment_;
    std::vector<AssetHandle<MaterialData>> loaded_materials_;
    std::vector<AssetHandle<ModelData>> loaded_models_;
};

ImageData make_image(int width, int height, ImageUsage usage, const std::function<Color(int, int)>& color);
MaterialData make_material(Color color, float metallic, float roughness);
MeshRenderer model_renderer(const std::string& id);
// A square rod along +y from 0 to `height`, 2 joints: the lower half follows the first one.
ModelData bending_rod(float height, float thickness);

}  // namespace maze::test3d

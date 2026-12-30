#pragma once
// Models, materials and images on the graphics card. Everything is uploaded when it is first drawn. The keys are the
// objects of the AssetManager: hot reload makes a new object, so the old upload ends by itself with the old object.
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "maze/assets/asset_manager.hpp"
#include "maze/gpu/device.hpp"
#include "maze/model/model.hpp"
#include "scene_pictures.hpp"
#include "scene_shared.hpp"

namespace maze::scene {

struct GpuPart {
    std::uint32_t id = 0;  // of all parts that exist; for sorting
    std::int32_t vertex_offset = 0;
    std::vector<MeshLod> lods;  // with first_index in the buffer of the model
    Aabb bounds;
    std::vector<Aabb> joint_bounds;
    bool skinned = false;
};
struct GpuModel {
    struct Draw {
        int node = 0;
        int skin = -1;
        int material = -1;
        std::uint32_t part = 0;
        int place = -1;  // in `places`; -1: at the node itself
    };
    std::weak_ptr<const ModelData> source;  // empty for the simple shapes
    std::string error;                      // nothing could be uploaded
    gpu::Buffer positions, rest, joints, indices;
    std::uint64_t bytes = 0;  // of the buffers
    std::vector<GpuPart> parts;
    std::vector<Draw> draws;
    std::vector<Mat4> rest_pose;  // of all nodes
    std::vector<Mat4> places;  // of instances, relative to their node
    // For skins: first joint in the list of all joints of the model.
    std::vector<std::uint32_t> skin_offset;
    std::uint32_t joint_count = 0;
};

// Places in space2, which all materials share: t0 to t4 are the pictures of glTF.
inline constexpr std::uint32_t kMaterialPictures = 14;
gpu::BindGroupLayout material_layout();

struct GpuMaterial {
    std::uint32_t id = 0;
    gpu::BindGroup group;
    gpu::Buffer constants;
    bool mask = false, blend = false, double_sided = false;
    bool rich = false;    // needs more than the model of glTF
    bool leaves = false;  // rich, and nothing but a plant
    bool ground = false;  // has layers
    bool wind = false;    // moves in the wind
    bool full_mesh = false;  // no simpler meshes: a flat sheet would become two triangles, which cannot have folds
    float reach = 0;      // metres that the wind can move a vertex, for an object without scale
    std::weak_ptr<const MaterialData> source;
    std::vector<const ImageData*> images;  // that the group was made with
    std::vector<bool> failed;
    std::uint64_t checked = 0;                 // in this frame already
    bool ready = false;
    bool fade = false;
};

class Resources {
public:
    Resources(gpu::Device& device, AssetManager& assets)
        : device_(device), assets_(assets), pictures_(Pictures::of(device)) {}
    ~Resources();
    Resources(const Resources&) = delete;
    Resources& operator=(const Resources&) = delete;
    // The layout whose space2 is the material.
    Result<void> init(gpu::PipelineLayout scene_layout);

    // Frees what nobody has any more. `everything`: upload all that is asked for in this frame, for the start of a scene.
    // Otherwise there is a limit per frame; what does not fit any more is not there yet, and comes in the next frame.
    void begin_frame(std::uint64_t frame, bool everything);

    const GpuModel& shape(MeshShape shape);
    const GpuModel* model(const std::shared_ptr<const ModelData>& data);  // nullptr: not in this frame
    // nullptr while images are still loading, or not in this frame. `fade`: draw it transparent, whatever the material says.
    const GpuMaterial* material(const std::shared_ptr<const MaterialData>& data, bool fade);
    const GpuMaterial* default_material(bool fade) { return material(default_, fade); }
    const GpuMaterial* missing_material(bool fade) { return material(missing_, fade); }
    // Changes whenever something that was given out is gone or replaced. Pointers from before may not be used then.
    std::uint64_t epoch() const { return epoch_; }
    // For a material that is used without asking for it in every picture: sees whether its pictures are new.
    void refresh(const GpuMaterial& material);
    enum class Upload { Done, Failed, Later };
    Upload image(const std::shared_ptr<const ImageData>& data, gpu::Texture& texture);

    void set_texture_detail(float detail);  // loads the pictures again if it changes how they look

    std::uint64_t texture_memory() const { return pictures_->bytes(); }  // of everything that uses the device
    std::uint64_t mesh_memory() const { return mesh_bytes_; }

    gpu::Texture white() const { return white_; }
    gpu::Texture missing_picture() const { return magenta_; }

private:
    Result<void> upload(GpuModel& model, std::span<const Mesh* const> meshes);
    void destroy(const GpuModel& model);
    void destroy(const GpuMaterial& material);
    bool may_upload(std::uint64_t bytes);
    void rebuild(GpuMaterial& material, const MaterialData& data, bool fade);

    gpu::Device& device_;
    AssetManager& assets_;
    gpu::PipelineLayout layout_;
    gpu::Texture white_, magenta_;
    std::shared_ptr<const MaterialData> default_, missing_;
    std::unordered_map<int, GpuModel> shapes_;
    std::unordered_map<const ModelData*, GpuModel> models_;
    std::unordered_map<const MaterialData*, std::array<GpuMaterial, 2>> materials_;
    std::shared_ptr<Pictures> pictures_;
    std::uint64_t mesh_bytes_ = 0;
    std::uint32_t next_part_ = 1;
    std::uint32_t next_material_ = 1;
    std::uint64_t frame_ = 0;
    static constexpr std::uint64_t kBytesPerFrame = 24u << 20;  // about 3 ms on a common card
    std::uint64_t epoch_ = 1;
    std::uint64_t uploaded_ = 0;
    bool everything_ = true;
};

}  // namespace maze::scene

#pragma once
// glTF models, materials and images as plain data in memory. Nothing here needs a graphics card: the renderer uploads
// this data, and physics and animation read it directly. Data is never changed after loading, so any thread may read it.
//
// Files can come from anywhere: a broken one gives an error, and one that would need far more memory than its size
// suggests is refused.
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/math3d.hpp"
#include "maze/core/result.hpp"
#include "maze/model/shapes.hpp"

namespace maze {

// --- Images --------------------------------------------------------------------------------------------------

enum class ImageUsage { Color, Data, Normal, Hdr };  // Color: sRGB; the others are linear
enum class ImageFilter { Linear, Nearest };
enum class ImageWrap { Repeat, Clamp };

// A picture as a graphics card wants it: all levels, each with half the size of the one before, down to 1 x 1.
enum class ImageEncoding {
    Rgba8,  // 4 x 8 bit
    RgbaHalf,  // 4 x 16 bit float
    Bc7,  // 16 bytes for 4 x 4 pixels, all four channels
    Bc5,  // 16 bytes for 4 x 4 pixels, red and green only
};
struct PreparedImage {
    ImageEncoding encoding = ImageEncoding::Rgba8;
    int width = 0;
    int height = 0;
    std::vector<std::vector<std::byte>> levels;  // tightly packed; the largest first
};

struct ImageData {  // manifest type "image"; rows from top to bottom, tightly packed
    int width = 0;
    int height = 0;
    bool is_float = false;  // false: 4 x 8 bit per pixel; true: 4 x 32 bit float (Hdr)
    std::vector<std::byte> pixels;  // the full size only, always there
    ImageUsage usage = ImageUsage::Color;
    ImageFilter filter = ImageFilter::Linear;
    ImageWrap wrap = ImageWrap::Repeat;
    std::shared_ptr<const PreparedImage> prepared;  // only with an ImagePrepare, see register_model_assets
};
inline constexpr int kMaxImageSize = 16384;  // pixels in each direction

// PNG and JPG, and .hdr for the usage Hdr.
Result<ImageData> decode_image_data(std::span<const std::byte> file, ImageUsage usage);

// Slow work on a decoded picture that should be done while an asset loads, such as `prepared`. Called on worker threads,
// for several pictures at once. An error, or an exception, makes the asset fail; it can also leave the picture as it is.
using ImagePrepare = std::function<Result<void>(ImageData&)>;

// --- Materials -----------------------------------------------------------------------------------------------

struct ImageRef {  // at most one of `asset` and `embedded` is set
    AssetId asset;  // from a material file
    std::shared_ptr<const ImageData> embedded;  // from a model
    int uv_set = 0;  // 0: Vertex::uv, 1: Vertex::uv2
    AssetHandle<ImageData> handle;  // for `asset`: keeps the image loaded as long as the material
    bool empty() const { return asset.empty() && !embedded; }
    const ImageData* get() const { return embedded ? embedded.get() : handle.get(); }  // nullptr until loaded
};

enum class AlphaMode { Opaque, Mask, Blend };

struct MaterialData {  // manifest type "material"; the meaning of each value is that of glTF
    Vec4 base_color{1, 1, 1, 1};  // linear, like emissive
    Vec3 emissive;  // multiplied with emissive_strength already
    float metallic = 0.0f;
    float roughness = 1.0f;
    float normal_scale = 1.0f;
    float occlusion_strength = 1.0f;
    float alpha_cutoff = 0.5f;
    ImageRef base_color_image, metallic_roughness_image, normal_image, occlusion_image, emissive_image;
    AlphaMode alpha_mode = AlphaMode::Opaque;
    bool double_sided = false;
    // For all images: uv_offset + turn(uv * uv_scale), see transform_uv.
    Vec2 uv_scale{1, 1};
    Vec2 uv_offset;
    float uv_rotation = 0.0f;  // degrees
};
Vec2 transform_uv(const MaterialData& material, Vec2 uv);  // what the shader has to do

// The JSON of a material file. The images are not loaded: only the asset type "material" sets ImageRef::handle.
Result<MaterialData> parse_material(const Json& json);

// --- Meshes --------------------------------------------------------------------------------------------------

struct Vertex {
    Vec3 position;
    Vec3 normal;
    Vec4 tangent;  // w: 1 or -1. The bitangent is cross(normal, tangent) * w and points to the top of the picture
    Vec2 uv;  // 0, 0 is the top left corner of a picture
    Vec2 uv2;
    Color color;  // linear
    bool operator==(const Vertex&) const = default;
};

struct VertexSkin {
    std::array<std::uint16_t, 4> joints{};  // places in Skin::joints
    std::array<float, 4> weights{};  // their sum is 1
    bool operator==(const VertexSkin&) const = default;
};

struct MeshLod {
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    float error = 0.0f;  // how far the surface may be from the full mesh, in the units of its positions; rising
    bool operator==(const MeshLod&) const = default;
};

struct MeshPart {  // one draw call: a glTF primitive
    std::vector<Vertex> vertices;
    std::vector<VertexSkin> skin;  // empty, or one per vertex
    std::vector<std::uint32_t> indices;  // triangles, front side counter-clockwise; all levels of detail
    std::vector<MeshLod> lods;  // the first is the full mesh, never empty; at most kMaxLods
    int material = -1;  // index in ModelData::materials; -1: the default material
    Aabb bounds;
    // By joint of the skin: the box around the vertices that it moves, in the space of the mesh. Empty boxes for joints
    // that move nothing. The box around an animated part is the sum of transform(node matrix * inverse_bind, box).
    std::vector<Aabb> joint_bounds;
};
inline constexpr std::size_t kMaxLods = 8;

struct Mesh {
    std::string name;
    std::vector<MeshPart> parts;
    Aabb bounds;
};

// --- Models --------------------------------------------------------------------------------------------------

struct ModelNode {
    std::string name;
    int parent = -1;  // always smaller than the node's own index
    Pose local;  // the options scale and rotation are in the nodes without parent
    int mesh = -1;
    int skin = -1;  // a mesh with a skin is placed by its joints alone, not by this node
};

struct Skin {
    std::string name;
    std::vector<int> joints;  // nodes
    std::vector<Mat4> inverse_bind;  // one per joint
};

enum class Interpolation { Step, Linear, Cubic };
enum class ChannelPath { Position, Rotation, Scale };

struct AnimationChannel {
    int node = 0;
    ChannelPath path = ChannelPath::Position;
    Interpolation interpolation = Interpolation::Linear;
    std::vector<float> times;  // seconds, rising; never empty
    std::vector<Vec4> values;  // rotation: x, y, z, w. Cubic: in-tangent, value, out-tangent for each time
};

// A moment with a name, such as a step or a hit. From the option `events` of the manifest, not from the glTF file.
struct AnimationEvent {
    float time = 0.0f;  // seconds, from 0 to the duration
    std::string name;
    int number = 0;  // how many events with the same name come before it in this animation
    bool operator==(const AnimationEvent&) const = default;
};

struct ModelAnimation {
    std::string name;  // never empty: "animation_<index>" when the file gives none
    float duration = 0.0f;
    std::vector<AnimationChannel> channels;
    std::vector<AnimationEvent> events;  // by time
};

struct ModelData {  // manifest type "model"
    std::vector<ModelNode> nodes;
    std::vector<Mesh> meshes;
    std::vector<MaterialData> materials;  // in file order: the slots of MeshRenderer.materials
    std::vector<std::string> material_names;
    std::vector<Skin> skins;
    std::vector<ModelAnimation> animations;
    Aabb bounds;  // of all nodes in their rest pose

    // The first one with this name, -1 when missing.
    int find_node(std::string_view name) const;
    int find_animation(std::string_view name) const;
};

// Matrices of all nodes from local poses, one per node. Matrices, not Pose: joints of a model may be skewed.
std::vector<Mat4> node_matrices(const ModelData& model, std::span<const Pose> local);
void node_matrices(const ModelData& model, std::span<const Pose> local, std::vector<Mat4>& result);

// Position, rotation and scale of an affine matrix. Skew is left out; a mirrored matrix gets a negative scale in x.
Pose pose_from_matrix(const Mat4& matrix);

// Reads .glb and .gltf, with the options `scale`, `rotation` and `events` of the manifest. Any thread; the asset type "model"
// calls it on a worker. What it leaves out is said in one warning in the log.
Result<ModelData> parse_model(const AssetSource& source, const ImagePrepare& prepare = {});

// "image", "material", "model". `prepare` is called for every picture, also for those inside of models, after it is
// decoded. Hot reload calls it again for the new picture.
void register_model_assets(AssetManager& assets, ImagePrepare prepare = {});

}  // namespace maze

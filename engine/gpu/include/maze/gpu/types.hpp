#pragma once
// Plain descriptions used by gpu::Device. No type of the library below (NRI) is visible here.
//
// Binding rules, the same for Slang and C++:
//   - `space0` holds only the push constants: [[vk::push_constant]] ConstantBuffer<T> x : register(b0, space0)
//   - `space1` and up are bind groups. The number in the shader is the number in C++:
//     Texture2D t : register(t3, space2) is slot 3 of a group that is bound with bind_group(2, ...).
//   - Registers are written HLSL style: t textures and read-only buffers, s samplers, b constant buffers,
//     u storage buffers and storage textures. Each kind counts from 0. The build turns them into Vulkan bindings.
//     An array without a fixed size (bindless) must be the last `t` binding of its space.
//   - Matrices are column-major. float3 followed by float is packed in structured buffers as in C++; in constant
//     buffers and push constants a member never crosses a multiple of 16 bytes, so pad C++ structures by hand.
//
// Coordinates: clip space y is up, texture and framebuffer origin is the top left, depth goes from 0 to 1.
// The engine uses reversed depth: clear to 0, compare with GreaterEqual.
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

#include "maze/core/math.hpp"

namespace maze::gpu {

// Small value that names an object of the Device. Copying it does not copy the object, and the object lives until
// Device::destroy or the end of the Device. Using a handle after destroy is reported in the log and has no effect.
template <class Tag> struct Handle {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;  // 0: no object
    explicit operator bool() const { return generation != 0; }
    bool operator==(const Handle&) const = default;
};
using Buffer = Handle<struct BufferTag>;
using Texture = Handle<struct TextureTag>;
using Sampler = Handle<struct SamplerTag>;
using PipelineLayout = Handle<struct PipelineLayoutTag>;
using Pipeline = Handle<struct PipelineTag>;
using BindGroup = Handle<struct BindGroupTag>;

template <class E> struct IsFlags : std::false_type {};
template <class E>
    requires IsFlags<E>::value
constexpr E operator|(E a, E b) {
    using U = std::underlying_type_t<E>;
    return static_cast<E>(static_cast<U>(a) | static_cast<U>(b));
}
template <class E>
    requires IsFlags<E>::value
constexpr E& operator|=(E& a, E b) {
    return a = a | b;
}
template <class E>
    requires IsFlags<E>::value
constexpr bool has(E set, E flags) {  // all of `flags`
    using U = std::underlying_type_t<E>;
    return (static_cast<U>(set) & static_cast<U>(flags)) == static_cast<U>(flags);
}

// --- device ------------------------------------------------------------------

enum class Backend : std::uint8_t {
    Auto,     // Direct3D 12 on Windows, otherwise Vulkan. Windows falls back to Vulkan.
    Vulkan,   // also macOS, through MoltenVK
    Direct3D12,
};
const char* to_string(Backend backend);

enum class AdapterKind : std::uint8_t { Unknown, Software, Virtual, Integrated, Discrete };

// What this machine can do. Renderers choose their path from this; everything below is false or 0 if missing.
struct Capabilities {
    Backend backend = Backend::Auto;  // never Auto in a report
    std::string adapter;
    AdapterKind adapter_kind = AdapterKind::Unknown;
    std::uint64_t video_memory = 0;   // bytes; 0 on many integrated GPUs, which use system memory
    int shader_model = 0;             // 65 means 6.5

    bool mesh_shaders = false;        // ShaderStage::Mesh and Amplification, draw_mesh_tasks
    bool ray_tracing = false;         // ray tracing pipelines
    bool ray_query = false;           // rays from any shader
    bool bindless = false;            // Binding::bindless
    bool draw_indirect_count = false; // the count buffer of the indirect draws
    bool draw_parameters = false;     // base vertex, base instance and draw index in shaders
    bool async_compute = false;       // the adapter has a separate compute queue
    bool texture_compression_bc = false;
    bool texture_compression_astc = false;
    bool timestamps = false;
    bool sampler_min_max = false;     // Reduction::Min and Max, for depth pyramids
    bool wave_operations = false;

    std::uint32_t max_texture_size = 0;
    std::uint32_t max_texture_3d_size = 0;
    std::uint32_t max_texture_layers = 0;
    std::uint32_t max_color_targets = 0;
    std::uint32_t max_push_constants = 0;       // bytes; 128 is safe everywhere
    std::uint32_t max_constant_buffer_range = 0;
    std::uint32_t max_bindless_textures = 0;    // per bind group
    std::uint32_t max_draw_indirect = 0;
    std::uint32_t max_compute_group_size = 0;   // invocations
    float max_anisotropy = 1.0f;
};

struct DeviceConfig {
    Backend backend = Backend::Auto;
    std::string adapter = {};     // part of the adapter's name; empty takes the fastest kind
    bool allow_software = true;   // a CPU renderer is better than no picture, and tests use one
    // Checks every call and reports mistakes to the log. Slow, for development. See Device::validation_messages.
    bool validation = false;
    int frames_in_flight = 2;     // 1 to 4: how far the CPU may run ahead of the GPU
};

// --- resources ---------------------------------------------------------------

enum class Format : std::uint8_t {
    Unknown,
    R8Unorm,
    RG8Unorm,
    RGBA8Unorm,
    RGBA8Srgb,
    BGRA8Unorm,
    BGRA8Srgb,
    R16Uint,
    R16Float,
    RG16Unorm,
    RG16Float,
    RGBA16Unorm,
    RGBA16Float,
    R32Uint,
    R32Float,
    RG32Uint,
    RG32Float,
    RGB32Float,
    RGBA32Uint,
    RGBA32Float,
    RGB10A2Unorm,
    RG11B10Float,
    BC1Unorm,
    BC1Srgb,
    BC3Unorm,
    BC3Srgb,
    BC4Unorm,
    BC5Unorm,
    BC6HFloat,
    BC7Unorm,
    BC7Srgb,
    Depth16,
    Depth32Float,
    Depth32FloatStencil8,
};
struct FormatInfo {
    std::uint32_t block_bytes = 0;  // of one pixel, or of one block of a compressed format
    std::uint32_t block_size = 1;   // 4 for the BC formats
    bool depth = false;
    bool stencil = false;
    bool srgb = false;
};
FormatInfo format_info(Format format);

enum class BufferUsage : std::uint8_t {
    None = 0,
    Vertex = 1,
    Index = 2,
    Constant = 4,
    ShaderRead = 8,      // StructuredBuffer, ByteAddressBuffer
    ShaderWrite = 16,    // RWStructuredBuffer, RWByteAddressBuffer
    Indirect = 32,
};
template <> struct IsFlags<BufferUsage> : std::true_type {};

enum class Memory : std::uint8_t {
    Device,    // fast for the GPU; filled through Device::update_buffer or a shader
    Upload,    // written by the CPU through Device::mapped, read by the GPU
    Readback,  // written by the GPU, read by the CPU through Device::mapped
};

struct BufferDesc {
    std::uint64_t size = 0;
    BufferUsage usage = BufferUsage::None;
    Memory memory = Memory::Device;
    std::string name = {};       // for the log and for graphics debuggers
};

enum class TextureUsage : std::uint8_t {
    None = 0,
    ShaderRead = 1,
    ShaderWrite = 2,
    ColorTarget = 4,
    DepthTarget = 8,
};
template <> struct IsFlags<TextureUsage> : std::true_type {};

enum class TextureType : std::uint8_t { Texture2D, Texture3D, Cube };

struct TextureDesc {
    TextureType type = TextureType::Texture2D;
    Format format = Format::RGBA8Unorm;
    int width = 1;
    int height = 1;
    int depth = 1;    // only Texture3D
    int layers = 1;   // Cube: a multiple of 6
    int mips = 1;     // 0: all down to 1x1. Only filled as far as the initial data goes.
    int samples = 1;  // 1, 2, 4 or 8
    TextureUsage usage = TextureUsage::ShaderRead;
    std::string name = {};
};
int mip_count(int width, int height, int depth = 1);

struct TextureRegion {
    int mip = 0;
    int layer = 0;
    int x = 0;
    int y = 0;
    int z = 0;
    int width = 0;    // 0: up to the edge of the mip level
    int height = 0;
    int depth = 0;
};

enum class Filter : std::uint8_t { Nearest, Linear };
enum class AddressMode : std::uint8_t { Repeat, MirroredRepeat, ClampToEdge };
enum class Compare : std::uint8_t { None, Always, Never, Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual };
enum class Reduction : std::uint8_t { Average, Min, Max };
struct SamplerDesc {
    Filter min = Filter::Linear;
    Filter mag = Filter::Linear;
    Filter mip = Filter::Linear;
    AddressMode address_u = AddressMode::Repeat;
    AddressMode address_v = AddressMode::Repeat;
    AddressMode address_w = AddressMode::Repeat;
    int anisotropy = 1;                   // clamped to what the adapter can do
    Compare compare = Compare::None;      // for shadow maps
    Reduction reduction = Reduction::Average;
    float min_lod = 0.0f;
    float max_lod = 1000.0f;
    std::string name = {};
};

// How the GPU uses a resource from now on. Read states of buffers may be combined; every other state stands alone.
enum class State : std::uint32_t {
    Undefined = 0,           // contents are lost
    VertexBuffer = 1,
    IndexBuffer = 2,
    ConstantBuffer = 4,
    IndirectBuffer = 8,
    ShaderReadGraphics = 16, // any graphics stage
    ShaderReadCompute = 32,
    ShaderRead = 48,
    ShaderWriteGraphics = 64,
    ShaderWriteCompute = 128,
    ColorTarget = 256,
    DepthWrite = 512,
    DepthRead = 1024,        // depth test without writing, and reading in shaders
    CopySource = 2048,
    CopyDestination = 4096,
    Present = 8192,
    ResolveTarget = 16384,   // ColorAttachment::resolve
};
template <> struct IsFlags<State> : std::true_type {};

// --- shaders and pipelines ---------------------------------------------------

enum class ShaderStage : std::uint8_t { Vertex, Fragment, Compute, Amplification, Mesh };

// Made by maze_add_shaders in CMake. Holds the code of every backend this platform has; views must outlive the use.
struct ShaderCode {
    ShaderStage stage = ShaderStage::Vertex;
    const char* entry = "";
    std::span<const std::byte> spirv = {};
    std::span<const std::byte> dxil = {};
};

enum class BindingType : std::uint8_t {
    ConstantBuffer,    // b
    StructuredBuffer,  // t, also ByteAddressBuffer
    Texture,           // t
    StorageBuffer,     // u
    StorageTexture,    // u
    Sampler,           // s
};
struct Binding {
    BindingType type = BindingType::Texture;
    std::uint32_t slot = 0;    // register number
    std::uint32_t count = 1;   // more than 1: an array
    // Array whose elements may be missing or change while the group is in use; `count` is the largest size.
    // Shaders index it with NonUniformResourceIndex. Needs Capabilities::bindless.
    bool bindless = false;
};
struct BindGroupLayout {
    std::vector<Binding> bindings = {};
};
struct PipelineLayoutDesc {
    std::uint32_t push_constants = 0;           // bytes, a multiple of 4
    std::vector<BindGroupLayout> groups = {};   // groups[0] is space1
    std::string name = {};
};

struct BufferBinding {
    Buffer buffer = {};
    std::uint64_t offset = 0;  // constant buffers: a multiple of 256; structured buffers: of the stride and of 16
    std::uint64_t size = 0;    // 0: up to the end
    std::uint32_t stride = 0;  // element size of a structured buffer; 0 for ByteAddressBuffer
};
struct TextureView {
    Texture texture = {};
    int mip = 0;
    int mips = 0;              // 0: all the rest. Storage textures and targets always use one.
    int layer = 0;
    int layers = 0;            // 0: all the rest
    bool array = false;        // the shader declares Texture2DArray or TextureCubeArray
    Format format = Format::Unknown;  // Unknown: that of the texture; or its variant with or without sRGB
};
// One element of a bind group; fill in the member that belongs to the binding's type.
struct BindGroupEntry {
    BindingType type = BindingType::Texture;
    std::uint32_t slot = 0;
    std::uint32_t element = 0;  // index in an array
    BufferBinding buffer = {};
    TextureView texture = {};
    Sampler sampler = {};

    static BindGroupEntry constants(std::uint32_t slot, BufferBinding b) {
        return {BindingType::ConstantBuffer, slot, 0, b, {}, {}};
    }
    static BindGroupEntry structured(std::uint32_t slot, BufferBinding b) {
        return {BindingType::StructuredBuffer, slot, 0, b, {}, {}};
    }
    static BindGroupEntry storage(std::uint32_t slot, BufferBinding b) {
        return {BindingType::StorageBuffer, slot, 0, b, {}, {}};
    }
    static BindGroupEntry sampled(std::uint32_t slot, TextureView t, std::uint32_t element = 0) {
        return {BindingType::Texture, slot, element, {}, t, {}};
    }
    static BindGroupEntry storage(std::uint32_t slot, TextureView t) {
        return {BindingType::StorageTexture, slot, 0, {}, t, {}};
    }
    static BindGroupEntry sampling(std::uint32_t slot, Sampler s) { return {BindingType::Sampler, slot, 0, {}, {}, s}; }
};

struct VertexAttribute {
    std::uint32_t location = 0;  // the semantic in the shader is ATTR<location>
    Format format = Format::RGB32Float;
    std::uint32_t offset = 0;
    std::uint32_t buffer = 0;    // slot of set_vertex_buffer
};
struct VertexBufferLayout {
    std::uint32_t stride = 0;
    bool per_instance = false;
};

enum class Topology : std::uint8_t { Triangles, TriangleStrip, Lines, LineStrip, Points };
enum class Cull : std::uint8_t { None, Front, Back };
enum class Blend : std::uint8_t {
    None,           // replace
    Alpha,          // straight alpha
    Premultiplied,  // colour already multiplied with alpha
    Additive,
    Multiply,
};
struct ColorTargetDesc {
    Format format = Format::RGBA8Unorm;
    Blend blend = Blend::None;
};
struct DepthDesc {
    Format format = Format::Unknown;             // Unknown: no depth target
    Compare compare = Compare::GreaterEqual;     // reversed depth; None: no test
    bool write = true;
    float bias = 0.0f;                           // negative moves away from the camera with reversed depth
    float slope_bias = 0.0f;
};
struct GraphicsPipelineDesc {
    PipelineLayout layout = {};
    // Vertex and Fragment, or Mesh with optional Amplification and Fragment. Fragment may be missing for depth only.
    std::vector<ShaderCode> shaders = {};
    std::vector<VertexAttribute> attributes = {};
    std::vector<VertexBufferLayout> vertex_buffers = {};
    Topology topology = Topology::Triangles;
    Cull cull = Cull::Back;  // front faces are counter-clockwise on the screen, as in glTF
    bool wireframe = false;
    bool depth_clamp = false;
    int samples = 1;
    std::vector<ColorTargetDesc> colors = {};
    DepthDesc depth = {};
    std::string name = {};
};
struct ComputePipelineDesc {
    PipelineLayout layout = {};
    ShaderCode shader = {};
    std::string name = {};
};

// --- commands ----------------------------------------------------------------

enum class Load : std::uint8_t { Clear, Keep };
enum class Store : std::uint8_t { Keep, Discard };
struct ColorAttachment {
    TextureView view = {};  // one mip level
    Load load = Load::Clear;
    Store store = Store::Keep;
    float clear[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    TextureView resolve = {};  // multisampled `view`: where the averaged picture goes, in state ResolveTarget
};
struct DepthAttachment {
    TextureView view = {};
    Load load = Load::Clear;
    Store store = Store::Keep;
    float clear = 0.0f;  // the far end with reversed depth
    bool read_only = false;  // the texture is in state DepthRead
};
struct RenderPass {
    std::vector<ColorAttachment> colors = {};
    DepthAttachment depth = {};  // unused without view.texture
};

// The layouts that the GPU reads from an indirect buffer. Compute shaders write the same structures.
struct DrawArguments {
    std::uint32_t vertex_count = 0;
    std::uint32_t instance_count = 1;
    std::uint32_t first_vertex = 0;
    std::uint32_t first_instance = 0;
};
struct DrawIndexedArguments {
    std::uint32_t index_count = 0;
    std::uint32_t instance_count = 1;
    std::uint32_t first_index = 0;
    std::int32_t vertex_offset = 0;
    std::uint32_t first_instance = 0;
};
struct DispatchArguments {
    std::uint32_t x = 1;
    std::uint32_t y = 1;
    std::uint32_t z = 1;
};
struct IndirectDraw {
    Buffer arguments = {};
    std::uint64_t offset = 0;
    std::uint32_t max_count = 1;
    Buffer count = {};  // optional; holds the real number of draws. Needs draw_indirect_count.
    std::uint64_t count_offset = 0;
};

// Part of a buffer that is written by the CPU and only valid during the current frame.
struct TransientData {
    Buffer buffer = {};
    std::uint64_t offset = 0;
    std::span<std::byte> bytes = {};
};

// How long the part between begin_label and end_label took.
struct Timing {
    std::string name;
    int depth = 0;  // labels around this one; 0 is the whole frame, which has the name "frame"
    double gpu_ms = 0.0;
    double cpu_ms = 0.0;  // recording the commands
};
struct FrameTimings {
    std::uint64_t frame = 0;  // 0: nothing measured yet
    std::vector<Timing> labels = {};  // in the order of begin_label
};

// Pixels in CPU memory, tightly packed, first row at the top.
struct Pixels {
    int width = 0;
    int height = 0;
    Format format = Format::RGBA8Unorm;
    std::vector<std::byte> data = {};
};

}  // namespace maze::gpu

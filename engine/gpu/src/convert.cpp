#include "convert.hpp"

#include <array>

namespace maze::gpu {
namespace {

struct FormatEntry {
    Format format;
    nri::Format native;
    FormatInfo info;
};
// In the order of the enum.
constexpr std::array kFormats{
    FormatEntry{Format::Unknown, nri::Format::UNKNOWN, {}},
    FormatEntry{Format::R8Unorm, nri::Format::R8_UNORM, {1}},
    FormatEntry{Format::RG8Unorm, nri::Format::RG8_UNORM, {2}},
    FormatEntry{Format::RGBA8Unorm, nri::Format::RGBA8_UNORM, {4}},
    FormatEntry{Format::RGBA8Srgb, nri::Format::RGBA8_SRGB, {4, 1, false, false, true}},
    FormatEntry{Format::BGRA8Unorm, nri::Format::BGRA8_UNORM, {4}},
    FormatEntry{Format::BGRA8Srgb, nri::Format::BGRA8_SRGB, {4, 1, false, false, true}},
    FormatEntry{Format::R16Uint, nri::Format::R16_UINT, {2}},
    FormatEntry{Format::R16Float, nri::Format::R16_SFLOAT, {2}},
    FormatEntry{Format::RG16Unorm, nri::Format::RG16_UNORM, {4}},
    FormatEntry{Format::RG16Float, nri::Format::RG16_SFLOAT, {4}},
    FormatEntry{Format::RGBA16Unorm, nri::Format::RGBA16_UNORM, {8}},
    FormatEntry{Format::RGBA16Float, nri::Format::RGBA16_SFLOAT, {8}},
    FormatEntry{Format::R32Uint, nri::Format::R32_UINT, {4}},
    FormatEntry{Format::R32Float, nri::Format::R32_SFLOAT, {4}},
    FormatEntry{Format::RG32Uint, nri::Format::RG32_UINT, {8}},
    FormatEntry{Format::RG32Float, nri::Format::RG32_SFLOAT, {8}},
    FormatEntry{Format::RGB32Float, nri::Format::RGB32_SFLOAT, {12}},
    FormatEntry{Format::RGBA32Uint, nri::Format::RGBA32_UINT, {16}},
    FormatEntry{Format::RGBA32Float, nri::Format::RGBA32_SFLOAT, {16}},
    FormatEntry{Format::RGB10A2Unorm, nri::Format::R10_G10_B10_A2_UNORM, {4}},
    FormatEntry{Format::RG11B10Float, nri::Format::R11_G11_B10_UFLOAT, {4}},
    FormatEntry{Format::BC1Unorm, nri::Format::BC1_RGBA_UNORM, {8, 4}},
    FormatEntry{Format::BC1Srgb, nri::Format::BC1_RGBA_SRGB, {8, 4, false, false, true}},
    FormatEntry{Format::BC3Unorm, nri::Format::BC3_RGBA_UNORM, {16, 4}},
    FormatEntry{Format::BC3Srgb, nri::Format::BC3_RGBA_SRGB, {16, 4, false, false, true}},
    FormatEntry{Format::BC4Unorm, nri::Format::BC4_R_UNORM, {8, 4}},
    FormatEntry{Format::BC5Unorm, nri::Format::BC5_RG_UNORM, {16, 4}},
    FormatEntry{Format::BC6HFloat, nri::Format::BC6H_RGB_UFLOAT, {16, 4}},
    FormatEntry{Format::BC7Unorm, nri::Format::BC7_RGBA_UNORM, {16, 4}},
    FormatEntry{Format::BC7Srgb, nri::Format::BC7_RGBA_SRGB, {16, 4, false, false, true}},
    FormatEntry{Format::Depth16, nri::Format::D16_UNORM, {2, 1, true}},
    FormatEntry{Format::Depth32Float, nri::Format::D32_SFLOAT, {4, 1, true}},
    FormatEntry{Format::Depth32FloatStencil8, nri::Format::D32_SFLOAT_S8_UINT, {4, 1, true, true}},
};
constexpr bool in_order() {
    for (std::size_t i = 0; i < kFormats.size(); ++i) {
        if (static_cast<std::size_t>(kFormats[i].format) != i) return false;
    }
    return kFormats.back().format == Format::Depth32FloatStencil8;
}
static_assert(in_order());

}  // namespace

const char* to_string(Backend backend) {
    switch (backend) {
    case Backend::Auto: return "auto";
    case Backend::Vulkan: return "Vulkan";
    case Backend::Direct3D12: return "Direct3D 12";
    }
    return "?";
}

FormatInfo format_info(Format format) { return kFormats[static_cast<std::size_t>(format)].info; }
nri::Format to_nri(Format format) { return kFormats[static_cast<std::size_t>(format)].native; }

int mip_count(int width, int height, int depth) {
    int count = 1;
    for (int size = std::max({width, height, depth}); size > 1; size /= 2)
        ++count;
    return count;
}

nri::CompareOp to_nri(Compare compare) {
    switch (compare) {
    case Compare::None: return nri::CompareOp::NONE;
    case Compare::Always: return nri::CompareOp::ALWAYS;
    case Compare::Never: return nri::CompareOp::NEVER;
    case Compare::Equal: return nri::CompareOp::EQUAL;
    case Compare::NotEqual: return nri::CompareOp::NOT_EQUAL;
    case Compare::Less: return nri::CompareOp::LESS;
    case Compare::LessEqual: return nri::CompareOp::LESS_EQUAL;
    case Compare::Greater: return nri::CompareOp::GREATER;
    case Compare::GreaterEqual: return nri::CompareOp::GREATER_EQUAL;
    }
    return nri::CompareOp::NONE;
}

nri::StageBits to_nri(ShaderStage stage) {
    switch (stage) {
    case ShaderStage::Vertex: return nri::StageBits::VERTEX_SHADER;
    case ShaderStage::Fragment: return nri::StageBits::FRAGMENT_SHADER;
    case ShaderStage::Compute: return nri::StageBits::COMPUTE_SHADER;
    case ShaderStage::Amplification: return nri::StageBits::TASK_SHADER;
    case ShaderStage::Mesh: return nri::StageBits::MESH_SHADER;
    }
    return nri::StageBits::NONE;
}

nri::DescriptorType to_nri(BindingType type) {
    switch (type) {
    case BindingType::ConstantBuffer: return nri::DescriptorType::CONSTANT_BUFFER;
    case BindingType::StructuredBuffer: return nri::DescriptorType::STRUCTURED_BUFFER;
    case BindingType::Texture: return nri::DescriptorType::TEXTURE;
    case BindingType::StorageBuffer: return nri::DescriptorType::STORAGE_STRUCTURED_BUFFER;
    case BindingType::StorageTexture: return nri::DescriptorType::STORAGE_TEXTURE;
    case BindingType::Sampler: return nri::DescriptorType::SAMPLER;
    }
    return nri::DescriptorType::TEXTURE;
}

nri::Topology to_nri(Topology topology) {
    switch (topology) {
    case Topology::Triangles: return nri::Topology::TRIANGLE_LIST;
    case Topology::TriangleStrip: return nri::Topology::TRIANGLE_STRIP;
    case Topology::Lines: return nri::Topology::LINE_LIST;
    case Topology::LineStrip: return nri::Topology::LINE_STRIP;
    case Topology::Points: return nri::Topology::POINT_LIST;
    }
    return nri::Topology::TRIANGLE_LIST;
}

nri::ColorAttachmentDesc to_nri(const ColorTargetDesc& target) {
    using F = nri::BlendFactor;
    nri::ColorAttachmentDesc desc = {};
    desc.format = to_nri(target.format);
    desc.colorWriteMask = nri::ColorWriteBits::RGBA;
    desc.blendEnabled = target.blend != Blend::None;
    switch (target.blend) {
    case Blend::None: break;
    case Blend::Alpha:
        desc.colorBlend = {F::SRC_ALPHA, F::ONE_MINUS_SRC_ALPHA, nri::BlendOp::ADD};
        desc.alphaBlend = {F::ONE, F::ONE_MINUS_SRC_ALPHA, nri::BlendOp::ADD};
        break;
    case Blend::Premultiplied:
        desc.colorBlend = {F::ONE, F::ONE_MINUS_SRC_ALPHA, nri::BlendOp::ADD};
        desc.alphaBlend = {F::ONE, F::ONE_MINUS_SRC_ALPHA, nri::BlendOp::ADD};
        break;
    case Blend::Additive:
        desc.colorBlend = {F::SRC_ALPHA, F::ONE, nri::BlendOp::ADD};
        desc.alphaBlend = {F::ZERO, F::ONE, nri::BlendOp::ADD};
        break;
    case Blend::Multiply:
        desc.colorBlend = {F::DST_COLOR, F::ZERO, nri::BlendOp::ADD};
        desc.alphaBlend = {F::ZERO, F::ONE, nri::BlendOp::ADD};
        break;
    }
    return desc;
}

nri::AccessStage to_nri(State state) {
    const nri::AccessLayoutStage result = to_nri(state, TextureDesc{});
    return {result.access, result.stages};
}

nri::AccessLayoutStage to_nri(State state, const TextureDesc& texture) {
    using A = nri::AccessBits;
    using L = nri::Layout;
    using S = nri::StageBits;
    // The stages of the ray tracing pipeline are left out on purpose: the driver rejects them without the feature.
    const S graphics = S::VERTEX_SHADER | S::FRAGMENT_SHADER;
    const S compute = S::COMPUTE_SHADER;
    switch (state) {
    case State::Undefined: return {A::NONE, L::UNDEFINED, S::ALL};
    case State::ColorTarget:
        if (texture.samples > 1) {  // may be resolved at the end of a pass
            return {A::COLOR_ATTACHMENT | A::RESOLVE_ATTACHMENT_SOURCE, L::COLOR_ATTACHMENT,
                    S::COLOR_ATTACHMENT | S::RESOLVE_ATTACHMENT};
        }
        return {A::COLOR_ATTACHMENT, L::COLOR_ATTACHMENT, S::COLOR_ATTACHMENT};
    case State::ResolveTarget: return {A::RESOLVE_ATTACHMENT_DESTINATION, L::COLOR_ATTACHMENT, S::RESOLVE_ATTACHMENT};
    case State::DepthWrite:
        return {A::DEPTH_STENCIL_ATTACHMENT, L::DEPTH_STENCIL_ATTACHMENT, S::DEPTH_STENCIL_ATTACHMENT};
    case State::DepthRead:
        return {A::DEPTH_STENCIL_ATTACHMENT_READ | A::SHADER_RESOURCE, L::DEPTH_STENCIL_READONLY,
                S::DEPTH_STENCIL_ATTACHMENT | graphics | compute};
    case State::CopySource: return {A::COPY_SOURCE, L::COPY_SOURCE, S::COPY};
    case State::CopyDestination: return {A::COPY_DESTINATION, L::COPY_DESTINATION, S::COPY};
    case State::Present: return {A::NONE, L::PRESENT, S::NONE};
    case State::ShaderWriteGraphics: return {A::SHADER_RESOURCE_STORAGE, L::SHADER_RESOURCE_STORAGE, graphics};
    case State::ShaderWriteCompute: return {A::SHADER_RESOURCE_STORAGE, L::SHADER_RESOURCE_STORAGE, compute};
    default: break;
    }
    // Combined read states.
    const bool depth = format_info(texture.format).depth;
    nri::AccessLayoutStage result = {A::NONE, depth ? L::DEPTH_STENCIL_READONLY : L::SHADER_RESOURCE, S::ALL};
    std::uint32_t stages = 0;
    const auto add = [&](State bit, A access, S stage) {
        if (!has(state, bit)) return;
        result.access |= access;
        stages |= static_cast<std::uint32_t>(stage);
    };
    add(State::VertexBuffer, A::VERTEX_BUFFER, S::VERTEX_SHADER);
    add(State::IndexBuffer, A::INDEX_BUFFER, S::INDEX_INPUT);
    add(State::ConstantBuffer, A::CONSTANT_BUFFER, graphics | compute);
    add(State::IndirectBuffer, A::ARGUMENT_BUFFER, S::INDIRECT);
    add(State::ShaderReadGraphics, A::SHADER_RESOURCE, graphics);
    add(State::ShaderReadCompute, A::SHADER_RESOURCE, compute);
    result.stages = static_cast<S>(stages);
    return result;
}

const char* to_string(nri::Result result) {
    switch (result) {
    case nri::Result::EXT_ERROR: return "error in an extension";
    case nri::Result::NOT_READY: return "not ready";
    case nri::Result::DEVICE_LOST: return "the graphics device was lost";
    case nri::Result::OUT_OF_DATE: return "out of date";
    case nri::Result::INVALID_SDK: return "parts of the graphics system are missing";
    case nri::Result::SUCCESS: return "success";
    case nri::Result::INVALID_ARGUMENT: return "invalid argument";
    case nri::Result::OUT_OF_MEMORY: return "out of memory";
    case nri::Result::UNSUPPORTED: return "not supported";
    default: return "failure";
    }
}

State resting_state(BufferUsage usage) {
    State state = State::Undefined;
    if (has(usage, BufferUsage::Vertex)) state |= State::VertexBuffer;
    if (has(usage, BufferUsage::Index)) state |= State::IndexBuffer;
    if (has(usage, BufferUsage::Constant)) state |= State::ConstantBuffer;
    if (has(usage, BufferUsage::ShaderRead)) state |= State::ShaderRead;
    if (has(usage, BufferUsage::Indirect)) state |= State::IndirectBuffer;
    if (state == State::Undefined && has(usage, BufferUsage::ShaderWrite)) state = State::ShaderWriteCompute;
    return state == State::Undefined ? State::CopySource : state;
}

State resting_state(TextureUsage usage) {
    if (has(usage, TextureUsage::ShaderRead)) return State::ShaderRead;
    if (has(usage, TextureUsage::ShaderWrite)) return State::ShaderWriteCompute;
    if (has(usage, TextureUsage::ColorTarget)) return State::ColorTarget;
    return State::DepthWrite;
}

bool writes(State state) {
    return state == State::ShaderWriteGraphics || state == State::ShaderWriteCompute || state == State::ColorTarget ||
           state == State::DepthWrite || state == State::CopyDestination || state == State::ResolveTarget;
}

}  // namespace maze::gpu

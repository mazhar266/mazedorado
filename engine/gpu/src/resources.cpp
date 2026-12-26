// Buffers, textures, samplers and copies between CPU and GPU.
#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <limits>

#include "device_impl.hpp"
#include "maze/core/log.hpp"

namespace maze::gpu {
namespace {

std::uint64_t align_up(std::uint64_t value, std::uint64_t alignment) {
    return (value + alignment - 1) / alignment * alignment;
}

struct RowLayout {
    std::uint32_t rows = 0;       // rows of blocks
    std::uint32_t row_bytes = 0;  // tightly packed
};
RowLayout rows_of(Format format, int width, int height) {
    const FormatInfo info = format_info(format);
    const auto blocks = [&](int size) {
        return (static_cast<std::uint32_t>(size) + info.block_size - 1) / info.block_size;
    };
    return {blocks(height), blocks(width) * info.block_bytes};
}

int mip_size(int size, int mip) { return std::max(1, size >> mip); }

nri::Dim_t dim(int value) { return static_cast<nri::Dim_t>(value); }

}  // namespace

void DeviceImpl::name(void* object, const std::string& name) {
    if (!name.empty()) core.SetDebugName(object, name.c_str());
}

// --- states ------------------------------------------------------------------------

void DeviceImpl::touch(Buffer handle, BufferObject& object) {
    if (!recording()) return;
    if (object.state.used_by != open->value) touched_buffers.push_back(handle);
    object.state.used_by = open->value;
}
void DeviceImpl::touch(Texture handle, TextureObject& object) {
    if (!recording()) return;
    if (object.state.used_by != open->value) touched_textures.push_back(handle);
    object.state.used_by = open->value;
}

void DeviceImpl::barrier(nri::CommandBuffer& list, const BufferObject& object, State before, State after) {
    if (object.desc.memory != Memory::Device) return;  // always usable
    nri::BufferBarrierDesc desc = {};
    desc.buffer = object.native;
    desc.before = to_nri(before);
    desc.after = to_nri(after);
    nri::BarrierDesc all = {};
    all.buffers = &desc;
    all.bufferNum = 1;
    core.CmdBarrier(list, all);
}

void DeviceImpl::barrier(nri::CommandBuffer& list, const TextureObject& object, State before, State after, int mip,
                         int mips, int layer, int layers) {
    nri::TextureBarrierDesc desc = {};
    desc.texture = object.native;
    desc.before = to_nri(before, object.desc);
    desc.after = to_nri(after, object.desc);
    desc.mipOffset = dim(mip);
    desc.mipNum = dim(mips);
    desc.layerOffset = dim(layer);
    desc.layerNum = dim(layers);
    nri::BarrierDesc all = {};
    all.textures = &desc;
    all.textureNum = 1;
    core.CmdBarrier(list, all);
}

Result<nri::CommandBuffer*> DeviceImpl::begin_upload(Buffer, BufferObject& object) {
    nri::CommandBuffer* list = upload_commands();
    if (!list) return Error{"the graphics device was lost"};
    if (object.state.start != State::CopyDestination)
        barrier(*list, object, object.state.start, State::CopyDestination);
    return list;
}

void DeviceImpl::end_upload(Buffer handle, BufferObject& object, nri::CommandBuffer& list) {
    // The main list may already rely on the state at its start; otherwise go to the most useful one.
    const bool used = object.state.used_by == open->value;
    State after = object.state.start;
    if (after == State::Undefined && !used) after = resting_state(object.desc.usage);
    if (after != State::CopyDestination) barrier(list, object, State::CopyDestination, after);
    if (used) return;
    object.state.start = object.state.current = after;
    if (buffers_decay) {  // submit() has to reset the state
        touch(handle, object);
        object.state.used_by = 0;
    }
}

Result<nri::CommandBuffer*> DeviceImpl::begin_upload(Texture, TextureObject& object) {
    nri::CommandBuffer* list = upload_commands();
    if (!list) return Error{"the graphics device was lost"};
    if (object.state.start == State::Undefined && object.state.used_by == open->value) {
        return Error{std::format("texture '{}' was used in this frame before its first upload", object.desc.name)};
    }
    if (object.state.start != State::CopyDestination)
        barrier(*list, object, object.state.start, State::CopyDestination);
    return list;
}

void DeviceImpl::end_upload(Texture, TextureObject& object, nri::CommandBuffer& list) {
    State after = object.state.start;
    if (after == State::Undefined) after = resting_state(object.desc.usage);
    if (after != State::CopyDestination) barrier(list, object, State::CopyDestination, after);
    if (object.state.used_by == open->value) return;
    object.state.start = object.state.current = after;
}

// --- buffers -----------------------------------------------------------------------

Result<Buffer> DeviceImpl::create_buffer(const BufferDesc& desc) {
    if (desc.size == 0) return Error{std::format("buffer '{}' has no size", desc.name)};
    nri::BufferDesc native = {};
    // Raw buffers of Direct3D 12 are read in steps of 4 bytes, constant buffers in steps of 256.
    native.size = align_up(desc.size, has(desc.usage, BufferUsage::Constant) ? 256 : 4);
    native.usage = nri::BufferUsageBits::NONE;
    const auto add = [&](BufferUsage usage, nri::BufferUsageBits bit) {
        if (has(desc.usage, usage)) native.usage |= bit;
    };
    add(BufferUsage::Vertex, nri::BufferUsageBits::VERTEX);
    add(BufferUsage::Index, nri::BufferUsageBits::INDEX);
    add(BufferUsage::Constant, nri::BufferUsageBits::CONSTANT);
    add(BufferUsage::ShaderRead, nri::BufferUsageBits::SHADER_RESOURCE);
    add(BufferUsage::ShaderWrite, nri::BufferUsageBits::SHADER_RESOURCE_STORAGE);
    add(BufferUsage::Indirect, nri::BufferUsageBits::ARGUMENT);
    native.byteAddress = has(desc.usage, BufferUsage::ShaderRead) || has(desc.usage, BufferUsage::ShaderWrite);
    if (native.byteAddress) native.structureStride = 4;  // views bring their own

    BufferObject object;
    object.desc = desc;
    nri::Result result = nri::Result::FAILURE;
    switch (desc.memory) {
    case Memory::Device: result = core.CreatePlacedBuffer(*device, NriDeviceHeap, native, object.native); break;
    case Memory::Upload: result = core.CreatePlacedBuffer(*device, NriHostUploadHeap, native, object.native); break;
    case Memory::Readback: result = core.CreatePlacedBuffer(*device, NriHostReadbackHeap, native, object.native); break;
    }
    if (result != nri::Result::SUCCESS) {
        return Error{
            std::format("cannot create buffer '{}' with {} bytes: {}", desc.name, desc.size, to_string(result))};
    }
    if (desc.memory != Memory::Device) {
        void* memory = core.MapBuffer(*object.native, 0, nri::WHOLE_SIZE);
        if (!memory) {
            core.DestroyBuffer(object.native);
            return Error{std::format("cannot map buffer '{}'", desc.name)};
        }
        object.memory = {static_cast<std::byte*>(memory), static_cast<std::size_t>(desc.size)};
        // Nothing ever moves these buffers.
        object.state.start = object.state.current =
            desc.memory == Memory::Upload ? State::CopySource : State::CopyDestination;
    }
    name(object.native, desc.name);
    return buffers.add(std::move(object));
}

Result<Buffer> Device::create_buffer(const BufferDesc& desc, std::span<const std::byte> data) {
    if (data.size() > desc.size) return Error{std::format("buffer '{}' is smaller than its data", desc.name)};
    Result<Buffer> buffer = impl_->create_buffer(desc);
    if (!buffer || data.empty()) return buffer;
    if (const Result<void> result = update_buffer(buffer.value(), 0, data); !result) {
        destroy(buffer.value());
        return Error{result.error()};
    }
    return buffer;
}

Result<void> Device::update_buffer(Buffer buffer, std::uint64_t offset, std::span<const std::byte> data) {
    DeviceImpl& d = *impl_;
    BufferObject* object = d.buffers.get(buffer);
    if (!object) return Error{"update_buffer: no such buffer"};
    if (offset > object->desc.size || data.size() > object->desc.size - offset) {
        return Error{std::format("update_buffer: data does not fit into '{}'", object->desc.name)};
    }
    if (data.empty()) return {};
    if (object->desc.memory == Memory::Readback) {
        return Error{std::format("update_buffer: '{}' is only for reading back", object->desc.name)};
    }
    if (object->desc.memory == Memory::Upload) {
        std::memcpy(object->memory.data() + offset, data.data(), data.size());
        return {};
    }
    const Result<DeviceImpl::Piece> piece = d.upload_memory(data.size(), 16);
    if (!piece) return Error{piece.error()};
    std::memcpy(piece.value().bytes.data(), data.data(), data.size());
    const Result<nri::CommandBuffer*> list = d.begin_upload(buffer, *object);
    if (!list) return Error{list.error()};
    d.core.CmdCopyBuffer(*list.value(), *object->native, offset, *piece.value().object->native, piece.value().offset,
                         data.size());
    d.end_upload(buffer, *object, *list.value());
    return {};
}

std::span<std::byte> Device::mapped(Buffer buffer) {
    const BufferObject* object = impl_->buffers.get(buffer);
    return object ? object->memory : std::span<std::byte>{};
}

void Device::destroy(Buffer buffer) {
    DeviceImpl& d = *impl_;
    std::unique_ptr<BufferObject> object = d.buffers.remove(buffer);
    if (!object) {
        if (buffer) log::error("GPU: destroy: no such buffer");
        return;
    }
    d.discard([&d, native = object->native] { d.core.DestroyBuffer(native); });
}

const BufferDesc* Device::describe(Buffer buffer) const {
    const BufferObject* object = impl_->buffers.get(buffer);
    return object ? &object->desc : nullptr;
}

// --- textures ----------------------------------------------------------------------

Result<Texture> Device::create_texture(const TextureDesc& wanted, std::span<const std::span<const std::byte>> data) {
    DeviceImpl& d = *impl_;
    TextureDesc desc = wanted;
    const auto wrong = [&](std::string_view what) { return Error{std::format("texture '{}': {}", desc.name, what)}; };
    const bool volume = desc.type == TextureType::Texture3D;
    const int largest = static_cast<int>(volume ? d.capabilities.max_texture_3d_size : d.capabilities.max_texture_size);
    if (desc.width < 1 || desc.height < 1 || desc.depth < 1 || desc.width > largest || desc.height > largest ||
        (volume && desc.depth > largest)) {
        return wrong(std::format("the size {} x {} x {} is not possible, the limit is {}", desc.width, desc.height,
                                 desc.depth, largest));
    }
    if (!volume && desc.depth != 1) return wrong("only 3D textures have a depth");
    if (desc.layers < 1 || desc.layers > static_cast<int>(d.capabilities.max_texture_layers) ||
        (volume && desc.layers != 1)) {
        return wrong("bad number of layers");
    }
    if (desc.type == TextureType::Cube && (desc.layers % 6 != 0 || desc.width != desc.height)) {
        return wrong("a cube needs square sides and a multiple of 6 layers");
    }
    if (desc.samples != 1 && desc.samples != 2 && desc.samples != 4 && desc.samples != 8) {
        return wrong("bad number of samples");
    }
    const int most_mips = mip_count(desc.width, desc.height, desc.depth);
    if (desc.mips == 0) desc.mips = most_mips;
    if (desc.mips < 1 || desc.mips > most_mips) return wrong("too many mip levels");
    if (desc.samples > 1 && (desc.mips > 1 || !data.empty()))
        return wrong("multisampled textures have no mips and no data");
    // Direct3D 12 demands it, so the same picture must not work on one system only. Smaller mip levels may have any size.
    const int block = static_cast<int>(format_info(desc.format).block_size);
    if (desc.width % block != 0 || desc.height % block != 0) {
        return wrong(std::format("the size {} x {} of a compressed texture must be a multiple of {}", desc.width,
                                 desc.height, block));
    }
    if (!supports(desc.format, desc.usage)) return wrong("the graphics card does not support this format for this use");
    if (!data.empty() && data.size() != static_cast<std::size_t>(desc.mips) * static_cast<std::size_t>(desc.layers)) {
        return wrong("data needs one element for each mip level of each layer");
    }

    nri::TextureDesc native = {};
    native.type = volume ? nri::TextureType::TEXTURE_3D : nri::TextureType::TEXTURE_2D;
    native.usage = nri::TextureUsageBits::NONE;
    const auto add = [&](TextureUsage usage, nri::TextureUsageBits bit) {
        if (has(desc.usage, usage)) native.usage |= bit;
    };
    add(TextureUsage::ShaderRead, nri::TextureUsageBits::SHADER_RESOURCE);
    add(TextureUsage::ShaderWrite, nri::TextureUsageBits::SHADER_RESOURCE_STORAGE);
    add(TextureUsage::ColorTarget, nri::TextureUsageBits::COLOR_ATTACHMENT);
    add(TextureUsage::DepthTarget, nri::TextureUsageBits::DEPTH_STENCIL_ATTACHMENT);
    native.format = to_nri(desc.format);
    native.width = dim(desc.width);
    native.height = dim(desc.height);
    native.depth = dim(desc.depth);
    native.mipNum = dim(desc.mips);
    native.layerNum = dim(desc.layers);
    native.sampleNum = static_cast<nri::Sample_t>(desc.samples);

    TextureObject object;
    object.desc = desc;
    const nri::Result result = d.core.CreatePlacedTexture(*d.device, NriDeviceHeap, native, object.native);
    if (result != nri::Result::SUCCESS) return wrong(std::format("cannot be created: {}", to_string(result)));
    d.name(object.native, desc.name);
    const Texture texture = d.textures.add(std::move(object));
    for (std::size_t i = 0; i < data.size(); ++i) {
        const int index = static_cast<int>(i);
        const TextureRegion region{.mip = index % desc.mips, .layer = index / desc.mips};
        if (const Result<void> uploaded = update_texture(texture, region, data[i]); !uploaded) {
            destroy(texture);
            return Error{uploaded.error()};
        }
    }
    return texture;
}

// Checks the region and fills in the sizes.
Result<nri::TextureRegionDesc> DeviceImpl::region(const TextureObject& object, const TextureRegion& r) {
    const TextureDesc& desc = object.desc;
    const auto wrong = [&] { return Error{std::format("bad region of texture '{}'", desc.name)}; };
    if (r.mip < 0 || r.mip >= desc.mips || r.layer < 0 || r.layer >= desc.layers) return wrong();
    const int block = static_cast<int>(format_info(desc.format).block_size);
    std::array<int, 3> sizes{};
    const std::array offsets{r.x, r.y, r.z};
    const std::array wanted{r.width, r.height, r.depth};
    const std::array full{mip_size(desc.width, r.mip), mip_size(desc.height, r.mip), mip_size(desc.depth, r.mip)};
    for (std::size_t i = 0; i < 3; ++i) {
        const int step = i < 2 ? block : 1;
        if (offsets[i] < 0 || offsets[i] >= full[i] || offsets[i] % step != 0 || wanted[i] < 0) return wrong();
        sizes[i] = wanted[i] == 0 ? full[i] - offsets[i] : wanted[i];
        const int end = offsets[i] + sizes[i];
        if (end > full[i] || (end % step != 0 && end != full[i])) return wrong();
    }
    nri::TextureRegionDesc native = {};
    native.x = dim(r.x);
    native.y = dim(r.y);
    native.z = dim(r.z);
    native.width = dim(sizes[0]);
    native.height = dim(sizes[1]);
    native.depth = dim(sizes[2]);
    native.mipOffset = dim(r.mip);
    native.layerOffset = dim(r.layer);
    native.planes = format_info(desc.format).depth ? nri::PlaneBits::DEPTH : nri::PlaneBits::ALL;
    return native;
}

Result<void> Device::update_texture(Texture texture, const TextureRegion& region, std::span<const std::byte> data) {
    DeviceImpl& d = *impl_;
    TextureObject* object = d.textures.get(texture);
    if (!object) return Error{"update_texture: no such texture"};
    Result<nri::TextureRegionDesc> native = d.region(*object, region);
    if (!native) return Error{native.error()};
    nri::TextureRegionDesc& target = native.value();
    const RowLayout rows = rows_of(object->desc.format, target.width, target.height);
    const std::uint64_t slice = std::uint64_t{rows.rows} * rows.row_bytes;
    const int slices = target.depth;
    if (data.size() != slice * static_cast<std::uint64_t>(slices)) {
        return Error{std::format("update_texture: '{}' needs {} bytes for this region, not {}", object->desc.name,
                                 slice * static_cast<std::uint64_t>(slices), data.size())};
    }
    const auto& alignment = d.core.GetDeviceDesc(*d.device).memoryAlignment;
    const auto pitch = static_cast<std::uint32_t>(align_up(rows.row_bytes, alignment.uploadBufferTextureRow));
    const std::uint64_t slice_pitch = align_up(std::uint64_t{pitch} * rows.rows, alignment.uploadBufferTextureSlice);
    if (slice_pitch > std::numeric_limits<std::uint32_t>::max()) return Error{"update_texture: too much data"};

    const std::uint64_t block = format_info(object->desc.format).block_bytes;
    const Result<DeviceImpl::Piece> piece = d.upload_memory(slice_pitch * static_cast<std::uint64_t>(slices),
                                                            align_up(alignment.uploadBufferTextureSlice, block));
    if (!piece) return Error{piece.error()};
    const Result<nri::CommandBuffer*> list = d.begin_upload(texture, *object);
    if (!list) return Error{list.error()};
    // Slice by slice: Direct3D 12 has no padding between the slices of one copy.
    target.depth = 1;
    for (int z = 0; z < slices; ++z) {
        const std::uint64_t offset = slice_pitch * static_cast<std::uint64_t>(z);
        for (std::uint32_t row = 0; row < rows.rows; ++row) {
            std::memcpy(piece.value().bytes.data() + offset + std::uint64_t{pitch} * row,
                        data.data() + slice * static_cast<std::uint64_t>(z) + std::uint64_t{rows.row_bytes} * row,
                        rows.row_bytes);
        }
        target.z = dim(region.z + z);
        d.core.CmdUploadBufferToTexture(*list.value(), *object->native, target, *piece.value().object->native,
                                        {.offset = piece.value().offset + offset,
                                         .rowPitch = pitch,
                                         .slicePitch = static_cast<std::uint32_t>(slice_pitch)});
    }
    d.end_upload(texture, *object, *list.value());
    return {};
}

void DeviceImpl::release(TextureObject& object) {
    for (const TextureObject::View& view : object.views)
        core.DestroyDescriptor(view.native);
    if (!object.from_swap_chain) core.DestroyTexture(object.native);
}

void DeviceImpl::destroy(Texture texture) {
    std::unique_ptr<TextureObject> object = textures.remove(texture);
    if (!object) {
        if (texture) log::error("GPU: destroy: no such texture");
        return;
    }
    discard([this, shared = std::shared_ptr<TextureObject>(std::move(object))] { release(*shared); });
}

void Device::destroy(Texture texture) {
    const TextureObject* object = impl_->textures.get(texture);
    if (object && object->from_swap_chain) {
        log::error("GPU: destroy: the texture belongs to a swap chain");
        return;
    }
    impl_->destroy(texture);
}

const TextureDesc* Device::describe(Texture texture) const {
    const TextureObject* object = impl_->textures.get(texture);
    return object ? &object->desc : nullptr;
}

Result<nri::Descriptor*> DeviceImpl::texture_view(const TextureView& view, nri::TextureView type, bool read_only) {
    TextureObject* object = textures.get(view.texture);
    if (!object) return Error{"no such texture"};
    const TextureDesc& desc = object->desc;
    const auto wrong = [&](std::string_view what) {
        return Error{std::format("view of texture '{}': {}", desc.name, what)};
    };
    const bool sampled = type == nri::TextureView::TEXTURE;
    const bool depth = format_info(desc.format).depth;
    if (view.mip < 0 || view.mips < 0 || view.mip + std::max(view.mips, 1) > desc.mips || view.layer < 0 ||
        view.layers < 0 || view.layer + std::max(view.layers, 1) > desc.layers) {
        return wrong("mip level or layer does not exist");
    }
    nri::TextureViewDesc native = {};
    native.texture = object->native;
    native.mipOffset = dim(view.mip);
    native.mipNum = dim(sampled ? (view.mips == 0 ? desc.mips - view.mip : view.mips) : 1);
    native.layerOffset = dim(view.layer);
    native.layerNum = dim(view.layers == 0 ? desc.layers - view.layer : view.layers);
    native.format = to_nri(view.format == Format::Unknown ? desc.format : view.format);
    const bool cube = desc.type == TextureType::Cube;
    if (sampled) {
        if (cube) {
            type = view.array ? nri::TextureView::TEXTURE_CUBE_ARRAY : nri::TextureView::TEXTURE_CUBE;
            if (!view.array) native.layerNum = 6;
            if (native.layerNum % 6 != 0 || native.layerOffset + native.layerNum > desc.layers) {
                return wrong("a cube needs 6 layers");
            }
        } else {
            type = view.array ? nri::TextureView::TEXTURE_ARRAY : nri::TextureView::TEXTURE;
            if (!view.array) native.layerNum = 1;
        }
        if (depth) {
            native.planes = nri::PlaneBits::DEPTH;
            native.layout = nri::Layout::DEPTH_STENCIL_READONLY;
        }
    } else if (type == nri::TextureView::STORAGE_TEXTURE) {
        if (view.array) {
            type = nri::TextureView::STORAGE_TEXTURE_ARRAY;
        } else {
            native.layerNum = 1;
        }
    } else {
        if (view.layers == 0) native.layerNum = 1;  // targets
        if (read_only) native.layout = nri::Layout::DEPTH_STENCIL_READONLY;
    }
    native.type = type;

    const auto same = [&](const nri::TextureViewDesc& a) {
        return a.type == native.type && a.format == native.format && a.mipOffset == native.mipOffset &&
               a.mipNum == native.mipNum && a.layerOffset == native.layerOffset && a.layerNum == native.layerNum &&
               a.layout == native.layout;
    };
    for (const TextureObject::View& known : object->views) {
        if (same(known.desc)) return known.native;
    }
    nri::Descriptor* descriptor = nullptr;
    const nri::Result result = core.CreateTextureView(native, descriptor);
    if (result != nri::Result::SUCCESS) return wrong(to_string(result));
    object->views.push_back({native, descriptor});
    return descriptor;
}

// --- samplers ----------------------------------------------------------------------

Result<Sampler> Device::create_sampler(const SamplerDesc& desc) {
    DeviceImpl& d = *impl_;
    const auto filter = [](Filter f) { return f == Filter::Linear ? nri::Filter::LINEAR : nri::Filter::NEAREST; };
    const auto address = [](AddressMode mode) {
        switch (mode) {
        case AddressMode::Repeat: return nri::AddressMode::REPEAT;
        case AddressMode::MirroredRepeat: return nri::AddressMode::MIRRORED_REPEAT;
        case AddressMode::ClampToEdge: return nri::AddressMode::CLAMP_TO_EDGE;
        }
        return nri::AddressMode::REPEAT;
    };
    if (desc.reduction != Reduction::Average && !d.capabilities.sampler_min_max) {
        return Error{std::format("sampler '{}': this graphics card has no min and max reduction", desc.name)};
    }
    nri::SamplerDesc native = {};
    native.filters = {filter(desc.min), filter(desc.mag), filter(desc.mip), nri::FilterOp::AVERAGE};
    if (desc.reduction == Reduction::Min) native.filters.op = nri::FilterOp::MIN;
    if (desc.reduction == Reduction::Max) native.filters.op = nri::FilterOp::MAX;
    const int most = std::max(1, static_cast<int>(d.capabilities.max_anisotropy));
    const int anisotropy = std::clamp(desc.anisotropy, 1, most);
    native.anisotropy = static_cast<std::uint8_t>(anisotropy > 1 ? anisotropy : 0);
    native.mipMin = desc.min_lod;
    native.mipMax = desc.max_lod;
    native.addressModes = {address(desc.address_u), address(desc.address_v), address(desc.address_w)};
    native.compareOp = to_nri(desc.compare);
    SamplerObject object;
    const nri::Result result = d.core.CreateSampler(*d.device, native, object.native);
    if (result != nri::Result::SUCCESS) {
        return Error{std::format("cannot create sampler '{}': {}", desc.name, to_string(result))};
    }
    d.name(object.native, desc.name);
    return d.samplers.add(object);
}

void Device::destroy(Sampler sampler) {
    DeviceImpl& d = *impl_;
    const std::unique_ptr<SamplerObject> object = d.samplers.remove(sampler);
    if (!object) {
        if (sampler) log::error("GPU: destroy: no such sampler");
        return;
    }
    d.discard([&d, native = object->native] { d.core.DestroyDescriptor(native); });
}

// --- reading back ------------------------------------------------------------------

std::uint32_t Device::readback_row_pitch(Format format, int width) const {
    const std::uint32_t alignment = impl_->core.GetDeviceDesc(*impl_->device).memoryAlignment.uploadBufferTextureRow;
    return static_cast<std::uint32_t>(align_up(rows_of(format, width, 1).row_bytes, alignment));
}

Result<Pixels> Device::read_texture(Texture texture, int mip, int layer) {
    DeviceImpl& d = *impl_;
    if (d.in_frame) return Error{"read_texture between begin_frame and end_frame"};
    TextureObject* object = d.textures.get(texture);
    if (!object) return Error{"read_texture: no such texture"};
    const TextureDesc desc = object->desc;
    if (desc.samples > 1 || desc.type == TextureType::Texture3D) {
        return Error{std::format("read_texture: '{}' has several samples or is a 3D texture", desc.name)};
    }
    if (object->state.current == State::Undefined) {
        return Error{std::format("read_texture: '{}' was never filled", desc.name)};
    }
    if (mip < 0 || mip >= desc.mips || layer < 0 || layer >= desc.layers)
        return Error{"read_texture: no such mip level"};
    Pixels pixels;
    pixels.width = mip_size(desc.width, mip);
    pixels.height = mip_size(desc.height, mip);
    pixels.format = desc.format;
    const RowLayout rows = rows_of(desc.format, pixels.width, pixels.height);
    const std::uint32_t pitch = readback_row_pitch(desc.format, pixels.width);
    const Result<Buffer> buffer =
        d.create_buffer({.size = std::uint64_t{pitch} * rows.rows, .memory = Memory::Readback, .name = "read back"});
    if (!buffer) return Error{buffer.error()};
    if (d.main_commands()) {
        const State state = object->state.current;
        d.commands->transition(texture, State::CopySource);
        d.commands->copy_texture_to_buffer(buffer.value(), 0, texture, {.mip = mip, .layer = layer});
        d.commands->transition(texture, state);
    }
    const Result<void> submitted = d.submit();
    if (submitted) {
        d.wait_for(d.submitted);
        pixels.data.resize(std::size_t{rows.rows} * rows.row_bytes);
        const std::span<const std::byte> memory = mapped(buffer.value());
        for (std::uint32_t row = 0; row < rows.rows; ++row) {
            std::memcpy(pixels.data.data() + std::size_t{rows.row_bytes} * row,
                        memory.data() + std::size_t{pitch} * row, rows.row_bytes);
        }
    }
    destroy(buffer.value());
    if (!submitted) return Error{submitted.error()};
    if (d.device_lost) return Error{"the graphics device was lost"};
    return pixels;
}

Result<std::vector<std::byte>> Device::read_buffer(Buffer source) {
    DeviceImpl& d = *impl_;
    if (d.in_frame) return Error{"read_buffer between begin_frame and end_frame"};
    const BufferObject* object = d.buffers.get(source);
    if (!object) return Error{"read_buffer: no such buffer"};
    const std::uint64_t size = object->desc.size;
    if (object->desc.memory != Memory::Device) {
        d.wait_idle();
        return std::vector<std::byte>(object->memory.begin(), object->memory.end());
    }
    const Result<Buffer> buffer = d.create_buffer({.size = size, .memory = Memory::Readback, .name = "read back"});
    if (!buffer) return Error{buffer.error()};
    if (d.main_commands()) {
        const State state = object->state.current;
        d.commands->transition(source, State::CopySource);
        d.commands->copy_buffer(buffer.value(), 0, source, 0, size);
        if (state != State::Undefined) d.commands->transition(source, state);
    }
    const Result<void> submitted = d.submit();
    std::vector<std::byte> bytes;
    if (submitted) {
        d.wait_for(d.submitted);
        const std::span<const std::byte> memory = mapped(buffer.value());
        bytes.assign(memory.begin(), memory.end());
    }
    destroy(buffer.value());
    if (!submitted) return Error{submitted.error()};
    if (d.device_lost) return Error{"the graphics device was lost"};
    return bytes;
}

}  // namespace maze::gpu

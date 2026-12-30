// Pipeline layouts, pipelines and bind groups.
#include <algorithm>
#include <array>
#include <format>

#include "device_impl.hpp"
#include "maze/core/log.hpp"
#include "spirv.hpp"

namespace maze::gpu {
namespace {

// Two descriptions with the same key are interchangeable.
std::string key_of(const PipelineLayoutDesc& desc) {
    std::string key = std::format("{}", desc.push_constants);
    for (const BindGroupLayout& group : desc.groups) {
        key += '|';
        for (const Binding& b : group.bindings) {
            key += std::format("{},{},{},{};", static_cast<int>(b.type), b.slot, b.count, b.bindless);
        }
    }
    return key;
}

char register_kind(BindingType type) {
    switch (type) {
    case BindingType::ConstantBuffer: return 'b';
    case BindingType::StructuredBuffer:
    case BindingType::Texture: return 't';
    case BindingType::StorageBuffer:
    case BindingType::StorageTexture: return 'u';
    case BindingType::Sampler: return 's';
    }
    return '?';
}

// The distance to the next kind of register, see kBindingOffsets in device.cpp.
std::uint32_t register_limit(char kind) { return kind == 't' ? 1u << 20 : kind == 'u' ? 64 : 32; }

Result<void> check_group(const BindGroupLayout& group, std::uint32_t space, bool bindless) {
    int arrays = 0;
    for (std::size_t i = 0; i < group.bindings.size(); ++i) {
        const Binding& a = group.bindings[i];
        const char kind = register_kind(a.type);
        const auto wrong = [&](std::string_view what) {
            return Error{std::format("binding {}{} in space{}: {}", kind, a.slot, space, what)};
        };
        if (a.count == 0) return wrong("needs at least one element");
        if (a.slot >= register_limit(kind)) return wrong("the register number is too high");
        for (std::size_t j = 0; j < i; ++j) {
            const Binding& b = group.bindings[j];
            if (register_kind(b.type) != kind) continue;
            if (a.slot < b.slot + b.count && b.slot < a.slot + a.count) return wrong("overlaps with another binding");
        }
        if (!a.bindless) continue;
        if (!bindless) return wrong("this graphics card has no bindless resources");
        if (++arrays > 1) return wrong("only one bindless array per space is possible");
        const bool last = std::ranges::none_of(
            group.bindings, [&](const Binding& b) { return register_kind(b.type) == 't' && b.slot > a.slot; });
        if (kind != 't' || !last) return wrong("a bindless array must be the last t register");
    }
    return {};
}

nri::ShaderDesc shader_desc(const ShaderCode& code, Backend backend) {
    const std::span<const std::byte> bytes = backend == Backend::Direct3D12 ? code.dxil : code.spirv;
    nri::ShaderDesc desc = {};
    desc.stage = to_nri(code.stage);
    desc.bytecode = bytes.data();
    desc.size = bytes.size();
    desc.entryPointName = code.entry;
    return desc;
}

}  // namespace

// --- pipelines -----------------------------------------------------------------------

Result<PipelineLayout> Device::create_pipeline_layout(const PipelineLayoutDesc& desc) {
    DeviceImpl& d = *impl_;
    std::string key = key_of(desc);
    if (const auto known = d.layout_by_key.find(key); known != d.layout_by_key.end()) return known->second;

    const auto wrong = [&](std::string_view what) {
        return Error{std::format("pipeline layout '{}': {}", desc.name, what)};
    };
    if (desc.push_constants % 4 != 0 || desc.push_constants > d.capabilities.max_push_constants) {
        return wrong(std::format("push constants must be a multiple of 4 and at most {} bytes",
                                 d.capabilities.max_push_constants));
    }
    std::vector<std::vector<nri::DescriptorRangeDesc>> ranges;
    std::vector<nri::DescriptorSetDesc> sets;
    for (std::size_t i = 0; i < desc.groups.size(); ++i) {
        const auto space = static_cast<std::uint32_t>(i + 1);
        if (const Result<void> ok = check_group(desc.groups[i], space, d.capabilities.bindless); !ok) {
            return wrong(ok.error());
        }
        std::vector<nri::DescriptorRangeDesc>& list = ranges.emplace_back();
        for (const Binding& b : desc.groups[i].bindings) {
            nri::DescriptorRangeBits flags = nri::DescriptorRangeBits::NONE;
            if (b.count > 1 || b.bindless) flags |= nri::DescriptorRangeBits::ARRAY;
            if (b.bindless) {
                flags |= nri::DescriptorRangeBits::PARTIALLY_BOUND | nri::DescriptorRangeBits::VARIABLE_SIZED_ARRAY |
                         nri::DescriptorRangeBits::ALLOW_UPDATE_AFTER_SET;
            }
            list.push_back({.baseRegisterIndex = b.slot,
                            .descriptorNum = b.count,
                            .descriptorType = to_nri(b.type),
                            .shaderStages = nri::StageBits::ALL,
                            .flags = flags});
        }
    }
    for (std::size_t i = 0; i < ranges.size(); ++i) {
        sets.push_back({.registerSpace = static_cast<std::uint32_t>(i + 1),
                        .ranges = ranges[i].data(),
                        .rangeNum = static_cast<std::uint32_t>(ranges[i].size())});
    }
    const nri::RootConstantDesc constants = {
        .registerIndex = 0, .size = desc.push_constants, .shaderStages = nri::StageBits::ALL};
    nri::PipelineLayoutDesc native = {};
    native.rootRegisterSpace = 0;
    native.rootConstants = &constants;
    native.rootConstantNum = desc.push_constants > 0 ? 1 : 0;
    native.descriptorSets = sets.data();
    native.descriptorSetNum = static_cast<std::uint32_t>(sets.size());
    native.shaderStages = nri::StageBits::ALL;

    LayoutObject object;
    object.desc = desc;
    object.free_sets.resize(desc.groups.size());
    const nri::Result result = d.core.CreatePipelineLayout(*d.device, native, object.native);
    if (result != nri::Result::SUCCESS) return wrong(to_string(result));
    d.name(object.native, desc.name);
    const PipelineLayout layout = d.layouts.add(std::move(object));
    d.layout_by_key.emplace(std::move(key), layout);
    return layout;
}

Result<Pipeline> Device::create_graphics_pipeline(const GraphicsPipelineDesc& desc) {
    DeviceImpl& d = *impl_;
    const auto wrong = [&](std::string_view what) { return Error{std::format("pipeline '{}': {}", desc.name, what)}; };
    const LayoutObject* layout = d.layouts.get(desc.layout);
    if (!layout) return wrong("no pipeline layout");
    PipelineObject object{.layout = desc.layout, .vertex_buffers = desc.vertex_buffers};

    std::vector<nri::ShaderDesc> shaders;
    std::vector<std::uint32_t> vertex_code;
    bool vertex = false;
    for (const ShaderCode& code : desc.shaders) {
        if (code.stage == ShaderStage::Compute) return wrong("a compute shader does not belong here");
        vertex |= code.stage == ShaderStage::Vertex;
        object.mesh |= code.stage == ShaderStage::Mesh;
        shaders.push_back(shader_desc(code, d.capabilities.backend));
        if (shaders.back().size == 0) return wrong(std::format("shader '{}' has no code for this backend", code.entry));
        if (code.stage == ShaderStage::Vertex && d.capabilities.backend != Backend::Direct3D12) {
            vertex_code = with_invariant_position(code.spirv);
            shaders.back().bytecode = vertex_code.data();
            shaders.back().size = vertex_code.size() * sizeof(std::uint32_t);
        }
    }
    if (vertex == object.mesh) return wrong("needs either a vertex or a mesh shader");
    if (object.mesh && !d.capabilities.mesh_shaders) return wrong("this graphics card has no mesh shaders");

    std::vector<nri::VertexAttributeDesc> attributes;
    for (const VertexAttribute& a : desc.attributes) {
        if (a.buffer >= desc.vertex_buffers.size()) return wrong("a vertex attribute names a missing vertex buffer");
        attributes.push_back({.d3d = {"ATTR", a.location},
                              .vk = {a.location},
                              .offset = a.offset,
                              .format = to_nri(a.format),
                              .streamIndex = static_cast<std::uint16_t>(a.buffer)});
    }
    std::vector<nri::VertexStreamDesc> streams;
    for (const VertexBufferLayout& b : desc.vertex_buffers) {
        streams.push_back({.bindingSlot = static_cast<std::uint16_t>(streams.size()),
                           .stepRate = b.per_instance ? nri::VertexStreamStepRate::PER_INSTANCE
                                                      : nri::VertexStreamStepRate::PER_VERTEX,
                           .stride = static_cast<std::uint16_t>(b.stride)});
    }
    const nri::VertexInputDesc input = {.attributes = attributes.data(),
                                        .attributeNum = static_cast<std::uint8_t>(attributes.size()),
                                        .streams = streams.data(),
                                        .streamNum = static_cast<std::uint8_t>(streams.size())};
    std::vector<nri::ColorAttachmentDesc> colors;
    for (const ColorTargetDesc& target : desc.colors)
        colors.push_back(to_nri(target));
    nri::MultisampleDesc multisample = {};
    multisample.sampleMask = nri::ALL;
    multisample.sampleNum = static_cast<nri::Sample_t>(desc.samples);

    nri::GraphicsPipelineDesc native = {};
    native.pipelineLayout = layout->native;
    native.vertexInput = streams.empty() ? nullptr : &input;
    native.inputAssembly.topology = to_nri(desc.topology);
    native.rasterization.depthBias = {.constant = desc.depth.bias, .clamp = 0.0f, .slope = desc.depth.slope_bias};
    native.rasterization.fillMode = desc.wireframe ? nri::FillMode::WIREFRAME : nri::FillMode::SOLID;
    native.rasterization.cullMode = desc.cull == Cull::None    ? nri::CullMode::NONE
                                    : desc.cull == Cull::Front ? nri::CullMode::FRONT
                                                               : nri::CullMode::BACK;
    native.rasterization.frontCounterClockwise = true;
    native.rasterization.depthClamp = desc.depth_clamp;
    native.multisample = desc.samples > 1 ? &multisample : nullptr;
    native.outputMerger.colors = colors.data();
    native.outputMerger.colorNum = static_cast<std::uint32_t>(colors.size());
    if (desc.depth.format != Format::Unknown) {
        native.outputMerger.depthStencilFormat = to_nri(desc.depth.format);
        native.outputMerger.depth.compareOp = to_nri(desc.depth.compare);
        native.outputMerger.depth.write = desc.depth.write;
    }
    native.shaders = shaders.data();
    native.shaderNum = static_cast<std::uint32_t>(shaders.size());
    const nri::Result result = d.core.CreateGraphicsPipeline(*d.device, native, object.native);
    if (result != nri::Result::SUCCESS) return wrong(to_string(result));
    d.name(object.native, desc.name);
    return d.pipelines.add(std::move(object));
}

Result<Pipeline> Device::create_compute_pipeline(const ComputePipelineDesc& desc) {
    DeviceImpl& d = *impl_;
    const auto wrong = [&](std::string_view what) { return Error{std::format("pipeline '{}': {}", desc.name, what)}; };
    const LayoutObject* layout = d.layouts.get(desc.layout);
    if (!layout) return wrong("no pipeline layout");
    if (desc.shader.stage != ShaderStage::Compute) return wrong("needs a compute shader");
    PipelineObject object{.layout = desc.layout, .compute = true};
    nri::ComputePipelineDesc native = {};
    native.pipelineLayout = layout->native;
    native.shader = shader_desc(desc.shader, d.capabilities.backend);
    if (native.shader.size == 0) return wrong("the shader has no code for this backend");
    const nri::Result result = d.core.CreateComputePipeline(*d.device, native, object.native);
    if (result != nri::Result::SUCCESS) return wrong(to_string(result));
    d.name(object.native, desc.name);
    return d.pipelines.add(std::move(object));
}

void Device::destroy(Pipeline pipeline) {
    DeviceImpl& d = *impl_;
    const std::unique_ptr<PipelineObject> object = d.pipelines.remove(pipeline);
    if (!object) {
        if (pipeline) log::error("GPU: destroy: no such pipeline");
        return;
    }
    d.discard([&d, native = object->native] { d.core.DestroyPipeline(native); });
}

// --- bind groups ---------------------------------------------------------------------

Result<nri::DescriptorSet*> DeviceImpl::allocate_set(PipelineLayout layout, std::uint32_t space) {
    LayoutObject* object = layouts.get(layout);
    if (!object || space == 0 || space > object->desc.groups.size()) {
        return Error{std::format("the pipeline layout has no group for space{}", space)};
    }
    std::vector<nri::DescriptorSet*>& free = object->free_sets[space - 1];
    if (!free.empty()) {
        nri::DescriptorSet* set = free.back();
        free.pop_back();
        return set;
    }
    std::array<std::uint32_t, 6> needed = {};
    std::uint32_t variable = 0;
    for (const Binding& b : object->desc.groups[space - 1].bindings) {
        needed[static_cast<std::size_t>(b.type)] += b.count;
        if (b.bindless) variable = b.count;
    }
    bool enough = sets_left > 0;
    for (std::size_t i = 0; i < needed.size(); ++i)
        enough &= needed[i] <= descriptors_left[i];
    if (!enough) return Error{"too many bind groups exist at the same time"};
    nri::DescriptorSet* set = nullptr;
    const nri::Result result =
        core.AllocateDescriptorSets(*descriptor_pool, *object->native, space - 1, &set, 1, variable);
    if (result != nri::Result::SUCCESS) return Error{std::format("cannot create a bind group: {}", to_string(result))};
    --sets_left;
    for (std::size_t i = 0; i < needed.size(); ++i)
        descriptors_left[i] -= needed[i];
    return set;
}

Result<void> DeviceImpl::write_group(GroupObject& group, std::span<const BindGroupEntry> entries, bool complete) {
    const std::vector<Binding>& bindings = layouts.get(group.layout)->desc.groups[group.space - 1].bindings;
    std::vector<nri::Descriptor*> descriptors(entries.size());
    std::vector<nri::UpdateDescriptorRangeDesc> updates;
    std::vector<std::uint32_t> written(bindings.size(), 0);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const BindGroupEntry& entry = entries[i];
        const auto wrong = [&](std::string_view what) {
            return Error{std::format("bind group, {}{} in space{}: {}", register_kind(entry.type), entry.slot,
                                     group.space, what)};
        };
        const auto binding = std::ranges::find_if(
            bindings, [&](const Binding& b) { return b.type == entry.type && b.slot == entry.slot; });
        if (binding == bindings.end()) return wrong("the layout has no such binding");
        if (entry.element >= binding->count) return wrong("the array is not that long");
        if (!complete && !binding->bindless) return wrong("only bindless arrays can be changed");

        switch (entry.type) {
        case BindingType::ConstantBuffer:
        case BindingType::StructuredBuffer:
        case BindingType::StorageBuffer: {
            const BufferObject* buffer = buffers.get(entry.buffer.buffer);
            if (!buffer) return wrong("no such buffer");
            const std::uint64_t offset = entry.buffer.offset;
            if (offset >= buffer->desc.size || entry.buffer.size > buffer->desc.size - offset) {
                return wrong("the range is outside of the buffer");
            }
            nri::BufferViewDesc view = {};
            view.buffer = buffer->native;
            view.offset = offset;
            view.size = entry.buffer.size == 0 ? buffer->desc.size - offset : entry.buffer.size;
            if (entry.type == BindingType::ConstantBuffer) {
                if (offset % 256 != 0) return wrong("the offset of a constant buffer must be a multiple of 256");
                view.type = nri::BufferView::CONSTANT_BUFFER;
                view.size = (view.size + 255) / 256 * 256;
                if (view.size > capabilities.max_constant_buffer_range) {
                    return wrong(
                        std::format("a constant buffer has at most {} bytes", capabilities.max_constant_buffer_range));
                }
            } else {
                const bool storage = entry.type == BindingType::StorageBuffer;
                view.structureStride = entry.buffer.stride;
                if (entry.buffer.stride > 0) {
                    view.type =
                        storage ? nri::BufferView::STORAGE_STRUCTURED_BUFFER : nri::BufferView::STRUCTURED_BUFFER;
                    if (offset % entry.buffer.stride != 0) return wrong("the offset must be a multiple of the stride");
                    view.size = view.size / entry.buffer.stride * entry.buffer.stride;
                } else {
                    view.type =
                        storage ? nri::BufferView::STORAGE_BYTE_ADDRESS_BUFFER : nri::BufferView::BYTE_ADDRESS_BUFFER;
                    view.size = (view.size + 3) / 4 * 4;
                }
            }
            const nri::Result result = core.CreateBufferView(view, descriptors[i]);
            if (result != nri::Result::SUCCESS) return wrong(to_string(result));
            group.buffer_views.push_back(descriptors[i]);
            break;
        }
        case BindingType::Texture:
        case BindingType::StorageTexture: {
            const Result<nri::Descriptor*> view =
                texture_view(entry.texture, entry.type == BindingType::Texture ? nri::TextureView::TEXTURE
                                                                               : nri::TextureView::STORAGE_TEXTURE);
            if (!view) return wrong(view.error());
            descriptors[i] = view.value();
            break;
        }
        case BindingType::Sampler: {
            const SamplerObject* sampler = samplers.get(entry.sampler);
            if (!sampler) return wrong("no such sampler");
            descriptors[i] = sampler->native;
            break;
        }
        }
        const auto range = static_cast<std::uint32_t>(binding - bindings.begin());
        ++written[range];
        updates.push_back({.descriptorSet = group.native,
                           .rangeIndex = range,
                           .baseDescriptor = entry.element,
                           .descriptors = &descriptors[i],
                           .descriptorNum = 1});
    }
    if (complete) {
        for (std::size_t i = 0; i < bindings.size(); ++i) {
            if (bindings[i].bindless || written[i] == bindings[i].count) continue;
            return Error{std::format("bind group: {}{} in space{} needs {} entries, not {}",
                                     register_kind(bindings[i].type), bindings[i].slot, group.space, bindings[i].count,
                                     written[i])};
        }
    }
    if (!updates.empty()) core.UpdateDescriptorRanges(updates.data(), static_cast<std::uint32_t>(updates.size()));
    return {};
}

Result<BindGroup> DeviceImpl::create_group(PipelineLayout layout, std::uint32_t space,
                                           std::span<const BindGroupEntry> entries) {
    const Result<nri::DescriptorSet*> set = allocate_set(layout, space);
    if (!set) return Error{set.error()};
    GroupObject object{.layout = layout, .space = space, .native = set.value(), .buffer_views = {}};
    if (Result<void> result = write_group(object, entries, true); !result) {
        release(object);
        return Error{result.error()};
    }
    return groups.add(std::move(object));
}

Result<BindGroup> Device::create_bind_group(PipelineLayout layout, std::uint32_t space,
                                            std::span<const BindGroupEntry> entries) {
    return impl_->create_group(layout, space, entries);
}

Result<BindGroup> Device::transient_bind_group(PipelineLayout layout, std::uint32_t space,
                                               std::span<const BindGroupEntry> entries) {
    if (!impl_->in_frame) return Error{"transient bind groups only exist between begin_frame and end_frame"};
    Result<BindGroup> group = impl_->create_group(layout, space, entries);
    if (group) impl_->transient_groups.push_back(group.value());
    return group;
}

Result<void> Device::update_bind_group(BindGroup group, std::span<const BindGroupEntry> entries) {
    GroupObject* object = impl_->groups.get(group);
    if (!object) return Error{"update_bind_group: no such bind group"};
    return impl_->write_group(*object, entries, false);
}

void DeviceImpl::release(GroupObject& object) {
    for (nri::Descriptor* view : object.buffer_views)
        core.DestroyDescriptor(view);
    object.buffer_views.clear();
    layouts.get(object.layout)->free_sets[object.space - 1].push_back(object.native);
}

void DeviceImpl::destroy(BindGroup group) {
    std::unique_ptr<GroupObject> object = groups.remove(group);
    if (!object) {
        if (group) log::error("GPU: destroy: no such bind group");
        return;
    }
    discard([this, shared = std::shared_ptr<GroupObject>(std::move(object))] { release(*shared); });
}

void Device::destroy(BindGroup group) { impl_->destroy(group); }

}  // namespace maze::gpu

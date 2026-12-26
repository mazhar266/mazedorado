// Recording of commands.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "device_impl.hpp"
#include "maze/core/log.hpp"

namespace maze::gpu {
namespace {

constexpr std::uint32_t kLabelColor = 0xFF60A0E0;

nri::BindPoint bind_point(const PipelineObject& pipeline) {
    return pipeline.compute ? nri::BindPoint::COMPUTE : nri::BindPoint::GRAPHICS;
}

}  // namespace

// --- states ------------------------------------------------------------------------

void CommandList::transition(Texture texture, State state) {
    if (device_.device_lost) return;
    TextureObject* object = device_.textures.get(texture);
    if (!object) return log::error("GPU: transition: no such texture");
    if (device_.rendering) return log::error("GPU: transition inside of a render pass");
    const State before = object->state.current;
    if (before == state && !writes(state)) return;
    nri::CommandBuffer* list = device_.main_commands();
    if (!list) return;
    device_.touch(texture, *object);
    device_.barrier(*list, *object, before, state);
    object->state.current = state;
}

void CommandList::transition(Buffer buffer, State state) {
    if (device_.device_lost) return;
    BufferObject* object = device_.buffers.get(buffer);
    if (!object) return log::error("GPU: transition: no such buffer");
    if (device_.rendering) return log::error("GPU: transition inside of a render pass");
    if (object->desc.memory != Memory::Device) return;
    const State before = object->state.current;
    if (!writes(state) && before != State::Undefined && has(before, state)) return;
    nri::CommandBuffer* list = device_.main_commands();
    if (!list) return;
    device_.touch(buffer, *object);
    device_.barrier(*list, *object, before, state);
    object->state.current = state;
}

void CommandList::barrier(std::span<const TextureBarrier> barriers) {
    if (device_.device_lost) return;
    if (device_.rendering) return log::error("GPU: barrier inside of a render pass");
    nri::CommandBuffer* list = device_.main_commands();
    if (!list) return;
    std::vector<nri::TextureBarrierDesc> native;
    for (const TextureBarrier& b : barriers) {
        TextureObject* object = device_.textures.get(b.texture);
        if (!object) {
            log::error("GPU: barrier: no such texture");
            continue;
        }
        device_.touch(b.texture, *object);
        nri::TextureBarrierDesc desc = {};
        desc.texture = object->native;
        desc.before = to_nri(b.before, object->desc);
        desc.after = to_nri(b.after, object->desc);
        desc.mipOffset = static_cast<nri::Dim_t>(b.mip);
        desc.mipNum = static_cast<nri::Dim_t>(b.mips);
        desc.layerOffset = static_cast<nri::Dim_t>(b.layer);
        desc.layerNum = static_cast<nri::Dim_t>(b.layers);
        native.push_back(desc);
        if (b.mip == 0 && b.mips == 0 && b.layer == 0 && b.layers == 0) object->state.current = b.after;
    }
    if (native.empty()) return;
    nri::BarrierDesc desc = {};
    desc.textures = native.data();
    desc.textureNum = static_cast<std::uint32_t>(native.size());
    device_.core.CmdBarrier(*list, desc);
}

void CommandList::set_tracked_state(Texture texture, State state) {
    TextureObject* object = device_.textures.get(texture);
    if (!object) return log::error("GPU: set_tracked_state: no such texture");
    device_.touch(texture, *object);
    object->state.current = state;
}

// --- render passes -----------------------------------------------------------------

void CommandList::begin_rendering(const RenderPass& pass) {
    if (device_.device_lost) return;
    if (device_.rendering) return log::error("GPU: begin_rendering inside of a render pass");
    nri::CommandBuffer* list = device_.main_commands();
    if (!list) return;
    int width = 0;
    int height = 0;
    const auto size_of = [&](const TextureView& view) {
        const TextureDesc& desc = device_.textures.get(view.texture)->desc;
        width = std::max(1, desc.width >> view.mip);
        height = std::max(1, desc.height >> view.mip);
    };
    const auto store = [](Store s) { return s == Store::Keep ? nri::StoreOp::STORE : nri::StoreOp::DISCARD; };
    const auto load = [](Load l) { return l == Load::Clear ? nri::LoadOp::CLEAR : nri::LoadOp::LOAD; };

    std::vector<nri::AttachmentDesc> colors;
    for (const ColorAttachment& a : pass.colors) {
        const Result<nri::Descriptor*> view = device_.texture_view(a.view, nri::TextureView::COLOR_ATTACHMENT);
        if (!view) return log::error("GPU: begin_rendering: {}", view.error());
        nri::AttachmentDesc& desc = colors.emplace_back();
        desc = {};
        desc.descriptor = view.value();
        desc.clearValue.color.f = {a.clear[0], a.clear[1], a.clear[2], a.clear[3]};
        desc.loadOp = load(a.load);
        desc.storeOp = store(a.store);
        if (a.resolve.texture) {
            const Result<nri::Descriptor*> resolve =
                device_.texture_view(a.resolve, nri::TextureView::COLOR_ATTACHMENT);
            if (!resolve) return log::error("GPU: begin_rendering: {}", resolve.error());
            desc.resolveOp = nri::ResolveOp::AVERAGE;
            desc.resolveDst = resolve.value();
        }
        size_of(a.view);
    }
    nri::RenderingDesc desc = {};
    desc.colors = colors.data();
    desc.colorNum = static_cast<std::uint32_t>(colors.size());
    if (pass.depth.view.texture) {
        const Result<nri::Descriptor*> view =
            device_.texture_view(pass.depth.view, nri::TextureView::DEPTH_STENCIL_ATTACHMENT, pass.depth.read_only);
        if (!view) return log::error("GPU: begin_rendering: {}", view.error());
        desc.depth.descriptor = view.value();
        desc.depth.clearValue.depthStencil = {.depth = pass.depth.clear, .stencil = 0};
        desc.depth.loadOp = pass.depth.read_only ? nri::LoadOp::LOAD : load(pass.depth.load);
        // Storing counts as writing, even if nothing was written.
        desc.depth.storeOp = pass.depth.read_only ? nri::StoreOp::NONE : store(pass.depth.store);
        size_of(pass.depth.view);
    }
    if (width == 0) return log::error("GPU: begin_rendering without a target");
    device_.core.CmdBeginRendering(*list, desc);
    device_.rendering = true;
    set_viewport({0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)});
    set_scissor({0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)});
}

void CommandList::end_rendering() {
    if (device_.device_lost) return;
    if (!device_.rendering) return log::error("GPU: end_rendering without begin_rendering");
    device_.core.CmdEndRendering(*device_.main_commands());
    device_.rendering = false;
}

void CommandList::set_viewport(Rect pixels, float min_depth, float max_depth) {
    if (device_.device_lost) return;
    if (!device_.rendering) return log::error("GPU: set_viewport outside of a render pass");
    const nri::Viewport viewport = {pixels.x, pixels.y, pixels.w, pixels.h, min_depth, max_depth, false};
    device_.core.CmdSetViewports(*device_.main_commands(), &viewport, 1);
}

void CommandList::set_scissor(Rect pixels) {
    if (device_.device_lost) return;
    if (!device_.rendering) return log::error("GPU: set_scissor outside of a render pass");
    const auto clamp = [](float value) { return static_cast<int>(std::clamp(value, 0.0f, 32767.0f)); };
    const int left = clamp(std::floor(pixels.x));
    const int top = clamp(std::floor(pixels.y));
    const int right = std::max(left, clamp(std::ceil(pixels.x + pixels.w)));
    const int bottom = std::max(top, clamp(std::ceil(pixels.y + pixels.h)));
    const nri::Rect rect = {static_cast<std::int16_t>(left), static_cast<std::int16_t>(top),
                            static_cast<nri::Dim_t>(right - left), static_cast<nri::Dim_t>(bottom - top)};
    device_.core.CmdSetScissors(*device_.main_commands(), &rect, 1);
}

// --- what to draw with ---------------------------------------------------------------

void CommandList::set_pipeline(Pipeline pipeline) {
    if (device_.device_lost) return;
    const PipelineObject* object = device_.pipelines.get(pipeline);
    nri::CommandBuffer* list = device_.main_commands();
    if (!object || !list) {
        device_.pipeline = {};
        return log::error("GPU: set_pipeline: no such pipeline");
    }
    // NRI has one current layout for graphics and compute together, so changing between them sets it again.
    PipelineLayout& bound = device_.bound_layout[object->compute ? 1 : 0];
    if (bound != object->layout) {
        device_.bound_layout[object->compute ? 0 : 1] = {};
        device_.core.CmdSetPipelineLayout(*list, bind_point(*object), *device_.layouts.get(object->layout)->native);
        bound = object->layout;
    }
    device_.core.CmdSetPipeline(*list, *object->native);
    device_.pipeline = pipeline;
}

void CommandList::bind_group(std::uint32_t space, BindGroup group) {
    if (device_.device_lost) return;
    const PipelineObject* pipeline = device_.pipelines.get(device_.pipeline);
    const GroupObject* object = device_.groups.get(group);
    if (!pipeline) return log::error("GPU: bind_group before set_pipeline");
    if (!object) return log::error("GPU: bind_group: no such bind group");
    if (object->layout != pipeline->layout || object->space != space) {
        return log::error("GPU: bind_group: the group was made for another layout or space");
    }
    device_.core.CmdSetDescriptorSet(
        *device_.main_commands(),
        {.setIndex = space - 1, .descriptorSet = object->native, .bindPoint = bind_point(*pipeline)});
}

void CommandList::push_constants(std::span<const std::byte> bytes) {
    if (device_.device_lost) return;
    const PipelineObject* pipeline = device_.pipelines.get(device_.pipeline);
    if (!pipeline) return log::error("GPU: push_constants before set_pipeline");
    const std::uint32_t size = device_.layouts.get(pipeline->layout)->desc.push_constants;
    if (bytes.size() != size) {
        return log::error("GPU: push_constants: {} bytes, but the layout has {}", bytes.size(), size);
    }
    if (size == 0) return;
    device_.core.CmdSetRootConstants(
        *device_.main_commands(),
        {.rootConstantIndex = 0, .data = bytes.data(), .size = size, .offset = 0, .bindPoint = bind_point(*pipeline)});
}

void CommandList::set_vertex_buffer(std::uint32_t slot, Buffer buffer, std::uint64_t offset) {
    if (device_.device_lost) return;
    const PipelineObject* pipeline = device_.pipelines.get(device_.pipeline);
    const BufferObject* object = device_.buffers.get(buffer);
    if (!pipeline || slot >= pipeline->vertex_buffers.size()) {
        return log::error("GPU: set_vertex_buffer: the pipeline has no vertex buffer {}", slot);
    }
    if (!object || offset >= object->desc.size) return log::error("GPU: set_vertex_buffer: no such buffer");
    const nri::VertexBufferDesc desc = {
        .buffer = object->native, .offset = offset, .stride = pipeline->vertex_buffers[slot].stride};
    device_.core.CmdSetVertexBuffers(*device_.main_commands(), slot, &desc, 1);
}

void CommandList::set_index_buffer(Buffer buffer, std::uint64_t offset, bool wide) {
    if (device_.device_lost) return;
    const BufferObject* object = device_.buffers.get(buffer);
    nri::CommandBuffer* list = device_.main_commands();
    if (!object || !list || offset >= object->desc.size) return log::error("GPU: set_index_buffer: no such buffer");
    device_.core.CmdSetIndexBuffer(*list, *object->native, offset,
                                   wide ? nri::IndexType::UINT32 : nri::IndexType::UINT16);
}

// --- drawing -------------------------------------------------------------------------

bool CommandList::can_draw(const char* what) {
    if (device_.device_lost) return false;
    const PipelineObject* pipeline = device_.pipelines.get(device_.pipeline);
    if (device_.rendering && pipeline && !pipeline->compute) return true;
    log::error("GPU: {} needs a render pass and a graphics pipeline", what);
    return false;
}

void CommandList::draw(const DrawArguments& a) {
    if (device_.device_lost) return;
    if (!can_draw("draw") || a.vertex_count == 0 || a.instance_count == 0) return;
    device_.core.CmdDraw(*device_.main_commands(),
                         {a.vertex_count, a.instance_count, a.first_vertex, a.first_instance});
}

void CommandList::draw_indexed(const DrawIndexedArguments& a) {
    if (device_.device_lost) return;
    if (!can_draw("draw_indexed") || a.index_count == 0 || a.instance_count == 0) return;
    device_.core.CmdDrawIndexed(*device_.main_commands(),
                                {a.index_count, a.instance_count, a.first_index, a.vertex_offset, a.first_instance});
}

static_assert(sizeof(DrawArguments) == sizeof(nri::DrawDesc));
static_assert(sizeof(DrawIndexedArguments) == sizeof(nri::DrawIndexedDesc));
static_assert(sizeof(DispatchArguments) == sizeof(nri::DispatchDesc));
static_assert(sizeof(DispatchArguments) == sizeof(nri::DrawMeshTasksDesc));

void CommandList::draw_indirect(const IndirectDraw& draw) {
    if (device_.device_lost) return;
    const BufferObject* arguments = device_.buffers.get(draw.arguments);
    const BufferObject* count = device_.buffers.get(draw.count);
    if (!can_draw("draw_indirect")) return;
    if (!arguments || (draw.count && !count)) return log::error("GPU: draw_indirect: no such buffer");
    device_.core.CmdDrawIndirect(*device_.main_commands(), *arguments->native, draw.offset, draw.max_count,
                                 sizeof(DrawArguments), count ? count->native : nullptr, draw.count_offset);
}

void CommandList::draw_indexed_indirect(const IndirectDraw& draw) {
    if (device_.device_lost) return;
    const BufferObject* arguments = device_.buffers.get(draw.arguments);
    const BufferObject* count = device_.buffers.get(draw.count);
    if (!can_draw("draw_indexed_indirect")) return;
    if (!arguments || (draw.count && !count)) return log::error("GPU: draw_indexed_indirect: no such buffer");
    device_.core.CmdDrawIndexedIndirect(*device_.main_commands(), *arguments->native, draw.offset, draw.max_count,
                                        sizeof(DrawIndexedArguments), count ? count->native : nullptr,
                                        draw.count_offset);
}

void CommandList::draw_mesh_tasks(const DispatchArguments& groups) {
    if (device_.device_lost) return;
    if (!can_draw("draw_mesh_tasks")) return;
    if (!device_.pipelines.get(device_.pipeline)->mesh) return log::error("GPU: draw_mesh_tasks without a mesh shader");
    device_.mesh.CmdDrawMeshTasks(*device_.main_commands(), {groups.x, groups.y, groups.z});
}

void CommandList::draw_mesh_tasks_indirect(const IndirectDraw& draw) {
    if (device_.device_lost) return;
    const BufferObject* arguments = device_.buffers.get(draw.arguments);
    const BufferObject* count = device_.buffers.get(draw.count);
    if (!can_draw("draw_mesh_tasks_indirect")) return;
    if (!device_.pipelines.get(device_.pipeline)->mesh) return log::error("GPU: draw_mesh_tasks without a mesh shader");
    if (!arguments || (draw.count && !count)) return log::error("GPU: draw_mesh_tasks_indirect: no such buffer");
    device_.mesh.CmdDrawMeshTasksIndirect(*device_.main_commands(), *arguments->native, draw.offset, draw.max_count,
                                          sizeof(DispatchArguments), count ? count->native : nullptr,
                                          draw.count_offset);
}

// --- compute and copies ----------------------------------------------------------------

void CommandList::dispatch(const DispatchArguments& groups) {
    if (device_.device_lost) return;
    const PipelineObject* pipeline = device_.pipelines.get(device_.pipeline);
    if (device_.rendering || !pipeline || !pipeline->compute) {
        return log::error("GPU: dispatch needs a compute pipeline, outside of a render pass");
    }
    device_.core.CmdDispatch(*device_.main_commands(), {groups.x, groups.y, groups.z});
}

void CommandList::dispatch_indirect(Buffer arguments, std::uint64_t offset) {
    if (device_.device_lost) return;
    const PipelineObject* pipeline = device_.pipelines.get(device_.pipeline);
    const BufferObject* object = device_.buffers.get(arguments);
    if (device_.rendering || !pipeline || !pipeline->compute || !object) {
        return log::error("GPU: dispatch_indirect needs a compute pipeline and a buffer, outside of a render pass");
    }
    device_.core.CmdDispatchIndirect(*device_.main_commands(), *object->native, offset);
}

void CommandList::copy_buffer(Buffer target, std::uint64_t target_offset, Buffer source, std::uint64_t source_offset,
                              std::uint64_t size) {
    if (device_.device_lost) return;
    const BufferObject* to = device_.buffers.get(target);
    const BufferObject* from = device_.buffers.get(source);
    nri::CommandBuffer* list = device_.main_commands();
    if (device_.rendering || !to || !from || !list) return log::error("GPU: copy_buffer: no such buffer");
    if (target_offset + size > to->desc.size || source_offset + size > from->desc.size) {
        return log::error("GPU: copy_buffer from '{}' to '{}': outside of the buffer", from->desc.name, to->desc.name);
    }
    if (size > 0) device_.core.CmdCopyBuffer(*list, *to->native, target_offset, *from->native, source_offset, size);
}

void CommandList::copy_texture(Texture target, const TextureRegion& target_region, Texture source,
                               const TextureRegion& source_region) {
    if (device_.device_lost) return;
    const TextureObject* to = device_.textures.get(target);
    const TextureObject* from = device_.textures.get(source);
    nri::CommandBuffer* list = device_.main_commands();
    if (device_.rendering || !to || !from || !list) return log::error("GPU: copy_texture: no such texture");
    const Result<nri::TextureRegionDesc> to_region = device_.region(*to, target_region);
    const Result<nri::TextureRegionDesc> from_region = device_.region(*from, source_region);
    if (!to_region) return log::error("GPU: copy_texture: {}", to_region.error());
    if (!from_region) return log::error("GPU: copy_texture: {}", from_region.error());
    device_.core.CmdCopyTexture(*list, *to->native, &to_region.value(), *from->native, &from_region.value());
}

void CommandList::copy_texture_to_buffer(Buffer target, std::uint64_t offset, Texture source,
                                         const TextureRegion& region) {
    if (device_.device_lost) return;
    const BufferObject* to = device_.buffers.get(target);
    const TextureObject* from = device_.textures.get(source);
    nri::CommandBuffer* list = device_.main_commands();
    if (device_.rendering || !to || !from || !list) return log::error("GPU: copy_texture_to_buffer: no such object");
    const Result<nri::TextureRegionDesc> native = device_.region(*from, region);
    if (!native) return log::error("GPU: copy_texture_to_buffer: {}", native.error());
    const FormatInfo info = format_info(from->desc.format);
    const std::uint32_t row = (native.value().width + info.block_size - 1) / info.block_size * info.block_bytes;
    const std::uint32_t rows = (native.value().height + info.block_size - 1) / info.block_size;
    const auto& alignment = device_.core.GetDeviceDesc(*device_.device).memoryAlignment;
    const auto up = [](std::uint32_t value, std::uint32_t step) { return (value + step - 1) / step * step; };
    const std::uint32_t pitch = up(row, alignment.uploadBufferTextureRow);
    if (offset + std::uint64_t{pitch} * rows > to->desc.size) {
        return log::error("GPU: copy_texture_to_buffer: '{}' is too small", to->desc.name);
    }
    device_.core.CmdReadbackTextureToBuffer(
        *list, *to->native,
        {.offset = offset, .rowPitch = pitch, .slicePitch = up(pitch * rows, alignment.uploadBufferTextureSlice)},
        *from->native, native.value());
}

void CommandList::begin_label(const char* name) {
    if (device_.device_lost) return;
    nri::CommandBuffer* list = device_.main_commands();
    if (!list) return;
    device_.core.CmdBeginAnnotation(*list, name, kLabelColor);
    if (TimingFrame* frame = device_.timing()) device_.begin_timing(*frame, name);
}
void CommandList::end_label() {
    if (device_.device_lost) return;
    nri::CommandBuffer* list = device_.main_commands();
    if (!list) return;
    // The outermost entry is the frame itself.
    if (TimingFrame* frame = device_.timing(); frame && frame->open.size() > 1) device_.end_timing(*frame);
    device_.core.CmdEndAnnotation(*list);
}

}  // namespace maze::gpu

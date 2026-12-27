#pragma once
// Access to the graphics card. The only module that knows a graphics API; everything 3D is built on this class.
//
//   auto device = gpu::Device::create({.validation = true}, "game");     // no display needed
//   auto screen = device.value()->create_swap_chain(window, {});
//   ...every frame:
//   gpu::CommandList& commands = device.begin_frame();
//   if (gpu::Texture target = screen->acquire()) { ...record commands... }   // empty while minimised
//   Result<void> result = device.end_frame();                                // submits and presents
//
// Threads: main thread only, like the registry and Lua. Workers decode files and build data; the main thread hands the
// result to create_* or update_*.
//
// Lifetime: destroy() may be called at any time, also for objects that the GPU still reads. They are freed when
// the GPU is done. Everything left is freed with the Device; swap chains must be gone before.
//
// Uploads: create_* with data, update_buffer and update_texture copy the data at once and return. The GPU copy runs
// before all commands of the current (or the next) frame, whatever the order of the calls. For data that changes every
// frame use transient().
//
// States: a resource is in one State, and commands need the right one. transition() remembers the last state, so the
// caller only names the new one. Work is recorded in the order in which it runs, which makes that safe.
// CommandList::barrier takes both states and a range, and is meant for the render graph.
//
// Prepared for later, and how:
//   - Render graph: lives in this module and works on this interface. It knows all uses in advance, so it calls
//     barrier() for ranges, and may place several short-lived textures in the same memory (NRI: resourceAliasing);
//     that needs a create_texture with a memory range, which is an addition.
//   - Bindless: Binding::bindless with update_bind_group. One PipelineLayout with a big texture array can be shared
//     by all materials; groups stay bound between pipelines with the same layout.
//   - Indirect draws: draw_indirect and draw_indexed_indirect, with a count buffer where the adapter has it.
//   - Mesh shaders: ShaderStage::Mesh in a graphics pipeline and draw_mesh_tasks. Works now.
//   - Ray tracing: will add acceleration structures as a new handle, BindingType::AccelerationStructure,
//     create_ray_tracing_pipeline and CommandList::trace_rays. Buffers need two more usages. Nothing existing changes.
//   - Async compute and copy queues: begin_frame would get siblings that return a CommandList for another queue. State
//     tracking is per submission, so such lists must use barrier().
#include <memory>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

#include "maze/core/result.hpp"
#include "maze/gpu/types.hpp"

namespace maze {
class Window;
}

namespace maze::gpu {

class Device;
struct DeviceImpl;

struct TextureBarrier {
    Texture texture = {};
    State before = State::Undefined;
    State after = State::Undefined;
    int mip = 0;
    int mips = 0;    // 0: all the rest
    int layer = 0;
    int layers = 0;  // 0: all the rest
};

// Records work for the GPU. Belongs to the Device and is valid from begin_frame to end_frame.
// Mistakes such as a missing pipeline are written to the log, and the command is skipped.
class CommandList {
public:
    CommandList(const CommandList&) = delete;
    CommandList& operator=(const CommandList&) = delete;

    // Outside of a render pass. Repeat it for a state that writes (ShaderWrite*, ColorTarget, ...) before the next
    // dispatch or pass that uses the same resource: that waits for the writes before it.
    void transition(Texture texture, State state);
    void transition(Buffer buffer, State state);
    // Does not use the remembered state. After covering a part of the texture, barriers for the same texture must
    // bring all parts to one state, and end with set_tracked_state, before transition() is used again.
    void barrier(std::span<const TextureBarrier> barriers);
    void set_tracked_state(Texture texture, State state);

    // Targets must be in state ColorTarget and DepthWrite (or DepthRead). Sets viewport and scissor to the whole target.
    void begin_rendering(const RenderPass& pass);
    void end_rendering();

    void set_pipeline(Pipeline pipeline);
    // After set_pipeline. Groups and push constants stay valid until a pipeline with another layout is set, or one of
    // the other kind: graphics after compute, or compute after graphics.
    void bind_group(std::uint32_t space, BindGroup group);
    void push_constants(std::span<const std::byte> bytes);
    template <class T>
        requires std::is_trivially_copyable_v<T>
    void push_constants(const T& value) {
        push_constants(std::as_bytes(std::span(&value, 1)));
    }
    void set_vertex_buffer(std::uint32_t slot, Buffer buffer, std::uint64_t offset = 0);  // after set_pipeline
    void set_index_buffer(Buffer buffer, std::uint64_t offset = 0, bool wide = true);  // wide: 32 bit indices
    void set_viewport(Rect pixels, float min_depth = 0.0f, float max_depth = 1.0f);
    void set_scissor(Rect pixels);

    // Inside of a render pass.
    void draw(const DrawArguments& arguments);
    void draw_indexed(const DrawIndexedArguments& arguments);
    void draw_indirect(const IndirectDraw& draw);  // DrawArguments
    void draw_indexed_indirect(const IndirectDraw& draw);  // DrawIndexedArguments
    void draw_mesh_tasks(const DispatchArguments& groups);
    void draw_mesh_tasks_indirect(const IndirectDraw& draw);  // DispatchArguments

    // Outside of a render pass.
    void dispatch(const DispatchArguments& groups);
    void dispatch_indirect(Buffer arguments, std::uint64_t offset = 0);
    void copy_buffer(Buffer target, std::uint64_t target_offset, Buffer source, std::uint64_t source_offset,
                     std::uint64_t size);
    void copy_texture(Texture target, const TextureRegion& target_region, Texture source,
                      const TextureRegion& source_region);
    // Rows start at multiples of Device::readback_row_pitch.
    void copy_texture_to_buffer(Buffer target, std::uint64_t offset, Texture source, const TextureRegion& region = {});

    // Names a part of the frame for graphics debuggers, and measures it if Device::set_timing is on. May be nested, and
    // used inside of a render pass if begin and end are in the same one.
    void begin_label(const char* name);
    void end_label();

private:
    friend class Device;
    explicit CommandList(DeviceImpl& device) : device_(device) {}
    bool can_draw(const char* what);
    DeviceImpl& device_;
};

struct SwapChainConfig {
    bool vsync = true;
};

// The pictures of a window. Follows its size. The window must live longer, and must not have an SDL_Renderer.
class SwapChain {
public:
    virtual ~SwapChain() = default;
    // Once per frame, between begin_frame and end_frame. The texture is valid until end_frame, starts as Undefined and
    // is presented by end_frame. Empty if there is nothing to draw on now, such as a minimised window: skip the drawing.
    virtual Texture acquire() = 0;
    // An 8 bit format without sRGB conversion. TextureView::format = srgb_format() makes the GPU convert linear
    // colours when they are written.
    virtual Format format() const = 0;
    virtual Format srgb_format() const = 0;
    virtual int width() const = 0;  // pixels, of the last acquired picture
    virtual int height() const = 0;
    virtual void set_vsync(bool vsync) = 0;
    virtual bool vsync() const = 0;
    // False after an acquire() without a picture, and while other windows cover this one, if the system tells it. Then
    // nothing waits for the screen, and the program should wait by itself.
    virtual bool showing() const = 0;
};

class Device {
public:
    // Fails with a readable message if the machine has no usable driver. Nothing graphical is loaded before this call.
    static Result<std::unique_ptr<Device>> create(const DeviceConfig& config = {});
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    const Capabilities& capabilities() const;
    bool supports(Format format, TextureUsage usage) const;

    Result<std::unique_ptr<SwapChain>> create_swap_chain(Window& window, const SwapChainConfig& config = {});

    // `data` fills the buffer from its start.
    Result<Buffer> create_buffer(const BufferDesc& desc, std::span<const std::byte> data = {});
    // `data` has one element per mip level and layer, ordered layer 0 mip 0, layer 0 mip 1, ...; tightly packed.
    // Without data the texture is Undefined, with data it is ready for reading in shaders.
    Result<Texture> create_texture(const TextureDesc& desc, std::span<const std::span<const std::byte>> data = {});
    Result<Sampler> create_sampler(const SamplerDesc& desc);
    // The same description gives the same layout. Layouts live as long as the Device.
    Result<PipelineLayout> create_pipeline_layout(const PipelineLayoutDesc& desc);
    Result<Pipeline> create_graphics_pipeline(const GraphicsPipelineDesc& desc);
    Result<Pipeline> create_compute_pipeline(const ComputePipelineDesc& desc);
    // For `space` of the layout. Every binding needs an entry, except bindless arrays. The group does not keep its
    // resources alive.
    Result<BindGroup> create_bind_group(PipelineLayout layout, std::uint32_t space,
                                        std::span<const BindGroupEntry> entries);
    // The same, freed by itself at the end of the frame. Cheap enough for every draw.
    Result<BindGroup> transient_bind_group(PipelineLayout layout, std::uint32_t space,
                                           std::span<const BindGroupEntry> entries);
    // Changes elements of bindless arrays. Elements in use by frames in flight must not be changed.
    Result<void> update_bind_group(BindGroup group, std::span<const BindGroupEntry> entries);

    void destroy(Buffer buffer);
    void destroy(Texture texture);
    void destroy(Sampler sampler);
    void destroy(Pipeline pipeline);
    void destroy(BindGroup group);

    Result<void> update_buffer(Buffer buffer, std::uint64_t offset, std::span<const std::byte> data);
    Result<void> update_texture(Texture texture, const TextureRegion& region, std::span<const std::byte> data);

    // Buffers with Memory::Upload or Readback: always mapped. Do not touch parts that the GPU uses at the moment.
    std::span<std::byte> mapped(Buffer buffer);
    // Memory for data of this frame, usable as vertex, index, constant, structured and indirect buffer.
    // Between begin_frame and end_frame. `alignment` 0: right for constant buffers.
    Result<TransientData> transient(std::uint64_t size, std::uint64_t alignment = 0);
    template <class T>
        requires std::is_trivially_copyable_v<T>
    Result<BufferBinding> transient_constants(const T& value) {
        return transient_constants(std::as_bytes(std::span(&value, 1)));
    }
    Result<BufferBinding> transient_constants(std::span<const std::byte> bytes);

    const TextureDesc* describe(Texture texture) const;  // nullptr: no such texture
    const BufferDesc* describe(Buffer buffer) const;

    // Waits until the GPU is at most frames_in_flight behind.
    CommandList& begin_frame();
    // An error means that the device is lost: it was removed, its driver crashed, or it refused the commands. The log has
    // the reason, once. From then on commands do nothing, create_* fails, and lost() is true. Make a new Device or end.
    Result<void> end_frame();
    std::uint64_t frame_number() const;  // of the current or the last frame; the first is 1
    // True once the GPU has finished that frame. For reading buffers back without waiting.
    bool frame_finished(std::uint64_t frame);
    void wait_idle();
    bool lost() const;
    void fail_next_submission();  // for tests: as if the driver refused the next command list. The device is lost then

    // Measures every label from the next frame on. False if the adapter cannot.
    bool set_timing(bool on);
    // The newest frame that is finished, so frames_in_flight behind the current one. Never waits.
    const FrameTimings& timings() const;

    // Waits for the GPU; for tests, screenshots and tools. Not between begin_frame and end_frame.
    Result<Pixels> read_texture(Texture texture, int mip = 0, int layer = 0);
    Result<std::vector<std::byte>> read_buffer(Buffer buffer);
    std::uint32_t readback_row_pitch(Format format, int width) const;

    // With DeviceConfig::validation. True if the driver's own checks run too and not only those of the engine's library.
    bool driver_validation() const;
    // Warnings and errors since the start, the newest last (at most 100). Tests expect none.
    std::vector<std::string> validation_messages() const;

private:
    Device();
    std::unique_ptr<DeviceImpl> impl_;
};

}  // namespace maze::gpu

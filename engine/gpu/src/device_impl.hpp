#pragma once
// State behind gpu::Device. Private to the module.
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "convert.hpp"
#include "maze/gpu/device.hpp"

namespace maze::gpu {

// Slots with generations, so that a handle to a destroyed object is recognised.
template <class Tag, class T> class Pool {
public:
    Handle<Tag> add(T value) {
        std::uint32_t index = 0;
        if (free_.empty()) {
            index = static_cast<std::uint32_t>(slots_.size());
            slots_.emplace_back();
        } else {
            index = free_.back();
            free_.pop_back();
        }
        slots_[index].value = std::make_unique<T>(std::move(value));
        return {index, slots_[index].generation};
    }
    T* get(Handle<Tag> handle) const {
        if (handle.index >= slots_.size() || slots_[handle.index].generation != handle.generation) return nullptr;
        return slots_[handle.index].value.get();
    }
    std::unique_ptr<T> remove(Handle<Tag> handle) {
        if (!get(handle)) return nullptr;
        Slot& slot = slots_[handle.index];
        if (++slot.generation == 0) slot.generation = 1;
        free_.push_back(handle.index);
        return std::move(slot.value);
    }
    template <class F> void each(F&& f) {
        for (Slot& slot : slots_) {
            if (slot.value) f(*slot.value);
        }
    }

private:
    struct Slot {
        std::unique_ptr<T> value;
        std::uint32_t generation = 1;
    };
    std::vector<Slot> slots_;
    std::vector<std::uint32_t> free_;
};

// `start` is the state when the main command list of the open submission begins: uploads run at that point.
// `current` is the state after everything recorded so far.
struct Tracked {
    State start = State::Undefined;
    State current = State::Undefined;
    std::uint64_t used_by = 0;  // submission whose main list has changed `current`
};

struct BufferObject {
    BufferDesc desc;
    nri::Buffer* native = nullptr;
    std::span<std::byte> memory;  // mapped
    Tracked state;
};

struct TextureObject {
    TextureDesc desc;
    nri::Texture* native = nullptr;
    Tracked state;
    bool from_swap_chain = false;
    struct View {
        nri::TextureViewDesc desc;
        nri::Descriptor* native;
    };
    std::vector<View> views;
};

struct SamplerObject {
    nri::Descriptor* native = nullptr;
};

struct LayoutObject {
    PipelineLayoutDesc desc;
    nri::PipelineLayout* native = nullptr;
    std::vector<std::vector<nri::DescriptorSet*>> free_sets;  // per group; NRI cannot free single sets
};

struct PipelineObject {
    nri::Pipeline* native = nullptr;
    PipelineLayout layout;
    bool compute = false;
    bool mesh = false;
    std::vector<VertexBufferLayout> vertex_buffers = {};
};

struct GroupObject {
    PipelineLayout layout;
    std::uint32_t space = 1;
    nri::DescriptorSet* native = nullptr;
    std::vector<nri::Descriptor*> buffer_views;
};

// A block of memory that the CPU writes, handed out in pieces and reused when the GPU is done with it.
struct UploadBlock {
    Buffer buffer = {};
    std::uint64_t used = 0;
    std::uint64_t submission = 0;  // the last one that reads it
};

// Command lists of one submission: `uploads` runs before `main`.
struct Submission {
    // Two, because Direct3D 12 allows only one open list per allocator.
    nri::CommandAllocator* upload_allocator = nullptr;
    nri::CommandAllocator* main_allocator = nullptr;
    nri::CommandBuffer* uploads = nullptr;
    nri::CommandBuffer* main = nullptr;
    std::uint64_t value = 0;  // fence value that says it is finished; 0: never used
    bool uploads_open = false;
    bool main_open = false;
};

// Timestamps of one frame. There is one per frame in flight.
struct TimingFrame {
    nri::QueryPool* queries = nullptr;
    Buffer results;
    std::uint32_t used = 0;
    bool active = false;
    struct Label {
        Timing timing;
        std::uint32_t begin = 0;
        std::uint32_t end = 0;  // 0: still open
        std::chrono::steady_clock::time_point cpu;
    };
    std::vector<Label> labels;
    std::vector<std::size_t> open;  // indices in `labels`; SIZE_MAX for labels that found no query left
    std::uint64_t frame = 0;
};

class SwapChainImpl;

struct DeviceImpl {
    DeviceConfig config;
    Capabilities capabilities;
    nri::Device* device = nullptr;
    nri::Queue* queue = nullptr;
    nri::CoreInterface core = {};
    nri::HelperInterface helper = {};
    nri::SwapChainInterface swap_chain = {};
    nri::MeshShaderInterface mesh = {};
    bool has_swap_chain = false;
    // Direct3D 12 without the Agility SDK: buffers return to the common state after each submission.
    bool buffers_decay = false;
    bool driver_validation = false;

    Pool<BufferTag, BufferObject> buffers;
    Pool<TextureTag, TextureObject> textures;
    Pool<SamplerTag, SamplerObject> samplers;
    Pool<PipelineLayoutTag, LayoutObject> layouts;
    std::map<std::string, PipelineLayout> layout_by_key;
    Pool<PipelineTag, PipelineObject> pipelines;
    Pool<BindGroupTag, GroupObject> groups;

    // One pool for everything: Direct3D 12 can only use one at a time. What is left of it is counted here,
    // because NRI does not check it.
    nri::DescriptorPool* descriptor_pool = nullptr;
    std::uint32_t sets_left = 0;
    std::uint32_t descriptors_left[6] = {};  // by BindingType

    nri::Fence* fence = nullptr;
    std::uint64_t submitted = 0;  // fence value of the last submission
    std::vector<std::unique_ptr<Submission>> submissions;
    Submission* open = nullptr;
    std::vector<UploadBlock> blocks;
    std::uint64_t uploaded_bytes = 0;  // in the open submission
    struct Garbage {
        std::uint64_t submission;
        std::function<void()> free;
    };
    std::vector<Garbage> garbage;
    std::vector<Buffer> touched_buffers;
    std::vector<Texture> touched_textures;

    bool in_frame = false;
    std::uint64_t frame = 0;
    std::vector<std::uint64_t> frame_values;  // last frames' fence values, by frame number modulo size
    std::vector<BindGroup> transient_groups;
    std::vector<SwapChainImpl*> acquired;
    std::unique_ptr<CommandList> commands;
    bool device_lost = false;
    bool fail_next_submission = false;

    bool timing_wanted = false;
    std::vector<TimingFrame> timing_frames;
    FrameTimings timings;
    // Timing of the frame that is recorded now; nullptr if off.
    TimingFrame* timing();
    void begin_timing(TimingFrame& frame, const char* name);
    void end_timing(TimingFrame& frame);
    void start_timing_frame();
    void finish_timing_frame();

    // Recording state of the main command list.
    bool rendering = false;
    Pipeline pipeline;
    PipelineLayout bound_layout[2];  // graphics, compute

    // Written by the message callback, which may run on any thread.
    std::mutex message_mutex;
    std::vector<std::string> messages;

    ~DeviceImpl();
    Result<void> init();
    void free_everything();

    std::uint64_t completed() { return core.GetFenceValue(*fence); }
    // The submission that is recorded now; opens one if needed. nullptr after an error.
    Submission* recording();
    nri::CommandBuffer* upload_commands();
    nri::CommandBuffer* main_commands();
    Result<void> submit(std::span<const nri::FenceSubmitDesc> wait = {},
                        std::span<const nri::FenceSubmitDesc> signal = {});
    void wait_for(std::uint64_t value);
    void wait_idle();
    void collect();
    void discard(std::function<void()> free) { garbage.push_back({submitted + 1, std::move(free)}); }
    void check(nri::Result result, const char* what);  // logs errors
    void lose(const char* what, nri::Result result);

    struct Piece {
        BufferObject* object;
        Buffer buffer;
        std::uint64_t offset;
        std::span<std::byte> bytes;
    };
    Result<Piece> upload_memory(std::uint64_t size, std::uint64_t alignment);
    void free_idle_blocks();

    void touch(Buffer handle, BufferObject& object);
    void touch(Texture handle, TextureObject& object);
    // Copies made by the upload list: moves the resource to CopyDestination, and back in end_upload.
    Result<nri::CommandBuffer*> begin_upload(Buffer handle, BufferObject& object);
    Result<nri::CommandBuffer*> begin_upload(Texture handle, TextureObject& object);
    void end_upload(Buffer handle, BufferObject& object, nri::CommandBuffer& list);
    void end_upload(Texture handle, TextureObject& object, nri::CommandBuffer& list);
    void barrier(nri::CommandBuffer& list, const BufferObject& object, State before, State after);
    void barrier(nri::CommandBuffer& list, const TextureObject& object, State before, State after, int mip = 0,
                 int mips = 0, int layer = 0, int layers = 0);

    Result<Buffer> create_buffer(const BufferDesc& desc);
    Result<nri::Descriptor*> texture_view(const TextureView& view, nri::TextureView type, bool read_only = false);
    Result<nri::TextureRegionDesc> region(const TextureObject& object, const TextureRegion& region);
    Result<nri::DescriptorSet*> allocate_set(PipelineLayout layout, std::uint32_t space);
    Result<void> write_group(GroupObject& group, std::span<const BindGroupEntry> entries, bool complete);
    Result<BindGroup> create_group(PipelineLayout layout, std::uint32_t space, std::span<const BindGroupEntry> entries);
    void destroy(BindGroup group);
    void destroy(Texture texture);
    void release(TextureObject& object);
    void release(GroupObject& object);
    void name(void* object, const std::string& name);
};

class SwapChainImpl final : public SwapChain {
public:
    SwapChainImpl(DeviceImpl& device, Window& window, const SwapChainConfig& config)
        : device_(device), window_(window), config_(config) {}
    ~SwapChainImpl() override;
    Result<void> create();

    Texture acquire() override;
    Format format() const override { return format_; }
    Format srgb_format() const override {
        return format_ == Format::BGRA8Unorm ? Format::BGRA8Srgb : Format::RGBA8Srgb;
    }
    int width() const override { return width_; }
    int height() const override { return height_; }
    void set_vsync(bool vsync) override;
    bool vsync() const override { return config_.vsync; }
    bool showing() const override;

    // Used by end_frame.
    Texture current() const { return images_[image_].texture; }
    nri::Fence* acquired_semaphore() const { return acquire_semaphores_[semaphore_]; }
    nri::Fence* release_semaphore() const { return images_[image_].release; }
    void present();
    void drop() { acquired_ = false; }

private:
    enum class Status { Ready, Hidden, Failed };
    Status build();
    void clear();

    DeviceImpl& device_;
    Window& window_;
    SwapChainConfig config_;
    void* metal_view_ = nullptr;
    nri::SwapChain* native_ = nullptr;
    struct Image {
        Texture texture;
        nri::Fence* release = nullptr;
    };
    std::vector<Image> images_;
    std::vector<nri::Fence*> acquire_semaphores_;
    std::uint32_t semaphore_ = 0;
    std::uint32_t image_ = 0;
    bool showing_ = true;
    int wanted_width_ = 0;
    int wanted_height_ = 0;
    int width_ = 0;
    int height_ = 0;
    Format format_ = Format::RGBA8Unorm;
    bool acquired_ = false;
    bool outdated_ = true;
};

}  // namespace maze::gpu

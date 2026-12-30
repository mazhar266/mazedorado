// Creating the device, submissions and frames.
#include "maze/gpu/device.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <utility>

#include <vulkan/vulkan_core.h>

#include "device_impl.hpp"
#include "maze/core/log.hpp"

namespace maze::gpu {
namespace {

constexpr const char* kLost = "the graphics device was lost";

constexpr std::uint64_t kBlockSize = 4u << 20;
constexpr std::uint64_t kLargestKeptBlock = 32u << 20;
// Loading many files without drawing in between must not collect all of their data in upload memory.
constexpr std::uint64_t kUploadsPerSubmission = 32u << 20;
// Upload memory that so many submissions did not need, such as after the start of a scene, is given back.
constexpr std::uint64_t kIdleSubmissions = 60;

constexpr std::uint32_t kDescriptorSets = 8192;
constexpr std::uint32_t kSamplers = 2048;  // the limit of Direct3D 12
constexpr std::uint32_t kBuffers = 16384;
constexpr std::uint32_t kStorage = 8192;
constexpr std::uint32_t kTextures = 65536;

// Must agree with maze_slang_spirv_options in cmake/MazeShaders.cmake.
constexpr nri::VKBindingOffsets kBindingOffsets = {.sRegister = 0, .tRegister = 128, .bRegister = 32, .uRegister = 64};

void NRI_CALL on_message(nri::Message type, const char*, std::uint32_t, const char* message, void* user) {
    auto& impl = *static_cast<DeviceImpl*>(user);
    // A validation layer that is older than the driver complains about extensions that it does not know yet, which NRI
    // switches on when it creates the device. That says nothing about our use of the driver.
    const std::string_view text(message);
    const bool old_layer = text.find("is not supported by this layer") != std::string_view::npos ||
                           text.find("includes a structure with unknown VkStructureType") != std::string_view::npos;
    if (type == nri::Message::INFO || old_layer) {
        log::debug("GPU: {}", message);
        return;
    }
    if (type == nri::Message::ERROR) {
        log::error("GPU: {}", message);
    } else {
        log::warn("GPU: {}", message);
    }
    const std::scoped_lock lock(impl.message_mutex);
    if (impl.messages.size() >= 100) impl.messages.erase(impl.messages.begin());
    impl.messages.emplace_back(message);
}
// Without this, NRI stops the program at the first error.
void NRI_CALL on_abort(void*) {}

std::vector<nri::AdapterDesc> adapters(nri::GraphicsAPI api) {
    std::uint32_t count = 0;
    if (nri::nriEnumerateAdapters(nullptr, count, api) != nri::Result::SUCCESS || count == 0) return {};
    std::vector<nri::AdapterDesc> result(count);
    if (nri::nriEnumerateAdapters(result.data(), count, api) != nri::Result::SUCCESS) return {};
    result.resize(count);
    std::erase_if(result, [&](const nri::AdapterDesc& a) { return !(a.supportedGraphicsAPIs & api); });
    return result;
}

AdapterKind kind_of(nri::Architecture architecture) {
    switch (architecture) {
    case nri::Architecture::SOFTWARE: return AdapterKind::Software;
    case nri::Architecture::VIRTUAL: return AdapterKind::Virtual;
    case nri::Architecture::INTEGRATED: return AdapterKind::Integrated;
    case nri::Architecture::DISCRETE: return AdapterKind::Discrete;
    default: return AdapterKind::Unknown;
    }
}

// Validation of Vulkan is a separate package on the developer's machine. NRI goes on without it silently.
bool has_vulkan_layer(DeviceImpl& impl) {
    nri::WrapperVKInterface wrapper = {};
    if (nri::nriGetInterface(*impl.device, NRI_INTERFACE(nri::WrapperVKInterface), &wrapper) != nri::Result::SUCCESS) {
        return false;
    }
    const auto get = reinterpret_cast<PFN_vkGetInstanceProcAddr>(wrapper.GetInstanceProcAddrVK(*impl.device));
    if (!get) return false;
    const auto enumerate =
        reinterpret_cast<PFN_vkEnumerateInstanceLayerProperties>(get(nullptr, "vkEnumerateInstanceLayerProperties"));
    if (!enumerate) return false;
    std::uint32_t count = 0;
    enumerate(&count, nullptr);
    std::vector<VkLayerProperties> layers(count);
    enumerate(&count, layers.data());
    return std::ranges::any_of(layers, [](const VkLayerProperties& l) {
        return std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation") == 0;
    });
}

Capabilities report(const nri::DeviceDesc& desc) {
    Capabilities c;
    c.backend = desc.graphicsAPI == nri::GraphicsAPI::D3D12 ? Backend::Direct3D12 : Backend::Vulkan;
    c.adapter = desc.adapterDesc.name;
    c.adapter_kind = kind_of(desc.adapterDesc.architecture);
    c.video_memory = desc.adapterDesc.videoMemorySize;
    c.shader_model = desc.shaderModel % 100 + desc.shaderModel / 100 * 10;
    c.mesh_shaders = desc.features.meshShader;
    c.ray_tracing = desc.tiers.rayTracing >= 1;
    c.ray_query = desc.tiers.rayTracing >= 2;
    c.bindless = desc.tiers.bindless >= 1 && desc.tiers.resourceBinding >= 2;
    c.draw_indirect_count = desc.features.drawIndirectCount;
    c.draw_parameters = desc.shaderFeatures.drawParameters && desc.shaderFeatures.drawIndex;
    c.async_compute = desc.adapterDesc.queueNum[static_cast<std::size_t>(nri::QueueType::COMPUTE)] > 0;
    c.texture_compression_bc = desc.features.textureCompressionBC;
    c.texture_compression_astc = desc.features.textureCompressionASTC;
    // The graphics card of a virtual Mac says that it has timestamps, but all of a frame are the same: 0 ms everywhere.
    const bool virtual_mac = std::string_view(desc.adapterDesc.name).find("Paravirtual") != std::string_view::npos;
    c.timestamps = desc.features.timestamp && !virtual_mac;
    c.sampler_min_max = desc.features.filterOpMinMax;
    c.wave_operations = desc.shaderFeatures.waveQuery && desc.shaderFeatures.waveArithmetic;
    c.max_texture_size = desc.dimensions.texture2DMaxDim;
    c.max_texture_3d_size = desc.dimensions.texture3DMaxDim;
    c.max_texture_layers = desc.dimensions.textureLayerMaxNum;
    c.max_color_targets = desc.shaderStage.fragment.attachmentMaxNum;
    c.max_push_constants = desc.pipelineLayout.rootConstantMaxSize;
    c.max_constant_buffer_range = desc.memory.constantBufferMaxRange;
    c.max_bindless_textures = c.bindless ? std::min({kTextures, desc.descriptorSet.updateAfterSet.textureMaxNum,
                                                     desc.shaderStage.updateAfterSet.descriptorTextureMaxNum})
                                         : 0;
    c.max_draw_indirect = desc.other.drawIndirectMaxNum;
    c.max_compute_group_size = desc.shaderStage.compute.workGroupInvocationMaxNum;
    c.max_anisotropy = desc.other.samplerAnisotropyMax;
    return c;
}

}  // namespace

// --- DeviceImpl ----------------------------------------------------------------

Result<void> DeviceImpl::init() {
    std::vector<std::pair<nri::GraphicsAPI, nri::AdapterDesc>> candidates;
    const auto look_for = [&](nri::GraphicsAPI api) {
        std::vector<nri::AdapterDesc> found = adapters(api);
        std::erase_if(found, [&](const nri::AdapterDesc& a) {
            return (!config.allow_software && a.architecture == nri::Architecture::SOFTWARE) ||
                   std::string_view(a.name).find(config.adapter) == std::string_view::npos;
        });
        // The enum goes from slow to fast. The driver's order decides between equals.
        std::ranges::stable_sort(found, std::ranges::greater{}, [](const auto& a) { return kind_of(a.architecture); });
        for (const auto& a : found)
            candidates.emplace_back(api, a);
    };
#ifdef _WIN32
    if (config.backend != Backend::Vulkan) look_for(nri::GraphicsAPI::D3D12);
#else
    if (config.backend == Backend::Direct3D12) return Error{"Direct3D 12 only exists on Windows"};
#endif
    if (config.backend != Backend::Direct3D12) look_for(nri::GraphicsAPI::VK);
    if (candidates.empty()) {
        return Error{std::format("no graphics device for 3D found{}; a driver with {} is needed",
                                 config.adapter.empty() ? "" : " with '" + config.adapter + "' in its name",
                                 config.backend == Backend::Vulkan ? "Vulkan 1.2" : "Vulkan 1.2 or Direct3D 12")};
    }

    nri::Result result = nri::Result::FAILURE;
    for (const auto& [api, adapter] : candidates) {
        nri::QueueFamilyDesc graphics = {
            .queuePriorities = nullptr, .queueNum = 1, .queueType = nri::QueueType::GRAPHICS};
        nri::DeviceCreationDesc desc = {};
        desc.graphicsAPI = api;
        desc.adapterDesc = &adapter;
        desc.callbackInterface = {.MessageCallback = on_message, .AbortExecution = on_abort, .userArg = this};
        desc.queueFamilies = &graphics;
        desc.queueFamilyNum = 1;
        desc.vkBindingOffsets = kBindingOffsets;
        desc.enableNRIValidation = config.validation;
        desc.enableGraphicsAPIValidation = config.validation;
        desc.disableD3D12BreakOnError = true;
        result = nri::nriCreateDevice(desc, device);
        driver_validation = config.validation;
        if (result != nri::Result::SUCCESS && config.validation) {
            // Windows without the optional feature "Graphics Tools" has no debug layer, and then this fails.
            desc.enableGraphicsAPIValidation = false;
            driver_validation = false;
            result = nri::nriCreateDevice(desc, device);
        }
        if (result == nri::Result::SUCCESS) break;
        device = nullptr;
        log::warn("GPU: '{}' cannot be used: {}", adapter.name, to_string(result));
    }
    if (!device) return Error{std::format("cannot start the graphics device: {}", to_string(result))};

    if (nri::nriGetInterface(*device, NRI_INTERFACE(nri::CoreInterface), &core) != nri::Result::SUCCESS ||
        nri::nriGetInterface(*device, NRI_INTERFACE(nri::HelperInterface), &helper) != nri::Result::SUCCESS ||
        core.GetQueue(*device, nri::QueueType::GRAPHICS, 0, queue) != nri::Result::SUCCESS) {
        return Error{"the graphics device lacks basic functions"};
    }
    const nri::DeviceDesc& native = core.GetDeviceDesc(*device);
    capabilities = report(native);
    if (native.features.swapChain) {
        has_swap_chain =
            nri::nriGetInterface(*device, NRI_INTERFACE(nri::SwapChainInterface), &swap_chain) == nri::Result::SUCCESS;
    }
    if (capabilities.mesh_shaders) {
        capabilities.mesh_shaders =
            nri::nriGetInterface(*device, NRI_INTERFACE(nri::MeshShaderInterface), &mesh) == nri::Result::SUCCESS;
    }
    buffers_decay = !native.features.enhancedBarriers;
    if (config.validation) {
        if (capabilities.backend == Backend::Vulkan) driver_validation = driver_validation && has_vulkan_layer(*this);
        if (!driver_validation) log::warn("GPU: the driver's validation is not installed; only basic checks run");
    }

    nri::DescriptorPoolDesc pool = {};
    pool.descriptorSetMaxNum = sets_left = kDescriptorSets;
    const auto count = [&](BindingType type, std::uint32_t number) {
        return descriptors_left[static_cast<std::size_t>(type)] = number;
    };
    pool.samplerMaxNum = count(BindingType::Sampler, kSamplers);
    pool.constantBufferMaxNum = count(BindingType::ConstantBuffer, kBuffers);
    pool.structuredBufferMaxNum = count(BindingType::StructuredBuffer, kBuffers);
    pool.storageStructuredBufferMaxNum = count(BindingType::StorageBuffer, kStorage);
    pool.storageTextureMaxNum = count(BindingType::StorageTexture, kStorage);
    pool.textureMaxNum = count(BindingType::Texture, kTextures);
    if (capabilities.bindless) pool.flags = nri::DescriptorPoolBits::ALLOW_UPDATE_AFTER_SET;
    result = core.CreateDescriptorPool(*device, pool, descriptor_pool);
    if (result != nri::Result::SUCCESS) return Error{std::format("cannot create descriptors: {}", to_string(result))};
    result = core.CreateFence(*device, nri::FenceDesc{}, fence);
    if (result != nri::Result::SUCCESS) return Error{std::format("cannot create a fence: {}", to_string(result))};

    config.frames_in_flight = std::clamp(config.frames_in_flight, 1, 4);
    frame_values.assign(static_cast<std::size_t>(config.frames_in_flight), 0);
    log::info("3D graphics: {} on {}{}", capabilities.adapter, to_string(capabilities.backend),
              config.validation ? ", with validation" : "");
    return {};
}

DeviceImpl::~DeviceImpl() {
    if (device) free_everything();
    if (device) nri::nriDestroyDevice(device);
}

void DeviceImpl::free_everything() {
    if (core.DeviceWaitIdle) core.DeviceWaitIdle(device);
    for (Garbage& g : garbage)
        g.free();
    garbage.clear();
    groups.each([&](GroupObject& g) { release(g); });
    pipelines.each([&](PipelineObject& p) { core.DestroyPipeline(p.native); });
    layouts.each([&](LayoutObject& l) { core.DestroyPipelineLayout(l.native); });
    samplers.each([&](SamplerObject& s) { core.DestroyDescriptor(s.native); });
    textures.each([&](TextureObject& t) { release(t); });
    buffers.each([&](BufferObject& b) { core.DestroyBuffer(b.native); });
    if (!core.DestroyFence) return;
    for (const auto& s : submissions) {
        core.DestroyCommandBuffer(s->main);
        core.DestroyCommandBuffer(s->uploads);
        core.DestroyCommandAllocator(s->upload_allocator);
        core.DestroyCommandAllocator(s->main_allocator);
    }
    for (const TimingFrame& t : timing_frames)
        core.DestroyQueryPool(t.queries);
    core.DestroyDescriptorPool(descriptor_pool);
    core.DestroyFence(fence);
}

void DeviceImpl::check(nri::Result result, const char* what) {
    if (result == nri::Result::SUCCESS) return;
    if (device_lost) return;  // said already
    if (result == nri::Result::DEVICE_LOST) {
        nri::DeviceLostDump dump = {};
        nri::nriReportDeviceLostInfo(*device, dump);
        return lose(what, result);
    }
    log::error("GPU: {}: {}", what, to_string(result));
}

void DeviceImpl::lose(const char* what, nri::Result result) {
    if (device_lost) return;
    // Everything is freed from now on without waiting. After a mistake in our commands the card itself still works, so
    // it may be busy with the frames before.
    if (result != nri::Result::DEVICE_LOST) core.Wait(*fence, submitted);
    device_lost = true;
    log::error("GPU: the graphics card '{}' cannot be used any more: {}: {}", capabilities.adapter, what,
               to_string(result));
}

Submission* DeviceImpl::recording() {
    if (device_lost) return nullptr;
    if (open) return open;
    collect();
    const std::uint64_t done = completed();
    for (const auto& s : submissions) {
        if (s->value <= done) {
            open = s.get();
            break;
        }
    }
    if (!open) {
        auto s = std::make_unique<Submission>();
        nri::Result result = core.CreateCommandAllocator(*queue, s->upload_allocator);
        if (result == nri::Result::SUCCESS) result = core.CreateCommandAllocator(*queue, s->main_allocator);
        if (result == nri::Result::SUCCESS) result = core.CreateCommandBuffer(*s->upload_allocator, s->uploads);
        if (result == nri::Result::SUCCESS) result = core.CreateCommandBuffer(*s->main_allocator, s->main);
        if (result != nri::Result::SUCCESS) {
            core.DestroyCommandBuffer(s->uploads);
            core.DestroyCommandAllocator(s->upload_allocator);
            core.DestroyCommandAllocator(s->main_allocator);
            check(result, "cannot create command lists");
            return nullptr;
        }
        open = submissions.emplace_back(std::move(s)).get();
    } else if (open->value != 0) {
        core.ResetCommandAllocator(*open->upload_allocator);
        core.ResetCommandAllocator(*open->main_allocator);
    }
    open->value = submitted + 1;
    uploaded_bytes = 0;
    return open;
}

namespace {
nri::CommandBuffer* start(DeviceImpl& impl, nri::CommandBuffer* list, bool& is_open) {
    if (is_open) return list;
    const nri::Result result = impl.core.BeginCommandBuffer(*list, impl.descriptor_pool);
    impl.check(result, "cannot start a command list");
    is_open = result == nri::Result::SUCCESS;
    return is_open ? list : nullptr;
}
}  // namespace

nri::CommandBuffer* DeviceImpl::upload_commands() {
    Submission* s = recording();
    return s ? start(*this, s->uploads, s->uploads_open) : nullptr;
}
nri::CommandBuffer* DeviceImpl::main_commands() {
    Submission* s = recording();
    return s ? start(*this, s->main, s->main_open) : nullptr;
}

Result<void> DeviceImpl::submit(std::span<const nri::FenceSubmitDesc> wait,
                                std::span<const nri::FenceSubmitDesc> signal) {
    if (device_lost) return Error{kLost};
    Submission* s = recording();
    if (!s) return Error{"no command list"};
    // Direct3D 12 only reports mistakes in commands here, and then accepts no more work. Leaving out one list would also
    // leave resources in other states than remembered. So there is no way to go on.
    nri::Result closed = nri::Result::SUCCESS;
    std::array<const nri::CommandBuffer*, 2> lists = {};
    std::uint32_t count = 0;
    const auto close = [&](nri::CommandBuffer* list, bool& is_open) {
        if (!is_open) return;
        is_open = false;
        nri::Result result = core.EndCommandBuffer(*list);
        if (std::exchange(fail_next_submission, false)) result = nri::Result::FAILURE;
        if (result != nri::Result::SUCCESS) closed = result;
        lists[count++] = list;
    };
    close(s->uploads, s->uploads_open);
    close(s->main, s->main_open);

    std::vector<nri::FenceSubmitDesc> signals(signal.begin(), signal.end());
    signals.push_back({.fence = fence, .value = s->value, .stages = nri::StageBits::ALL});
    nri::QueueSubmitDesc desc = {};
    desc.waitFences = wait.data();
    desc.waitFenceNum = static_cast<std::uint32_t>(wait.size());
    desc.commandBuffers = lists.data();
    desc.commandBufferNum = count;
    desc.signalFences = signals.data();
    desc.signalFenceNum = static_cast<std::uint32_t>(signals.size());
    const nri::Result result = closed == nri::Result::SUCCESS ? core.QueueSubmit(*queue, desc) : closed;

    for (const Buffer handle : touched_buffers) {
        if (BufferObject* b = buffers.get(handle)) {
            if (buffers_decay) b->state.current = State::Undefined;
            b->state.start = b->state.current;
        }
    }
    for (const Texture handle : touched_textures) {
        if (TextureObject* t = textures.get(handle)) t->state.start = t->state.current;
    }
    touched_buffers.clear();
    touched_textures.clear();
    open = nullptr;
    if (result != nri::Result::SUCCESS) {
        s->value = submitted;  // never signalled
        lose(closed != nri::Result::SUCCESS ? "a command list cannot be finished" : "it did not accept the work",
             result);
        return Error{kLost};
    }
    submitted = s->value;
    return {};
}

void DeviceImpl::wait_for(std::uint64_t value) {
    if (device_lost || value == 0 || completed() >= value) return;
    core.Wait(*fence, value);
}

void DeviceImpl::wait_idle() {
    if (open && !in_frame) static_cast<void>(submit());  // it reports errors itself
    wait_for(submitted);
    if (!device_lost) check(core.DeviceWaitIdle(device), "cannot wait for the graphics card");
    collect();
}

void DeviceImpl::collect() {
    const std::uint64_t done = device_lost ? ~std::uint64_t{0} : completed();
    // Freeing may add new garbage.
    std::vector<Garbage> ready;
    const auto keep = std::ranges::partition(garbage, [&](const Garbage& g) { return g.submission > done; });
    std::ranges::move(keep, std::back_inserter(ready));
    garbage.erase(keep.begin(), keep.end());
    for (Garbage& g : ready)
        g.free();
}

void DeviceImpl::free_idle_blocks() {
    const std::uint64_t done = completed();
    std::erase_if(blocks, [&](const UploadBlock& block) {
        if (block.submission > done || block.submission + kIdleSubmissions > submitted) return false;
        core.DestroyBuffer(buffers.remove(block.buffer)->native);
        return true;
    });
}

// --- Device ----------------------------------------------------------------------

Device::Device() : impl_(std::make_unique<DeviceImpl>()) {}
Device::~Device() = default;

Result<std::unique_ptr<Device>> Device::create(const DeviceConfig& config) {
    std::unique_ptr<Device> device(new Device());
    device->impl_->config = config;
    if (const Result<void> result = device->impl_->init(); !result) return Error{result.error()};
    device->impl_->commands.reset(new CommandList(*device->impl_));
    return device;
}

const Capabilities& Device::capabilities() const { return impl_->capabilities; }

bool Device::supports(Format format, TextureUsage usage) const {
    const nri::FormatSupportBits bits = impl_->core.GetFormatSupport(*impl_->device, to_nri(format));
    const auto missing = [&](TextureUsage wanted, nri::FormatSupportBits bit) {
        return has(usage, wanted) && !(bits & bit);
    };
    // Direct3D 12 reads a depth texture through a colour format, so it does not list reading for the depth format itself.
    // Every card can do it.
    const bool readable_depth =
        impl_->capabilities.backend == Backend::Direct3D12 && bits & nri::FormatSupportBits::DEPTH_STENCIL_ATTACHMENT;
    return format != Format::Unknown &&
           (readable_depth || !missing(TextureUsage::ShaderRead, nri::FormatSupportBits::TEXTURE)) &&
           !missing(TextureUsage::ShaderWrite, nri::FormatSupportBits::STORAGE_TEXTURE) &&
           !missing(TextureUsage::ColorTarget, nri::FormatSupportBits::COLOR_ATTACHMENT) &&
           !missing(TextureUsage::DepthTarget, nri::FormatSupportBits::DEPTH_STENCIL_ATTACHMENT);
}

CommandList& Device::begin_frame() {
    DeviceImpl& d = *impl_;
    if (d.in_frame) {
        log::error("GPU: begin_frame without end_frame");
        return *d.commands;
    }
    ++d.frame;
    d.wait_for(d.frame_values[d.frame % d.frame_values.size()]);
    d.collect();
    d.free_idle_blocks();
    d.in_frame = true;
    d.pipeline = {};
    d.bound_layout[0] = d.bound_layout[1] = {};
    d.main_commands();
    d.start_timing_frame();
    return *d.commands;
}

Result<void> Device::end_frame() {
    DeviceImpl& d = *impl_;
    if (!d.in_frame) return Error{"end_frame without begin_frame"};
    if (d.rendering) {
        log::error("GPU: end_frame inside of a render pass");
        d.commands->end_rendering();
        d.rendering = false;
    }
    std::vector<nri::FenceSubmitDesc> wait;
    std::vector<nri::FenceSubmitDesc> signal;
    for (SwapChainImpl* chain : d.acquired) {
        d.commands->transition(chain->current(), State::Present);
        wait.push_back({.fence = chain->acquired_semaphore(), .value = 0, .stages = nri::StageBits::ALL});
        signal.push_back({.fence = chain->release_semaphore(), .value = 0, .stages = nri::StageBits::ALL});
    }
    d.finish_timing_frame();
    for (const BindGroup group : d.transient_groups)
        d.destroy(group);
    d.transient_groups.clear();
    Result<void> result = d.submit(wait, signal);
    d.in_frame = false;
    d.frame_values[d.frame % d.frame_values.size()] = d.submitted;
    for (SwapChainImpl* chain : std::exchange(d.acquired, {})) {
        if (result) {
            chain->present();
        } else {
            chain->drop();
        }
    }
    if (result && d.device_lost) return Error{kLost};
    return result;
}

std::uint64_t Device::frame_number() const { return impl_->frame; }

bool Device::frame_finished(std::uint64_t frame) {
    DeviceImpl& d = *impl_;
    const std::uint64_t frames = d.frame_values.size();
    if (frame > d.frame || (d.in_frame && frame == d.frame)) return false;
    if (frame + frames <= d.frame) return true;  // begin_frame has waited for it
    return d.device_lost || d.completed() >= d.frame_values[frame % frames];
}

void Device::wait_idle() { impl_->wait_idle(); }
bool Device::lost() const { return impl_->device_lost; }
void Device::fail_next_submission() { impl_->fail_next_submission = true; }
bool Device::driver_validation() const { return impl_->driver_validation; }
std::vector<std::string> Device::validation_messages() const {
    const std::scoped_lock lock(impl_->message_mutex);
    return impl_->messages;
}

// --- memory for the CPU ------------------------------------------------------------

Result<DeviceImpl::Piece> DeviceImpl::upload_memory(std::uint64_t size, std::uint64_t alignment) {
    if (!in_frame && open && uploaded_bytes > kUploadsPerSubmission) {
        if (Result<void> result = submit(); !result) return Error{result.error()};
    }
    if (!recording()) return Error{"no command list"};
    alignment = std::max<std::uint64_t>(alignment, 1);
    const auto place = [&](const UploadBlock& block) { return (block.used + alignment - 1) / alignment * alignment; };

    const std::uint64_t done = completed();
    std::size_t index = blocks.size();
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        UploadBlock& block = blocks[i];
        if (block.submission != open->value) {
            if (block.submission > done) continue;
            block.used = 0;  // the GPU is done with it
        }
        if (place(block) + size <= buffers.get(block.buffer)->desc.size) {
            index = i;
            break;
        }
    }
    if (index == blocks.size()) {
        // Big blocks are for one big upload; do not keep them.
        std::erase_if(blocks, [&](const UploadBlock& block) {
            const BufferObject* object = buffers.get(block.buffer);
            if (block.submission > done || object->desc.size <= kLargestKeptBlock) return false;
            core.DestroyBuffer(buffers.remove(block.buffer)->native);
            return true;
        });
        index = blocks.size();
        const Result<Buffer> buffer =
            create_buffer({.size = std::max(kBlockSize, size),
                           .usage = BufferUsage::Vertex | BufferUsage::Index | BufferUsage::Constant |
                                    BufferUsage::ShaderRead | BufferUsage::Indirect,
                           .memory = Memory::Upload,
                           .name = "upload memory"});
        if (!buffer) return Error{buffer.error()};
        blocks.push_back({.buffer = buffer.value()});
    }
    UploadBlock& block = blocks[index];
    const std::uint64_t offset = place(block);
    block.used = offset + size;
    block.submission = open->value;
    uploaded_bytes += size;
    BufferObject* object = buffers.get(block.buffer);
    return Piece{object, block.buffer, offset, object->memory.subspan(offset, size)};
}

Result<TransientData> Device::transient(std::uint64_t size, std::uint64_t alignment) {
    DeviceImpl& d = *impl_;
    if (!d.in_frame) return Error{"transient memory only exists between begin_frame and end_frame"};
    if (alignment == 0) alignment = d.core.GetDeviceDesc(*d.device).memoryAlignment.constantBufferOffset;
    const Result<DeviceImpl::Piece> piece = d.upload_memory(size, alignment);
    if (!piece) return Error{piece.error()};
    return TransientData{piece.value().buffer, piece.value().offset, piece.value().bytes};
}

Result<BufferBinding> Device::transient_constants(std::span<const std::byte> bytes) {
    // Direct3D 12 wants views of constant buffers in steps of 256 bytes.
    const std::uint64_t size = (bytes.size() + 255) / 256 * 256;
    const Result<TransientData> memory = transient(size, 256);
    if (!memory) return Error{memory.error()};
    std::ranges::copy(bytes, memory.value().bytes.begin());
    return BufferBinding{memory.value().buffer, memory.value().offset, size, 0};
}

// --- timing ------------------------------------------------------------------------

namespace {
constexpr std::uint32_t kQueries = 512;  // two per label
constexpr std::size_t kNoQuery = ~std::size_t{0};
}  // namespace

bool Device::set_timing(bool on) {
    DeviceImpl& d = *impl_;
    if (on && !d.capabilities.timestamps) return false;
    if (on && d.timing_frames.empty()) {
        for (int i = 0; i < d.config.frames_in_flight; ++i) {
            TimingFrame frame;
            const nri::QueryPoolDesc desc = {.queryType = nri::QueryType::TIMESTAMP, .capacity = kQueries};
            const nri::Result result = d.core.CreateQueryPool(*d.device, desc, frame.queries);
            d.check(result, "cannot create timers");
            const Result<Buffer> results = d.create_buffer(
                {.size = kQueries * sizeof(std::uint64_t), .memory = Memory::Readback, .name = "timers"});
            if (result != nri::Result::SUCCESS || !results) {
                d.core.DestroyQueryPool(frame.queries);
                for (const TimingFrame& t : d.timing_frames) {
                    d.core.DestroyQueryPool(t.queries);
                    destroy(t.results);
                }
                d.timing_frames.clear();
                return false;
            }
            frame.results = results.value();
            d.timing_frames.push_back(std::move(frame));
        }
    }
    d.timing_wanted = on;
    return true;
}

const FrameTimings& Device::timings() const { return impl_->timings; }

TimingFrame* DeviceImpl::timing() {
    if (!in_frame || timing_frames.empty()) return nullptr;
    TimingFrame& t = timing_frames[frame % timing_frames.size()];
    return t.active ? &t : nullptr;
}

// begin_frame has waited for the frame that used the same slot before, so its results are there.
void DeviceImpl::start_timing_frame() {
    if (timing_frames.empty()) return;
    TimingFrame& t = timing_frames[frame % timing_frames.size()];
    if (t.active && t.frame != 0 && !device_lost) {
        const double period = 1000.0 / static_cast<double>(core.GetDeviceDesc(*device).other.timestampFrequencyHz);
        const std::span<const std::byte> memory = buffers.get(t.results)->memory;
        const auto at = [&](std::uint32_t query) {
            std::uint64_t value = 0;
            std::memcpy(&value, memory.data() + query * sizeof(value), sizeof(value));
            return value;
        };
        timings.frame = t.frame;
        timings.labels.clear();
        for (TimingFrame::Label& label : t.labels) {
            const std::uint64_t begin = at(label.begin);
            const std::uint64_t end = at(label.end);
            label.timing.gpu_ms = end > begin ? static_cast<double>(end - begin) * period : 0.0;
            timings.labels.push_back(std::move(label.timing));
        }
    }
    t.labels.clear();
    t.open.clear();
    t.used = 0;
    t.frame = 0;
    t.active = timing_wanted;
    nri::CommandBuffer* list = main_commands();
    if (!t.active || !list) return;
    t.frame = frame;
    core.CmdResetQueries(*list, *t.queries, 0, kQueries);
    begin_timing(t, "frame");
}

void DeviceImpl::finish_timing_frame() {
    TimingFrame* t = timing();
    nri::CommandBuffer* list = main_commands();
    if (!t || !list) return;
    if (t->open.size() > 1) log::error("GPU: end_frame before end_label");
    while (!t->open.empty())
        end_timing(*t);
    core.CmdCopyQueries(*list, *t->queries, 0, t->used, *buffers.get(t->results)->native, 0);
}

void DeviceImpl::begin_timing(TimingFrame& t, const char* name) {
    // Every open label needs one more query for its end.
    if (t.used + t.open.size() + 2 > kQueries) {
        t.open.push_back(kNoQuery);
        return;
    }
    TimingFrame::Label label;
    label.timing.name = name;
    label.timing.depth = static_cast<int>(t.open.size());
    label.begin = t.used++;
    label.cpu = std::chrono::steady_clock::now();
    core.CmdEndQuery(*main_commands(), *t.queries, label.begin);
    t.open.push_back(t.labels.size());
    t.labels.push_back(std::move(label));
}

void DeviceImpl::end_timing(TimingFrame& t) {
    const std::size_t index = t.open.back();
    t.open.pop_back();
    if (index == kNoQuery) return;
    TimingFrame::Label& label = t.labels[index];
    label.end = t.used++;
    label.timing.cpu_ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - label.cpu).count();
    core.CmdEndQuery(*main_commands(), *t.queries, label.end);
}

}  // namespace maze::gpu

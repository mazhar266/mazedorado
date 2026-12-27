// Showing pictures in an SDL window.
#include <algorithm>
#include <format>

#include <SDL3/SDL.h>
#ifdef __APPLE__
#include <SDL3/SDL_metal.h>
#endif

#include "device_impl.hpp"
#include "maze/core/log.hpp"
#include "maze/platform/window.hpp"

namespace maze::gpu {
namespace {

// Empty for video drivers without a real window, such as "dummy".
nri::Window native_window(SDL_Window* window, [[maybe_unused]] void*& metal_view) {
    nri::Window native = {};
#if defined(_WIN32)
    native.windows.hwnd =
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#elif defined(__APPLE__)
    if (!metal_view) metal_view = SDL_Metal_CreateView(window);
    if (metal_view) native.metal.caMetalLayer = SDL_Metal_GetLayer(metal_view);
#else
    const SDL_PropertiesID properties = SDL_GetWindowProperties(window);
    native.x11.dpy = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
    native.x11.window =
        static_cast<std::uint64_t>(SDL_GetNumberProperty(properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
    native.wayland.display = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr);
    native.wayland.surface = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr);
#endif
    return native;
}

bool is_empty(const nri::Window& w) {
    return !w.windows.hwnd && !w.x11.window && !w.wayland.surface && !w.metal.caMetalLayer;
}

}  // namespace

Result<std::unique_ptr<SwapChain>> Device::create_swap_chain(Window& window, const SwapChainConfig& config) {
    if (!impl_->has_swap_chain) return Error{"this graphics device cannot draw in a window"};
    auto chain = std::make_unique<SwapChainImpl>(*impl_, window, config);
    if (const Result<void> result = chain->create(); !result) return Error{result.error()};
    return std::unique_ptr<SwapChain>(std::move(chain));
}

Result<void> SwapChainImpl::create() {
    if (is_empty(native_window(window_.native(), metal_view_))) {
        return Error{std::format("3D graphics cannot draw in a window of the video driver '{}'",
                                 SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "none")};
    }
    if (build() == Status::Failed) return Error{"cannot prepare the window for 3D graphics"};
    return {};
}

SwapChainImpl::~SwapChainImpl() {
    if (device_.in_frame) log::error("GPU: a swap chain ends between begin_frame and end_frame");
    std::erase(device_.acquired, this);
    clear();
#ifdef __APPLE__
    if (metal_view_) SDL_Metal_DestroyView(metal_view_);
#endif
}

void SwapChainImpl::clear() {
    if (!native_ && acquire_semaphores_.empty()) return;
    // The window system may still read the last pictures; waiting for the queue covers that.
    device_.check(device_.core.DeviceWaitIdle(device_.device), "cannot wait for the graphics card");
    for (Image& image : images_) {
        if (const std::unique_ptr<TextureObject> object = device_.textures.remove(image.texture))
            device_.release(*object);
        device_.core.DestroyFence(image.release);
    }
    images_.clear();
    for (nri::Fence* semaphore : acquire_semaphores_)
        device_.core.DestroyFence(semaphore);
    acquire_semaphores_.clear();
    device_.swap_chain.DestroySwapChain(native_);
    native_ = nullptr;
    acquired_ = false;
}

SwapChainImpl::Status SwapChainImpl::build() {
    clear();
    outdated_ = true;
    SDL_GetWindowSizeInPixels(window_.native(), &wanted_width_, &wanted_height_);
    if (wanted_width_ <= 0 || wanted_height_ <= 0) return Status::Hidden;

    nri::SwapChainDesc desc = {};
    desc.window = native_window(window_.native(), metal_view_);
    desc.queue = device_.queue;
    desc.width = static_cast<nri::Dim_t>(wanted_width_);
    desc.height = static_cast<nri::Dim_t>(wanted_height_);
    desc.textureNum = static_cast<std::uint8_t>(device_.config.frames_in_flight + 1);
    desc.format = nri::SwapChainFormat::BT709_G22_8BIT;
    desc.flags = config_.vsync ? nri::SwapChainBits::VSYNC : nri::SwapChainBits::ALLOW_TEARING;
    desc.queuedFrameNum = static_cast<std::uint8_t>(device_.config.frames_in_flight);
    const nri::Result result = device_.swap_chain.CreateSwapChain(*device_.device, desc, native_);
    if (result != nri::Result::SUCCESS) {
        native_ = nullptr;
        if (result == nri::Result::NOT_READY || result == nri::Result::OUT_OF_DATE) return Status::Hidden;
        device_.check(result, "cannot create a swap chain");
        return Status::Failed;
    }

    std::uint32_t count = 0;
    nri::Texture* const* textures = device_.swap_chain.GetSwapChainTextures(*native_, count);
    nri::FenceDesc semaphore = {};
    semaphore.initialValue = nri::SWAPCHAIN_SEMAPHORE;
    bool ok = count > 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        const nri::TextureDesc& native = device_.core.GetTextureDesc(*textures[i]);
        format_ = native.format == nri::Format::BGRA8_UNORM || native.format == nri::Format::BGRA8_SRGB
                      ? Format::BGRA8Unorm
                      : Format::RGBA8Unorm;
        width_ = native.width;
        height_ = native.height;
        TextureObject object;
        object.desc = {.format = format_,
                       .width = width_,
                       .height = height_,
                       .usage = TextureUsage::ColorTarget,
                       .name = "window"};
        object.native = textures[i];
        object.from_swap_chain = true;
        Image& image = images_.emplace_back();
        image.texture = device_.textures.add(std::move(object));
        ok &= device_.core.CreateFence(*device_.device, semaphore, image.release) == nri::Result::SUCCESS;
        nri::Fence*& acquire = acquire_semaphores_.emplace_back(nullptr);
        ok &= device_.core.CreateFence(*device_.device, semaphore, acquire) == nri::Result::SUCCESS;
    }
    if (!ok) return Status::Failed;
    outdated_ = false;
    return Status::Ready;
}

Texture SwapChainImpl::acquire() {
    if (!device_.in_frame) {
        log::error("GPU: acquire needs begin_frame first");
        return {};
    }
    if (acquired_) return current();
    showing_ = false;
    if (device_.device_lost || (SDL_GetWindowFlags(window_.native()) & SDL_WINDOW_MINIMIZED) != 0) return {};
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(window_.native(), &width, &height);
    if (width != wanted_width_ || height != wanted_height_) outdated_ = true;
    // The second try is for a window that changed since the last picture.
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (outdated_ && build() != Status::Ready) return {};
        semaphore_ = (semaphore_ + 1) % static_cast<std::uint32_t>(acquire_semaphores_.size());
        const nri::Result result =
            device_.swap_chain.AcquireNextTexture(*native_, *acquire_semaphores_[semaphore_], image_);
        if (result == nri::Result::SUCCESS) {
            TextureObject* object = device_.textures.get(current());
            object->state = {};  // contents are not kept
            acquired_ = true;
            showing_ = true;
            device_.acquired.push_back(this);
            return current();
        }
        outdated_ = true;
        if (result != nri::Result::OUT_OF_DATE && result != nri::Result::NOT_READY) {
            device_.check(result, "cannot get the next picture of the window");
            return {};
        }
    }
    return {};
}

void SwapChainImpl::present() {
    acquired_ = false;
    const nri::Result result = device_.swap_chain.QueuePresent(*native_, *release_semaphore(), 0);
    if (result == nri::Result::SUCCESS) return;
    outdated_ = true;
    if (result != nri::Result::OUT_OF_DATE) device_.check(result, "cannot show the picture");
}

bool SwapChainImpl::showing() const {
    return showing_ && (SDL_GetWindowFlags(window_.native()) & SDL_WINDOW_OCCLUDED) == 0;
}

void SwapChainImpl::set_vsync(bool vsync) {
    if (config_.vsync == vsync) return;
    config_.vsync = vsync;
    outdated_ = true;
}

}  // namespace maze::gpu

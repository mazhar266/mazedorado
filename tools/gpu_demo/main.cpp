// A small program to check a machine: does engine/gpu draw, and what can the graphics card do?
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include "maze/core/log.hpp"
#include "maze/gpu/device.hpp"
#include "maze/platform/console.hpp"
#include "maze/platform/input.hpp"
#include "maze/platform/window.hpp"
#include "overlay.hpp"
#include "scene.hpp"

namespace {

using namespace maze;
using namespace maze::gpu;

constexpr const char* kUsage = R"(maze_gpu_demo: shows a 3D picture with text and a panel on top.
  --headless            draw without a window
  --frames <n>          stop after n frames (with --headless the default is 60)
  --screenshot <file>   save the last picture as PNG; with --headless
  --size <w>x<h>        size of the picture (default 1280x720)
  --backend <name>      vulkan or d3d12 (default: the best one for this system)
  --adapter <text>      use the graphics card with this text in its name
  --validation          check every call; mistakes make the program fail
  --no-vsync            do not wait for the screen
)";

struct Options {
    bool headless = false;
    int frames = 0;
    std::string screenshot;
    int width = 1280;
    int height = 720;
    bool vsync = true;
    DeviceConfig device;
};

std::optional<Options> parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string_view name = argv[i];
        const char* value = i + 1 < argc ? argv[i + 1] : nullptr;
        if (name == "--headless") {
            o.headless = true;
        } else if (name == "--validation") {
            o.device.validation = true;
        } else if (name == "--no-vsync") {
            o.vsync = false;
        } else if (!value) {
            return {};
        } else {
            ++i;
            if (name == "--frames") {
                o.frames = std::atoi(value);
            } else if (name == "--screenshot") {
                o.screenshot = value;
            } else if (name == "--adapter") {
                o.device.adapter = value;
            } else if (name == "--size") {
                if (std::sscanf(value, "%dx%d", &o.width, &o.height) != 2 || o.width < 1 || o.height < 1) return {};
            } else if (name == "--backend" && std::string_view(value) == "vulkan") {
                o.device.backend = Backend::Vulkan;
            } else if (name == "--backend" && std::string_view(value) == "d3d12") {
                o.device.backend = Backend::Direct3D12;
            } else {
                return {};
            }
        }
    }
    if (o.headless && o.frames <= 0) o.frames = 60;
    if (!o.headless && !o.screenshot.empty()) return {};
    return o;
}

Result<void> save_png(const Pixels& pixels, const std::string& file) {
    SDL_Surface* surface = SDL_CreateSurfaceFrom(pixels.width, pixels.height, SDL_PIXELFORMAT_RGBA32,
                                                 const_cast<std::byte*>(pixels.data.data()), pixels.width * 4);
    const bool ok = surface && IMG_SavePNG(surface, file.c_str());
    SDL_DestroySurface(surface);
    if (!ok) return Error{std::string("cannot save the picture: ") + SDL_GetError()};
    return {};
}

void show_panel(const Capabilities& c, const FrameTimings& timings) {
    ImGui::SetNextWindowPos({20, 60}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({360, 420}, ImGuiCond_FirstUseEver);
    ImGui::Begin("Graphics card");
    ImGui::TextWrapped("%s", c.adapter.c_str());
    ImGui::Text("%s, shader model %d.%d", to_string(c.backend), c.shader_model / 10, c.shader_model % 10);
    ImGui::Separator();
    const auto feature = [](const char* name, bool on) {
        ImGui::BeginDisabled(!on);
        ImGui::Checkbox(name, &on);
        ImGui::EndDisabled();
    };
    feature("Mesh shaders", c.mesh_shaders);
    feature("Ray tracing", c.ray_tracing);
    feature("Ray queries", c.ray_query);
    feature("Bindless textures", c.bindless);
    feature("Indirect draws with count", c.draw_indirect_count);
    feature("BC compression", c.texture_compression_bc);
    ImGui::Separator();
    if (timings.labels.empty()) ImGui::TextUnformatted("No timings");
    for (const Timing& t : timings.labels) {
        ImGui::Text("%*s%-10s GPU %6.2f ms, CPU %5.2f ms", t.depth * 2, "", t.name.c_str(), t.gpu_ms, t.cpu_ms);
    }
    ImGui::End();
}

Result<void> run(const Options& options) {
    std::unique_ptr<Window> window;
    if (!options.headless) {
        Result<std::unique_ptr<Window>> created =
            Window::create({.title = "Mazedorado GPU demo", .width = options.width, .height = options.height});
        if (!created) return Error{created.error()};
        window = std::move(created).value();
    }
    Result<std::unique_ptr<Device>> created = Device::create(options.device);
    if (!created) return Error{created.error()};
    Device& device = *created.value();
    const Capabilities& caps = device.capabilities();
    log::info("mesh shaders {}, ray tracing {}, ray queries {}, bindless {}, indirect count {}, shader model {}",
              caps.mesh_shaders, caps.ray_tracing, caps.ray_query, caps.bindless, caps.draw_indirect_count,
              caps.shader_model);

    std::unique_ptr<SwapChain> screen;
    Texture picture;
    if (window) {
        Result<std::unique_ptr<SwapChain>> chain = device.create_swap_chain(*window, {.vsync = options.vsync});
        if (!chain) return Error{chain.error()};
        screen = std::move(chain).value();
    } else {
        const Result<Texture> texture =
            device.create_texture({.width = options.width,
                                   .height = options.height,
                                   .usage = TextureUsage::ColorTarget | TextureUsage::ShaderRead,
                                   .name = "picture"});
        if (!texture) return Error{texture.error()};
        picture = texture.value();
    }
    // The scene writes linear colours, which the sRGB view converts. The overlay works on the stored values.
    const Format flat = screen ? screen->format() : Format::RGBA8Unorm;
    const Format converting = screen ? screen->srgb_format() : Format::RGBA8Srgb;
    Result<std::unique_ptr<demo::Scene>> scene = demo::Scene::create(device, converting, Format::Depth32Float);
    if (!scene) return Error{scene.error()};
    Result<std::unique_ptr<demo::Overlay>> overlay = demo::Overlay::create(device, flat);
    if (!overlay) return Error{overlay.error()};
    if (Result<void> r = overlay.value()->set_text("Mazedorado 3: text through engine/gpu"); !r) return r;
    device.set_timing(true);

    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;
    if (window) ImGui_ImplSDL3_InitForOther(window->native());

    Texture depth;
    Input input;
    const auto start = std::chrono::steady_clock::now();
    Result<void> result;
    for (int frame = 0; options.frames <= 0 || frame < options.frames; ++frame) {
        // The same picture on every run without a window.
        float seconds = static_cast<float>(frame) / 60.0f;
        if (window) {
            if (!window->poll_events(input, [](const SDL_Event& e) { return ImGui_ImplSDL3_ProcessEvent(&e); })) break;
            ImGui_ImplSDL3_NewFrame();
            seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
        } else {
            ImGui::GetIO().DisplaySize = {static_cast<float>(options.width), static_cast<float>(options.height)};
            ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
        }
        ImGui::NewFrame();
        show_panel(caps, device.timings());
        ImGui::Render();
        ImDrawData& panels = *ImGui::GetDrawData();

        CommandList& commands = device.begin_frame();
        const Texture target = screen ? screen->acquire() : picture;
        overlay.value()->update_textures(panels);
        if (target) {
            const int width = device.describe(target)->width;
            const int height = device.describe(target)->height;
            const TextureDesc* old = device.describe(depth);
            if (!old || old->width != width || old->height != height) {
                if (old) device.destroy(depth);
                const Result<Texture> texture = device.create_texture({.format = Format::Depth32Float,
                                                                       .width = width,
                                                                       .height = height,
                                                                       .usage = TextureUsage::DepthTarget,
                                                                       .name = "depth"});
                if (!texture) return Error{texture.error()};
                depth = texture.value();
            }
            const Vec2 size{static_cast<float>(width), static_cast<float>(height)};
            commands.begin_label("scene");
            commands.transition(target, State::ColorTarget);
            commands.transition(depth, State::DepthWrite);
            commands.begin_rendering(
                {.colors = {{.view = {.texture = target, .format = converting}, .clear = {0.02f, 0.03f, 0.06f, 1.0f}}},
                 .depth = {.view = {depth}, .store = Store::Discard}});
            scene.value()->draw(commands, size.x / size.y, seconds);
            commands.end_rendering();
            commands.end_label();

            commands.begin_label("overlay");
            commands.transition(target, State::ColorTarget);
            commands.begin_rendering({.colors = {{.view = {target}, .load = Load::Keep}}});
            overlay.value()->draw_text(commands, {20, 20}, 24, size);
            overlay.value()->draw(commands, panels);
            commands.end_rendering();
            commands.end_label();
        } else {
            SDL_Delay(20);  // minimised
        }
        result = device.end_frame();
        if (!result) break;
    }

    if (result && !options.screenshot.empty()) {
        const Result<Pixels> pixels = device.read_texture(picture);
        result = pixels ? save_png(pixels.value(), options.screenshot) : Result<void>(Error{pixels.error()});
    }
    for (const Timing& t : device.timings().labels) {
        log::info("{:{}}{}: GPU {:.2f} ms, CPU {:.2f} ms", "", t.depth * 2, t.name, t.gpu_ms, t.cpu_ms);
    }
    if (window) ImGui_ImplSDL3_Shutdown();
    for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
        texture->SetTexID(ImTextureID_Invalid);
        texture->SetStatus(ImTextureStatus_Destroyed);
    }
    ImGui::DestroyContext();
    device.wait_idle();
    const std::size_t mistakes = device.validation_messages().size();
    if (result && options.device.validation && mistakes > 0) {
        return Error{std::format("{} messages from the validation", mistakes)};
    }
    return result;
}

}  // namespace

int main(int argc, char** argv) {
    const Utf8Console console;
    const std::optional<Options> options = parse(argc, argv);
    if (!options) {
        std::fputs(kUsage, stderr);
        return 2;
    }
    if (const Result<void> result = run(*options); !result) {
        log::error("{}", result.error());
        return 1;
    }
    return 0;
}

#include "ui/imgui_layer.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <cstring>

#include "maze/core/log.hpp"
#include "maze/core/path.hpp"
#include "maze/platform/files.hpp"
#include "maze/platform/window.hpp"
#include "maze/render2d/renderer.hpp"
#include "three/imgui_gpu.hpp"
#include "ui/fonts/font_files.hpp"
#include "ui/fonts/noto_fonts.hpp"

namespace maze::editor {

namespace {

ImVec4 rgb(int hex, float alpha = 1.0f) {
    return {static_cast<float>((hex >> 16) & 255) / 255.0f, static_cast<float>((hex >> 8) & 255) / 255.0f,
            static_cast<float>(hex & 255) / 255.0f, alpha};
}

void apply_theme(float scale) {
    ImGuiStyle style;
    ImGui::StyleColorsDark(&style);
    style.WindowRounding = 0.0f;
    style.FrameRounding = 3.0f;
    style.PopupRounding = 4.0f;
    style.GrabRounding = 3.0f;
    style.TabRounding = 3.0f;
    style.WindowPadding = {8.0f, 8.0f};
    style.FramePadding = {7.0f, 4.0f};
    style.ItemSpacing = {7.0f, 5.0f};
    style.WindowBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.DockingSeparatorSize = 3.0f;
    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = rgb(0xdfe3ea);
    c[ImGuiCol_TextDisabled] = rgb(0x8a93a3);
    c[ImGuiCol_WindowBg] = rgb(0x1f232b);
    c[ImGuiCol_PopupBg] = rgb(0x262b35);
    c[ImGuiCol_Border] = rgb(0x39404d);
    c[ImGuiCol_FrameBg] = rgb(0x2d333f);
    c[ImGuiCol_FrameBgHovered] = rgb(0x384050);
    c[ImGuiCol_FrameBgActive] = rgb(0x424c5f);
    c[ImGuiCol_MenuBarBg] = rgb(0x181b21);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = c[ImGuiCol_TitleBgCollapsed] = rgb(0x181b21);
    c[ImGuiCol_Button] = rgb(0x353d4c);
    c[ImGuiCol_ButtonHovered] = rgb(0x44506a);
    c[ImGuiCol_ButtonActive] = rgb(0x3d74c4);
    c[ImGuiCol_Header] = rgb(0x31507f);
    c[ImGuiCol_HeaderHovered] = rgb(0x3a4456);
    c[ImGuiCol_HeaderActive] = rgb(0x3d74c4);
    c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = rgb(0x6aa5f5);
    c[ImGuiCol_Separator] = rgb(0x39404d);
    c[ImGuiCol_Tab] = c[ImGuiCol_TabDimmed] = rgb(0x181b21);
    c[ImGuiCol_TabSelected] = c[ImGuiCol_TabDimmedSelected] = rgb(0x2d333f);
    c[ImGuiCol_TabHovered] = rgb(0x44506a);
    c[ImGuiCol_TabSelectedOverline] = rgb(0x6aa5f5);
    c[ImGuiCol_DockingEmptyBg] = rgb(0x14161b);
    c[ImGuiCol_TableHeaderBg] = rgb(0x262b35);
    c[ImGuiCol_TableBorderStrong] = c[ImGuiCol_TableBorderLight] = rgb(0x2d333f);
    c[ImGuiCol_TableRowBgAlt] = rgb(0xffffff, 0.02f);
    c[ImGuiCol_ModalWindowDimBg] = rgb(0x000000, 0.5f);
    style.FontSizeBase = 15.0f;
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;
    ImGui::GetStyle() = style;
}

// Every font is asked in this order for a letter, and only the letters in use are drawn into the texture.
void add_fonts(ImFontAtlas& atlas, const std::vector<std::filesystem::path>& files) {
    atlas.AddFontDefaultVector();
    ImFontConfig config;
    config.MergeMode = true;
    for (const CompressedFont& font : noto_fonts()) {
        config.ExtraSizeScale = font.line_height;
        atlas.AddFontFromMemoryCompressedTTF(font.data, font.size, 0.0f, &config);
    }
    std::vector<std::filesystem::path> all = files;
    for (std::filesystem::path& file : system_fonts())
        all.push_back(std::move(file));
    for (const std::filesystem::path& file : all) {
        const Result<Bytes> data = read_bytes(file);
        if (!data || !usable_font(data.value())) {
            log::warn("the font {} cannot be used in the panels", path_to_utf8(file));
            continue;
        }
        config.ExtraSizeScale = font_line_height(data.value());
        void* copy = ImGui::MemAlloc(data.value().size());  // the atlas frees it
        std::memcpy(copy, data.value().data(), data.value().size());
        atlas.AddFontFromMemoryTTF(copy, static_cast<int>(data.value().size()), 0.0f, &config);
    }
}

}  // namespace

std::string shortcut_label(std::string text) {
    if (!ImGui::GetIO().ConfigMacOSXBehaviors) return text;
    for (std::size_t at = 0; (at = text.find("Ctrl", at)) != std::string::npos; at += 3)
        text.replace(at, 4, "Cmd");
    return text;
}

ImGuiLayer::ImGuiLayer(Window& window, Renderer2D& renderer, const std::filesystem::path& layout_file,
                       const std::vector<std::filesystem::path>& fonts, bool with_gpu)
    : window_(&window), renderer_(&renderer), layout_file_(path_to_utf8(layout_file)) {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.IniFilename = layout_file_.empty() ? nullptr : layout_file_.c_str();
    add_fonts(*io.Fonts, fonts);
    if (with_gpu) {
        ImGui_ImplSDL3_InitForOther(window.native());
        ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual);
        Result<std::unique_ptr<ImGuiGpu>> gpu = ImGuiGpu::create(renderer);
        if (gpu)
            gpu_ = std::move(gpu).value();
        else
            log::error("the panels cannot be drawn: {}", gpu.error());
        return;
    }
    ImGui_ImplSDL3_InitForSDLRenderer(window.native(), static_cast<SDL_Renderer*>(renderer.native()));
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual);  // gamepads belong to the game
    ImGui_ImplSDLRenderer3_Init(static_cast<SDL_Renderer*>(renderer.native()));
}

ImGuiLayer::~ImGuiLayer() {
    if (ImGui::GetIO().BackendRendererUserData) ImGui_ImplSDLRenderer3_Shutdown();
    gpu_.reset();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

void ImGuiLayer::handle_event(const SDL_Event& event) { ImGui_ImplSDL3_ProcessEvent(&event); }

void ImGuiLayer::begin_frame(const std::function<void()>& input) {
    // Content scale of the display, without the part that high resolution windows already have in their pixels.
    const float density = SDL_GetWindowPixelDensity(window_->native());
    const float display = SDL_GetWindowDisplayScale(window_->native());
    const float scale = density > 0.0f && display > 0.0f ? display / density : 1.0f;
    if (scale != scale_) {
        scale_ = scale;
        apply_theme(scale);
    }
    if (ImGui::GetIO().BackendRendererUserData) ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    if (input) input();
    ImGui::NewFrame();
}

void ImGuiLayer::end_frame() { ImGui::Render(); }

void ImGuiLayer::render() {
    ImDrawData* data = ImGui::GetDrawData();
    if (!data) return;
    if (!ImGui::GetIO().BackendRendererUserData) {
        renderer_->begin_overlay();
        if (gpu_) gpu_->render(*data);
        return;
    }
    renderer_->begin_overlay();
    renderer_->flush();
    ImGui_ImplSDLRenderer3_RenderDrawData(data, static_cast<SDL_Renderer*>(renderer_->native()));
}

}  // namespace maze::editor

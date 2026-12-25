// The asset browser: the entries of the manifest.
#include <SDL3/SDL_misc.h>
#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <map>

#include "maze/assets/asset_manager.hpp"
#include "ui/editor_ui.hpp"

namespace maze::editor {

void EditorUi::draw_thumbnail(const AssetInfo& info, float size) {
    if (info.type == "texture") {
        AssetHandle<Texture>& texture = thumbnails_[info.id.index()];
        if (texture.id().empty()) texture = session_->engine().assets().load<Texture>(info.id);
        if (texture && texture->width() > 0 && texture->height() > 0) {
            used_textures_.push_back(texture.share());  // a reload must not free it before it is drawn
            const float w = static_cast<float>(texture->width()), h = static_cast<float>(texture->height());
            const float scale = size / std::max(w, h);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float x = at.x + (size - w * scale) / 2.0f, y = at.y + (size - h * scale) / 2.0f;
            ImGui::GetWindowDrawList()->AddImage(reinterpret_cast<ImTextureID>(texture->native()), {x, y},
                                                 {x + w * scale, y + h * scale});
            ImGui::Dummy({size, size});
            return;
        }
    }
    // A coloured square with the first letter of the type.
    static const std::map<std::string, ImU32> colors = {
        {"scene", IM_COL32(90, 130, 210, 255)},   {"prefab", IM_COL32(80, 160, 200, 255)},
        {"script", IM_COL32(110, 110, 200, 255)}, {"sound", IM_COL32(190, 120, 70, 255)},
        {"font", IM_COL32(150, 150, 150, 255)},   {"animation", IM_COL32(170, 90, 160, 255)},
        {"tilemap", IM_COL32(90, 160, 90, 255)},  {"texture", IM_COL32(120, 120, 120, 255)}};
    const auto color = colors.find(info.type);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImDrawList* list = ImGui::GetWindowDrawList();
    list->AddRectFilled(at, {at.x + size, at.y + size},
                        color == colors.end() ? IM_COL32(120, 120, 120, 255) : color->second, 3.0f);
    const char letter[2] = {static_cast<char>(info.type.empty() ? '?' : info.type[0] - 32), 0};
    const ImVec2 extent = ImGui::CalcTextSize(letter);
    list->AddText({at.x + (size - extent.x) / 2.0f, at.y + (size - extent.y) / 2.0f}, IM_COL32_WHITE, letter);
    ImGui::Dummy({size, size});
}

void EditorUi::open_asset(const AssetInfo& info) {
    if (session_->playing()) return;
    if (info.type == "scene") {
        action([this, id = info.id]() -> Result<void> {
            if_saved([this, id] {
                if (check(session_->open_scene(id))) frame_scene_ = true;
            });
            return {};
        });
    } else if (info.type == "script" || info.type == "animation" || info.type == "tilemap") {
        const std::filesystem::path file = session_->engine().assets().root() / path_from_utf8(info.path);
        std::error_code error;
        const std::string url = file_url(std::filesystem::absolute(file, error));
        if (!SDL_OpenURL(url.c_str())) notify("No program could open " + info.path, true);
    } else {
        action([this, id = info.id]() -> Result<void> {
            if (Result<EntityKey> placed = session_->place_asset(id, placing_position()); !placed)
                return Error{placed.error()};
            return {};
        });
    }
}

// Fonts that are asked for the letters this font does not have, in the order in which they were chosen.
void EditorUi::draw_font_fallbacks(const AssetInfo& info, bool editing) {
    if (!ImGui::BeginMenu("Fallback fonts", editing)) return;
    const AssetManager& assets = session_->engine().assets();
    std::vector<AssetId> chosen = font_fallbacks(info);
    const std::vector<AssetInfo> fonts = assets.entries("font");
    if (fonts.size() < 2) ImGui::TextDisabled("Import another font first");
    for (const AssetInfo& font : fonts) {
        if (font.id == info.id) continue;
        const auto at = std::find(chosen.begin(), chosen.end(), font.id);
        const bool is_chosen = at != chosen.end();
        const std::string place = is_chosen ? std::to_string(at - chosen.begin() + 1) : "";
        const bool circle = uses_font(assets, font.id, info.id);
        if (!ImGui::MenuItem(font.id.str().c_str(), place.c_str(), is_chosen, is_chosen || !circle)) continue;
        if (is_chosen)
            chosen.erase(at);
        else
            chosen.push_back(font.id);
        Json value = chosen.empty() ? Json() : Json::array();
        for (const AssetId& id : chosen)
            value.push_back(id.str());
        action([this, id = info.id, value] { return session_->set_asset_option(id, "fallbacks", value); });
        break;
    }
    ImGui::EndMenu();
}

void EditorUi::draw_asset_panel() {
    if (!ImGui::Begin("Assets")) {
        ImGui::End();
        return;
    }
    AssetManager& assets = session_->engine().assets();
    const bool editing = !session_->playing();
    ImGui::BeginDisabled(!editing);
    if (ImGui::Button("Import...")) open_dialog(Dialog::Import);
    ImGui::SetItemTooltip("Copy files into the project. You can also drop files onto the window.");
    ImGui::SameLine();
    if (ImGui::Button("New script...")) open_dialog(Dialog::NewScript);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
    if (ImGui::BeginCombo("##type", asset_type_.empty() ? "All types" : asset_type_.c_str())) {
        if (ImGui::Selectable("All types", asset_type_.empty())) asset_type_.clear();
        for (const char* type : {"animation", "font", "prefab", "scene", "script", "sound", "texture", "tilemap"})
            if (ImGui::Selectable(type, asset_type_ == type)) asset_type_ = type;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##search", "Search", &asset_search_);

    constexpr ImGuiTableFlags kFlags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable;
    if (ImGui::BeginTable("##assets", 4, kFlags)) {
        const float icon = ImGui::GetTextLineHeight() * 1.5f;
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, icon);
        ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthStretch, 0.45f);
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 0.15f);
        ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch, 0.4f);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (const AssetInfo& info : assets.entries(asset_type_)) {
            const std::string& id = info.id.str();
            if (id.find(asset_search_) == std::string::npos) continue;
            ImGui::PushID(id.c_str());
            ImGui::TableNextRow(ImGuiTableRowFlags_None, icon + 4.0f);
            if (scroll_asset_ == info.id) {
                ImGui::SetScrollHereY();
                scroll_asset_ = {};
            }
            ImGui::TableNextColumn();
            if (ImGui::IsRectVisible({icon, icon}))
                draw_thumbnail(info, icon);
            else
                ImGui::Dummy({icon, icon});
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (ImGui::Selectable(id.c_str(), selected_asset_ == info.id,
                                  ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
                selected_asset_ = info.id;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) open_asset(info);
            }
            if (editing && ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload(kAssetPayload, id.data(), id.size());
                draw_thumbnail(info, ImGui::GetTextLineHeight() * 3.0f);
                ImGui::TextUnformatted(id.c_str());
                ImGui::EndDragDropSource();
            } else if (info.type == "texture" && ImGui::BeginItemTooltip()) {
                draw_thumbnail(info, ImGui::GetFontSize() * 10.0f);
                if (const AssetHandle<Texture> texture = assets.load<Texture>(info.id))
                    ImGui::Text("%d x %d", texture->width(), texture->height());
                ImGui::EndTooltip();
            }
            if (ImGui::BeginPopupContextItem("##menu")) {
                selected_asset_ = info.id;
                const bool opens =
                    info.type == "scene" || info.type == "script" || info.type == "animation" || info.type == "tilemap";
                if (opens && ImGui::MenuItem("Open", nullptr, false, editing)) open_asset(info);
                if (info.type != "scene" && info.type != "animation" &&
                    ImGui::MenuItem("Place in the scene", nullptr, false, editing))
                    action([this, asset = info.id]() -> Result<void> {
                        if (Result<EntityKey> r = session_->place_asset(asset, placing_position()); !r)
                            return Error{r.error()};
                        return {};
                    });
                if (info.type == "scene" &&
                    ImGui::MenuItem("Make it the start scene", nullptr,
                                    session_->engine().project().start_scene == info.id, editing)) {
                    Project& project = session_->engine().project();
                    project.start_scene = info.id;
                    action([this] { return session_->save_project(session_->engine().project()); });
                }
                if (info.type == "font") draw_font_fallbacks(info, editing);
                if (ImGui::MenuItem("Copy ID")) ImGui::SetClipboardText(id.c_str());
                ImGui::Separator();
                if (ImGui::MenuItem("Remove from project...", nullptr, false, editing)) {
                    dialog_asset_ = info.id;
                    open_dialog(Dialog::RemoveAsset);
                }
                ImGui::EndPopup();
            }
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", info.type.c_str());
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", info.path.c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

}  // namespace maze::editor

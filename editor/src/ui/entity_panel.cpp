// The list of entities. In play mode it shows the entities of the running game.
#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>

#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/scene/scene.hpp"
#include "ui/editor_ui.hpp"

namespace maze::editor {

namespace {

bool contains_text(const std::string& text, const std::string& part) {
    const auto same = [](char a, char b) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
        return lower(a) == lower(b);
    };
    return std::search(text.begin(), text.end(), part.begin(), part.end(), same) != text.end();
}

constexpr const char* kEntityPayload = "MAZE_ENTITY";

}  // namespace

void EditorUi::draw_entity_panel() {
    if (!ImGui::Begin("Entities")) {
        ImGui::End();
        return;
    }
    const Registry& registry = session_->engine().registry();
    if (session_->playing()) {
        ImGui::TextDisabled("%zu in the running game", registry.size());
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##filter", "Search", &entity_filter_);
        if (ImGui::BeginChild("##list")) {
            for (const Entity e : registry.entities()) {
                const Name* name = registry.try_get<Name>(e);
                const std::string text = name && !name->value.empty() ? name->value : "#" + std::to_string(e.index);
                if (!contains_text(text, entity_filter_)) continue;
                ImGui::PushID(static_cast<int>(e.index));
                if (ImGui::Selectable(text.c_str(), e == live_selection_)) live_selection_ = e;
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        ImGui::End();
        return;
    }

    if (ImGui::Button("+ Create")) ImGui::OpenPopup("##create");
    if (ImGui::BeginPopup("##create")) {
        draw_create_menu(placing_position());
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##filter", "Search", &entity_filter_);

    if (ImGui::BeginChild("##list")) {
        for (std::size_t i = 0; i < doc().size(); ++i) {
            const EntityRecord& record = doc().at(i);
            const EntityKey key = record.key;
            const std::string name = doc().name(key);
            const std::string text = name.empty() ? "(no name)" : name;
            if (!contains_text(text, entity_filter_)) continue;
            ImGui::PushID(static_cast<int>(key));
            if (key == renaming_) {
                if (rename_focus_) ImGui::SetKeyboardFocusHere();
                ImGui::SetNextItemWidth(-1.0f);
                const bool enter =
                    ImGui::InputText("##rename", &rename_text_,
                                     ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
                const bool cancelled = ImGui::IsKeyPressed(ImGuiKey_Escape);
                if (enter || (!rename_focus_ && ImGui::IsItemDeactivated())) {
                    if (!cancelled) edit([this, key, wanted = rename_text_] { return doc().rename(key, wanted); });
                    renaming_ = kNoEntity;
                }
                rename_focus_ = false;
                ImGui::PopID();
                continue;
            }
            if (scroll_to_ == key) {
                ImGui::SetScrollHereY();
                scroll_to_ = kNoEntity;
            }
            const bool instance = record.json.contains("prefab");
            if (instance) ImGui::PushStyleColor(ImGuiCol_Text, {0.55f, 0.75f, 1.0f, 1.0f});
            if (ImGui::Selectable(text.c_str(), doc().selected(key), ImGuiSelectableFlags_AllowDoubleClick)) {
                const ImGuiIO& io = ImGui::GetIO();
                if (io.KeyCtrl)
                    doc().toggle(key);
                else if (io.KeyShift)
                    doc().select_range(key);
                else
                    doc().select(key);
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) focus_selection();
            }
            if (instance) {
                ImGui::PopStyleColor();
                ImGui::SetItemTooltip("Made from %s", doc().prefab(key).str().c_str());
            }
            if (ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload(kEntityPayload, &key, sizeof key);
                ImGui::TextUnformatted(text.c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kEntityPayload)) {
                    const EntityKey moved = *static_cast<const EntityKey*>(payload->Data);
                    edit([this, moved, i] { return doc().reorder(moved, i); });
                }
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kAssetPayload)) {
                    const std::string id(static_cast<const char*>(payload->Data),
                                         static_cast<std::size_t>(payload->DataSize));
                    const AssetInfo* info = session_->engine().assets().info(AssetId(id));
                    if (info && info->type == "script")
                        edit([this, key, id] { return doc().set_field({key}, "Script", "script", id); });
                }
                ImGui::EndDragDropTarget();
            }
            if (ImGui::BeginPopupContextItem("##menu")) {
                if (!doc().selected(key)) doc().select(key);
                draw_entity_menu(key);
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        if (doc().size() == 0) ImGui::TextDisabled("No entities");
        // A click below the list clears the selection.
        const ImVec2 rest = ImGui::GetContentRegionAvail();
        if (rest.y > 4.0f && ImGui::InvisibleButton("##rest", {std::max(rest.x, 1.0f), rest.y}))
            doc().select(kNoEntity);
    }
    ImGui::EndChild();
    ImGui::End();
}

}  // namespace maze::editor

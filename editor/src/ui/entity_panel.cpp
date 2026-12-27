// The tree of entities. In play mode it shows the entities of the running game.
#include <imgui.h>
#include <imgui_internal.h>  // RenderArrow
#include <imgui_stdlib.h>

#include <algorithm>

#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/scene/scene.hpp"
#include "model/entity_tree.hpp"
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

// Space before a name. Returns true when its arrow was pressed. A list without parents looks as if there were no tree.
bool tree_indent(const TreeRow& row, bool is_tree) {
    if (!is_tree) return false;
    const float width = ImGui::GetFontSize();
    if (row.depth > 0) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + width * static_cast<float>(row.depth));
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 size{width, ImGui::GetTextLineHeight()};
    bool pressed = false;
    if (row.has_children) {
        pressed = ImGui::InvisibleButton("##arrow", size);
        const ImU32 color = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled);
        ImGui::RenderArrow(ImGui::GetWindowDrawList(), {at.x + 1.0f, at.y + size.y * 0.1f}, color,
                           row.open ? ImGuiDir_Down : ImGuiDir_Right, 0.8f);
    } else {
        ImGui::Dummy(size);
    }
    ImGui::SameLine(0.0f, 2.0f);
    return pressed;
}

bool has_tree(const std::vector<TreeRow>& rows) {
    return std::any_of(rows.begin(), rows.end(), [](const TreeRow& row) { return row.has_children; });
}

}  // namespace

bool EditorUi::is_open(EntityKey key) const { return doc().prefab(key).empty() != toggled_.contains(key); }

void EditorUi::set_open(EntityKey key, bool open) {
    if (is_open(key) == open) return;
    if (toggled_.erase(key) == 0) toggled_.insert(key);
}

void EditorUi::reveal(EntityKey key) {
    for (EntityKey up = doc().parent(key); up != kNoEntity; up = doc().parent(up))
        set_open(up, true);
}

std::optional<Vec2> EditorUi::entity_row(EntityKey key) const {
    const auto found = entity_rows_.find(key);
    return found == entity_rows_.end() ? std::nullopt : std::optional(found->second);
}

void EditorUi::draw_live_entities() {
    const Registry& registry = session_->engine().registry();
    ImGui::TextDisabled("%zu in the running game", registry.size());
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##filter", "Search", &entity_filter_);
    if (ImGui::BeginChild("##list")) {
        const auto text_of = [&](Entity e) {
            const Name* name = registry.try_get<Name>(e);
            return name && !name->value.empty() ? name->value : "#" + std::to_string(e.index);
        };
        std::function<bool(Entity)> matches;
        if (!entity_filter_.empty()) matches = [&](Entity e) { return contains_text(text_of(e), entity_filter_); };
        const std::vector<TreeRow> rows =
            tree_rows(registry, [&](Entity e) { return !live_closed_.contains(e.index); }, matches);
        const bool is_tree = has_tree(rows);
        for (const TreeRow& row : rows) {
            ImGui::PushID(static_cast<int>(row.entity.index));
            if (tree_indent(row, is_tree) && live_closed_.erase(row.entity.index) == 0)
                live_closed_.insert(row.entity.index);
            if (ImGui::Selectable(text_of(row.entity).c_str(), row.entity == live_selection_))
                live_selection_ = row.entity;
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
}

void EditorUi::draw_entity_panel() {
    entity_rows_.clear();
    if (!ImGui::Begin("Entities")) {
        ImGui::End();
        return;
    }
    if (session_->playing()) {
        draw_live_entities();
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
        std::function<bool(Entity)> matches;
        if (!entity_filter_.empty())
            matches = [&](Entity e) {
                const std::string name = doc().name(doc().key_of(e));
                return contains_text(name.empty() ? "(no name)" : name, entity_filter_);
            };
        const std::vector<TreeRow> rows =
            tree_rows(session_->engine().registry(), [&](Entity e) { return is_open(doc().key_of(e)); }, matches);
        const bool is_tree = has_tree(rows);
        std::vector<EntityKey> order;
        for (const TreeRow& row : rows)
            order.push_back(doc().key_of(row.entity));
        for (const TreeRow& row : rows)
            draw_entity_row(row, is_tree, order);
        if (doc().size() == 0) ImGui::TextDisabled("No entities");
        // A click below the list clears the selection. Something dropped there leaves its parent.
        const ImVec2 rest = ImGui::GetContentRegionAvail();
        if (rest.y > 4.0f) {
            if (ImGui::InvisibleButton("##rest", {std::max(rest.x, 1.0f), rest.y})) doc().select(kNoEntity);
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kEntityPayload)) {
                    const EntityKey moved = *static_cast<const EntityKey*>(payload->Data);
                    edit([this, moved] {
                        return doc().move_in_tree(
                            doc().selected(moved) ? doc().selection() : std::vector<EntityKey>{moved}, kNoEntity);
                    });
                }
                ImGui::EndDragDropTarget();
            }
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

void EditorUi::draw_entity_row(const TreeRow& row, bool is_tree, const std::vector<EntityKey>& order) {
    const EntityKey key = doc().key_of(row.entity);
    const std::string name = doc().name(key);
    const std::string text = name.empty() ? "(no name)" : name;
    ImGui::PushID(static_cast<int>(key));
    if (tree_indent(row, is_tree)) set_open(key, !is_open(key));
    if (key == renaming_) {
        if (rename_focus_) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(-1.0f);
        const bool enter = ImGui::InputText("##rename", &rename_text_,
                                            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        const bool cancelled = ImGui::IsKeyPressed(ImGuiKey_Escape);
        if (enter || (!rename_focus_ && ImGui::IsItemDeactivated())) {
            if (!cancelled) edit([this, key, wanted = rename_text_] { return doc().rename(key, wanted); });
            renaming_ = kNoEntity;
        }
        rename_focus_ = false;
        ImGui::PopID();
        return;
    }
    if (scroll_to_ == key) {
        ImGui::SetScrollHereY();
        scroll_to_ = kNoEntity;
    }
    const bool part = doc().is_part(key), instance = !doc().prefab(key).empty();
    if (instance || part)
        ImGui::PushStyleColor(ImGuiCol_Text,
                              part ? ImVec4(0.55f, 0.68f, 0.84f, 1.0f) : ImVec4(0.55f, 0.75f, 1.0f, 1.0f));
    if (ImGui::Selectable(text.c_str(), doc().selected(key), ImGuiSelectableFlags_AllowDoubleClick)) {
        const ImGuiIO& io = ImGui::GetIO();
        if (io.KeyCtrl)
            doc().toggle(key);
        else if (io.KeyShift)
            doc().select_range(key, order);
        else
            doc().select(key);
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) focus_selection();
    }
    const ImVec2 low = ImGui::GetItemRectMin(), high = ImGui::GetItemRectMax();
    if (ImGui::IsItemVisible()) entity_rows_[key] = {low.x + ImGui::GetFontSize() * 1.5f, (low.y + high.y) * 0.5f};
    if (instance || part) {
        ImGui::PopStyleColor();
        if (instance)
            ImGui::SetItemTooltip("Made from %s", doc().prefab(key).str().c_str());
        else
            ImGui::SetItemTooltip("Part of the prefab %s", doc().prefab(doc().owner(key)).str().c_str());
    }
    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(kEntityPayload, &key, sizeof key);
        const std::size_t count = doc().selected(key) ? doc().selection().size() : 1;
        ImGui::TextUnformatted(count > 1 ? (std::to_string(count) + " entities").c_str() : text.c_str());
        ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget()) {
        drop_on_row(key, row);
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem("##menu")) {
        if (!doc().selected(key)) doc().select(key);
        draw_entity_menu(key);
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

// Near the upper or lower edge of a row, the entity goes between two others; in the middle, below this one.
void EditorUi::drop_on_row(EntityKey key, const TreeRow& row) {
    const ImVec2 low = ImGui::GetItemRectMin(), high = ImGui::GetItemRectMax();
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kEntityPayload, ImGuiDragDropFlags_AcceptPeekOnly)) {
        const EntityKey moved = *static_cast<const EntityKey*>(payload->Data);
        const float place = (ImGui::GetMousePos().y - low.y) / std::max(high.y - low.y, 1.0f);
        const Registry& registry = session_->engine().registry();
        EntityKey parent = doc().parent(key), before = key;
        ImDrawList* list = ImGui::GetWindowDrawList();
        const ImU32 color = ImGui::GetColorU32(ImGuiCol_DragDropTarget);
        if (place > 0.28f && place < 0.72f) {
            parent = key;
            before = kNoEntity;
            list->AddRect(low, high, color, 2.0f, 0, 2.0f);
        } else {
            float y = low.y;
            if (place >= 0.72f) {
                y = high.y;
                if (row.open && row.has_children) {  // the line is above the first child
                    parent = key;
                    before = doc().key_of(registry.children(row.entity).front());
                } else {
                    before = kNoEntity;
                    bool found = false;
                    std::vector<Entity> siblings;
                    if (parent != kNoEntity) {
                        siblings = registry.children(doc().entity(parent));
                    } else {
                        siblings = registry.entities();
                        std::erase_if(siblings, [&](Entity e) { return static_cast<bool>(registry.parent(e)); });
                    }
                    for (const Entity e : siblings) {
                        if (found) {
                            before = doc().key_of(e);
                            break;
                        }
                        found = e == row.entity;
                    }
                }
            }
            list->AddLine({low.x, y}, {high.x, y}, color, 2.0f);
        }
        if (payload->IsDelivery())
            edit([this, moved, parent, before] {
                const Result<void> done = doc().move_in_tree(
                    doc().selected(moved) ? doc().selection() : std::vector<EntityKey>{moved}, parent, before);
                if (done && parent != kNoEntity) set_open(parent, true);
                return done;
            });
    }
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kAssetPayload)) {
        const AssetId id(
            std::string_view(static_cast<const char*>(payload->Data), static_cast<std::size_t>(payload->DataSize)));
        const AssetInfo* info = session_->engine().assets().info(id);
        if (info && info->type == "script")
            edit([this, key, id] { return doc().set_field({key}, "Script", "script", id.str()); });
        if (info && info->type == "material" && session_->is_3d())
            edit([this, key, id] { return session_->set_material(key, id); });
    }
}

}  // namespace maze::editor

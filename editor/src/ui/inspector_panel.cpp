// The inspector: built from ComponentRegistry, so it needs no code for single components. The one exception are
// the properties of a script, whose names and types come from the script.
#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cfloat>
#include <limits>

#include "maze/assets/asset_manager.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/script/script_system.hpp"
#include "ui/editor_ui.hpp"

namespace maze::editor {

namespace {

constexpr ImVec4 kOverrideColor{0.55f, 0.75f, 1.0f, 1.0f};

std::string join(const Json& list) {
    std::string text;
    if (list.is_array())
        for (const Json& item : list)
            if (item.is_string()) text += (text.empty() ? "" : ", ") + item.get<std::string>();
    return text;
}

std::vector<std::string> split(const std::string& text) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find(',', start);
        if (end == std::string::npos) end = text.size();
        std::string part = text.substr(start, end - start);
        part.erase(0, part.find_first_not_of(" \t"));
        part.erase(part.find_last_not_of(" \t") + 1);
        if (!part.empty()) parts.push_back(std::move(part));
        start = end + 1;
    }
    return parts;
}

bool contains(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

// Starts a row: the name on the left, the input on the right.
void field_label(const char* name, bool changed, const std::string& help) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    if (changed) ImGui::TextColored(kOverrideColor, "%s", name);
    else ImGui::TextUnformatted(name);
    if (!help.empty()) ImGui::SetItemTooltip("%s", help.c_str());
}

bool begin_fields(const char* id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.43f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.57f);
    return true;
}

}  // namespace

std::optional<std::string> EditorUi::text_input(const char* label, const std::string& value, bool multiline) {
    const ImGuiID id = ImGui::GetID(label);
    std::string text = id == input_id_ ? input_text_ : value;
    ImGui::SetNextItemWidth(-1.0f);
    const float line = ImGui::GetTextLineHeight();
    if (multiline) ImGui::InputTextMultiline(label, &text, {-1.0f, line * 4.5f});
    else ImGui::InputText(label, &text);
    if (ImGui::IsItemActive()) {
        input_id_ = id;
        input_text_ = text;
        return std::nullopt;
    }
    if (id != input_id_) return std::nullopt;
    input_id_ = 0;
    if (!ImGui::IsItemDeactivatedAfterEdit() || text == value) return std::nullopt;
    return text;
}

std::optional<AssetId> EditorUi::asset_input(const char* label, AssetId value, const std::string& type) {
    std::optional<AssetId> result;
    AssetManager& assets = session_->engine().assets();
    const bool missing = !value.empty() && !assets.info(value);
    ImGui::PushID(label);
    if (missing) ImGui::PushStyleColor(ImGuiCol_Text, {1.0f, 0.5f, 0.45f, 1.0f});
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::SetNextWindowSizeConstraints({ImGui::GetFontSize() * 16.0f, 0.0f}, {FLT_MAX, ImGui::GetFontSize() * 24.0f});
    const bool open = ImGui::BeginCombo("##asset", value.empty() ? "(none)" : value.str().c_str());
    if (missing) {
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip("This asset is not in the project.");
    }
    if (open) {
        if (ImGui::IsWindowAppearing()) {
            asset_filter_.clear();
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##search", "Search", &asset_filter_);
        if (ImGui::Selectable("(none)", value.empty())) result = AssetId{};
        int shown = 0;
        for (const AssetInfo& info : assets.entries(type)) {
            if (!contains(info.id.str(), asset_filter_)) continue;
            ++shown;
            ImGui::PushID(info.id.str().c_str());
            if (type == "texture") {
                draw_thumbnail(info, ImGui::GetTextLineHeight() * 1.5f);
                ImGui::SameLine();
            }
            if (ImGui::Selectable(info.id.str().c_str(), info.id == value)) result = info.id;
            ImGui::PopID();
        }
        if (shown == 0) ImGui::TextDisabled("No %s in the project", type.empty() ? "asset" : type.c_str());
        ImGui::EndCombo();
    }
    if (ImGui::BeginDragDropTarget()) {
        // Shows that an asset of another type is not accepted.
        const ImGuiPayload* current = ImGui::GetDragDropPayload();
        if (current && current->IsDataType(kAssetPayload)) {
            const AssetId id(std::string_view(static_cast<const char*>(current->Data),
                                              static_cast<std::size_t>(current->DataSize)));
            const AssetInfo* info = assets.info(id);
            if (info && (type.empty() || info->type == type) && ImGui::AcceptDragDropPayload(kAssetPayload)) result = id;
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::PopID();
    if (result == value) result.reset();
    return result;
}

std::optional<Json> EditorUi::json_input(const char* label, const Json& value, const Json& example) {
    AssetManager& assets = session_->engine().assets();
    ImGui::SetNextItemWidth(-1.0f);
    if (example.is_boolean() && value.is_boolean()) {
        bool on = value.get<bool>();
        if (ImGui::Checkbox(label, &on)) return Json(on);
        return std::nullopt;
    }
    if (example.is_number_integer() && value.is_number_integer()) {
        std::int64_t number = value.get<std::int64_t>();
        if (ImGui::DragScalar(label, ImGuiDataType_S64, &number, 0.2f)) return Json(number);
        return std::nullopt;
    }
    if (example.is_number() && value.is_number()) {
        double number = value.get<double>();
        const float speed = std::max(0.01f, static_cast<float>(std::abs(number)) * 0.005f);
        if (ImGui::DragScalar(label, ImGuiDataType_Double, &number, speed, nullptr, nullptr, "%.6g")) return Json(number);
        return std::nullopt;
    }
    if (example.is_string() && value.is_string()) {
        // A default that names an asset means that the script expects one.
        const std::string text = example.get<std::string>();
        const AssetInfo* asset = AssetId::is_valid_text(text) ? assets.info(AssetId(text)) : nullptr;
        const std::string current = value.get<std::string>();
        if (asset && (current.empty() || AssetId::is_valid_text(current))) {
            if (const auto id = asset_input(label, AssetId(current), asset->type)) return Json(id->str());
            return std::nullopt;
        }
        if (const auto changed = text_input(label, current, contains(current, "\n"))) return Json(*changed);
        return std::nullopt;
    }
    if (const auto changed = text_input(label, value.dump())) {
        Result<Json> parsed = parse_json(*changed, "value");
        if (parsed) return std::move(parsed).value();
        notify("This is not valid JSON: " + parsed.error(), true);
    }
    return std::nullopt;
}

void EditorUi::draw_inspector_panel() {
    if (!ImGui::Begin("Inspector")) {
        ImGui::End();
        return;
    }
    if (session_->playing()) {
        draw_live_inspector();
        ImGui::End();
        return;
    }
    const EntityKey key = doc().primary();
    if (key == kNoEntity) {
        draw_scene_settings();
        ImGui::End();
        return;
    }
    ImGui::PushID(static_cast<int>(key));
    const Registry& registry = session_->engine().registry();
    const Entity e = doc().entity(key);

    if (doc().selection().size() > 1)
        ImGui::TextDisabled("%zu entities selected. Changes to components apply to all of them.",
                            doc().selection().size());
    if (begin_fields("##entity")) {
        field_label("Name", doc().find(key)->json.contains("name") && !doc().prefab(key).empty(), "");
        ImGui::TableNextColumn();
        if (const auto name = text_input("##name", doc().name(key)))
            edit([this, key, name = *name] { return doc().rename(key, name); });
        const Tags* tags = registry.try_get<Tags>(e);
        const std::vector<std::string> current = tags ? tags->values : std::vector<std::string>{};
        field_label("Tags", doc().find(key)->json.contains("tags") && !doc().prefab(key).empty(),
                    "Words that scripts use to find entities, with commas between them.");
        ImGui::TableNextColumn();
        if (const auto text = text_input("##tags", join(Json(current))))
            edit([this, key, list = split(*text)] { return doc().set_tags(key, list); });
        if (const AssetId prefab = doc().prefab(key); !prefab.empty()) {
            field_label("Prefab", false, "Blue values are stored in this entity. The others come from the prefab.");
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kOverrideColor, "%s", prefab.str().c_str());
            if (ImGui::SmallButton("Apply"))
                action([this, key] { return session_->apply_to_prefab(key); });
            ImGui::SetItemTooltip("Store this entity's values in the prefab file");
            ImGui::SameLine();
            if (ImGui::SmallButton("Unlink")) action([this, key] { return session_->unlink_prefab(key); });
            ImGui::SetItemTooltip("Make this an ordinary entity");
        }
        ImGui::EndTable();
    }

    std::vector<const ComponentInfo*> missing;
    std::vector<const ComponentInfo*> all = session_->engine().components().all();
    // Transform first, the others by name.
    std::stable_partition(all.begin(), all.end(), [](const ComponentInfo* info) { return info->name == "Transform"; });
    for (const ComponentInfo* info : all) {
        if (info->has(registry, e)) draw_component(key, *info);
        else missing.push_back(info);
    }

    ImGui::Spacing();
    if (ImGui::Button("+ Add component", {-1.0f, 0.0f})) {
        component_filter_.clear();
        ImGui::OpenPopup("##add");
    }
    if (ImGui::BeginPopup("##add")) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::InputTextWithHint("##search", "Search", &component_filter_);
        for (const ComponentInfo* info : missing)
            if (contains(info->name, component_filter_) && ImGui::MenuItem(info->name.c_str()))
                edit([this, name = info->name] { return doc().add_component(doc().selection(), name); });
        ImGui::EndPopup();
    }
    ImGui::PopID();
    ImGui::End();
}

void EditorUi::draw_component(EntityKey key, const ComponentInfo& info) {
    ImGui::PushID(info.name.c_str());
    bool keep = true;
    const bool open = section(info.name.c_str(), true, &keep);
    std::vector<EntityKey> keys;  // the primary entity last
    for (const EntityKey k : doc().selection())
        if (doc().has_component(k, info.name)) keys.push_back(k);
    if (!keep) edit([this, keys, name = info.name] { return doc().remove_component(keys, name); });
    if (open && begin_fields("##fields")) {
        const void* data = info.const_data(session_->engine().registry(), doc().entity(key));
        for (const FieldInfo& field : info.fields) {
            const Json value = field.get(data);
            if (info.name == "Script" && field.type == FieldType::Json) draw_script_properties(key, value);
            else draw_field(key, info, field, value);
        }
        ImGui::EndTable();
    }
    ImGui::PopID();
}

void EditorUi::draw_field(EntityKey key, const ComponentInfo& info, const FieldInfo& field, const Json& value) {
    const bool changed = doc().overrides(key, info.name, field.name);
    ImGui::PushID(field.name.c_str());
    field_label(field.name.c_str(), changed, field.options.help);
    std::vector<EntityKey> keys;
    for (const EntityKey k : doc().selection())
        if (doc().has_component(k, info.name)) keys.push_back(k);
    const EntityRecord* record = doc().find(key);
    const Json components = record->json.value("components", Json::object());
    const bool stored = components.contains(info.name) && components[info.name].is_object() &&
                        components[info.name].contains(field.name);
    if (ImGui::BeginPopupContextItem("##reset")) {
        if (ImGui::MenuItem(doc().prefab(key).empty() ? "Reset to default" : "Use the prefab's value", nullptr, false,
                            stored))
            edit([this, keys, c = info.name, f = field.name] { return doc().reset_field(keys, c, f); });
        ImGui::EndPopup();
    }
    ImGui::TableNextColumn();

    const std::string merge = info.name + "." + field.name;
    const auto store = [&](Json next) {
        edit([this, keys, c = info.name, f = field.name, next = std::move(next), merge] {
            return doc().set_field(keys, c, f, next, merge);
        });
    };
    const auto store_element = [&](std::size_t element, Json next) {
        edit([this, keys, c = info.name, f = field.name, element, next = std::move(next), merge] {
            return doc().set_element(keys, c, f, element, next, merge);
        });
    };
    // Several numbers side by side; only the one that was changed is stored for all selected entities.
    const auto numbers = [&](int count) {
        static constexpr const char* kFormat[] = {"%.5g", "%.5g", "%.5g", "%.5g"};
        const float width = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemInnerSpacing.x *
                                                                    static_cast<float>(count - 1)) /
                            static_cast<float>(count);
        for (int i = 0; i < count; ++i) {
            float number = value.at(static_cast<std::size_t>(i)).get<float>();
            ImGui::PushID(i);
            if (i > 0) ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
            ImGui::SetNextItemWidth(width);
            const float speed = field.name == "scale" || field.name == "pivot" ? 0.01f : 0.5f;
            if (ImGui::DragFloat("##n", &number, speed, 0.0f, 0.0f, kFormat[i]))
                store_element(static_cast<std::size_t>(i), number);
            ImGui::PopID();
        }
    };

    ImGui::SetNextItemWidth(-1.0f);
    switch (field.type) {
        case FieldType::Bool: {
            bool on = value.get<bool>();
            if (ImGui::Checkbox("##value", &on)) store(on);
            break;
        }
        case FieldType::Int: {
            int number = value.get<int>();
            const int low = field.options.min ? static_cast<int>(*field.options.min) : std::numeric_limits<int>::min();
            const int high = field.options.max ? static_cast<int>(*field.options.max) : std::numeric_limits<int>::max();
            const bool limited = field.options.min || field.options.max;
            if (ImGui::DragInt("##value", &number, 0.1f, limited ? low : 0, limited ? high : 0, "%d",
                               ImGuiSliderFlags_AlwaysClamp))
                store(limited ? std::clamp(number, low, high) : number);
            break;
        }
        case FieldType::Float: {
            float number = value.get<float>();
            const float low = field.options.min ? static_cast<float>(*field.options.min) : -FLT_MAX;
            const float high = field.options.max ? static_cast<float>(*field.options.max) : FLT_MAX;
            const float speed = std::clamp(std::abs(number) * 0.01f, 0.01f, 1.0f);
            if (ImGui::DragFloat("##value", &number, speed, low, high, "%.5g", ImGuiSliderFlags_AlwaysClamp))
                store(std::clamp(number, low, high));
            break;
        }
        case FieldType::String: {
            const std::string text = value.get<std::string>();
            if (const auto next = text_input("##value", text, field.name == "text" || contains(text, "\n"))) store(*next);
            break;
        }
        case FieldType::Vec2: numbers(2); break;
        case FieldType::Vec3: numbers(3); break;
        case FieldType::Rect: numbers(4); break;
        case FieldType::Color: {
            Color color = value.get<Color>();
            float rgba[4] = {static_cast<float>(color.r) / 255.0f, static_cast<float>(color.g) / 255.0f,
                             static_cast<float>(color.b) / 255.0f, static_cast<float>(color.a) / 255.0f};
            if (ImGui::ColorEdit4("##value", rgba, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf)) {
                const auto byte = [](float v) {
                    return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
                };
                store(Json(Color{byte(rgba[0]), byte(rgba[1]), byte(rgba[2]), byte(rgba[3])}));
            }
            break;
        }
        case FieldType::Asset:
            if (const auto id = asset_input("##value", value.get<AssetId>(), field.options.asset_type)) store(id->str());
            break;
        case FieldType::Enum: {
            const std::string current = value.get<std::string>();
            if (ImGui::BeginCombo("##value", current.c_str())) {
                for (const std::string& option : field.enum_values)
                    if (ImGui::Selectable(option.c_str(), option == current)) store(option);
                ImGui::EndCombo();
            }
            break;
        }
        case FieldType::StringList:
            if (const auto text = text_input("##value", join(value))) store(split(*text));
            ImGui::SetItemTooltip("Several values with commas between them");
            break;
        case FieldType::Json:
            if (const auto next = json_input("##value", value, Json())) store(*next);
            break;
    }
    ImGui::PopID();
}

const Result<Json>& EditorUi::script_defaults(AssetId script) {
    const auto it = script_defaults_.find(script.index());
    if (it != script_defaults_.end()) return it->second;
    return script_defaults_.emplace(script.index(), session_->engine().scripts().script_properties(script)).first->second;
}

void EditorUi::draw_script_properties(EntityKey key, const Json& stored) {
    const Script* script = session_->engine().registry().try_get<Script>(doc().entity(key));
    if (!script || script->script.empty() || !session_->engine().assets().info(script->script)) return;
    const Result<Json>& defaults = script_defaults(script->script);
    if (!defaults) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(1);
        ImGui::PushStyleColor(ImGuiCol_Text, {1.0f, 0.5f, 0.45f, 1.0f});
        ImGui::TextWrapped("This script has an error: %s", defaults.error().c_str());
        ImGui::PopStyleColor();
        return;
    }
    Json values = defaults.value().is_object() ? defaults.value() : Json::object();
    if (stored.is_object()) values.update(stored);
    for (const auto& [name, value] : values.items()) {
        const bool known = defaults.value().is_object() && defaults.value().contains(name);
        const bool changed = stored.is_object() && stored.contains(name);
        ImGui::PushID(name.c_str());
        field_label(name.c_str(), changed,
                    known ? "Property of the script. Blue: this entity has its own value."
                          : "The script has no property with this name.");
        if (ImGui::BeginPopupContextItem("##reset")) {
            if (ImGui::MenuItem(known ? "Use the script's value" : "Remove", nullptr, false, changed))
                edit([this, key, name = name] { return doc().set_property(key, name, std::nullopt); });
            ImGui::EndPopup();
        }
        ImGui::TableNextColumn();
        if (const auto next = json_input("##value", value, known ? defaults.value()[name] : value))
            edit([this, key, name = name, next = *next] {
                return doc().set_property(key, name, next, "property." + name);
            });
        ImGui::PopID();
    }
}

void EditorUi::draw_scene_settings() {
    ImGui::TextUnformatted(session_->scene_title().c_str());
    ImGui::TextDisabled("%zu entities", doc().size());
    ImGui::Spacing();
    ImGui::TextWrapped("Select an entity in the scene or in the list to change it here.");
    ImGui::Spacing();
    if (!section("Preload", false)) return;
    ImGui::TextWrapped("Assets that only scripts use, such as prefabs they spawn. They are loaded before the scene starts.");
    std::vector<std::string> list = doc().preload();
    for (std::size_t i = 0; i < list.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::SmallButton("x")) {
            std::vector<std::string> next = list;
            next.erase(next.begin() + static_cast<std::ptrdiff_t>(i));
            edit([this, next] { return doc().set_preload(next); });
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(list[i].c_str());
        ImGui::PopID();
    }
    if (const auto id = asset_input("##preload", AssetId{}, ""); id && !id->empty()) {
        list.push_back(id->str());
        edit([this, list] { return doc().set_preload(list); });
    }
}

void EditorUi::draw_live_inspector() {
    Registry& registry = session_->engine().registry();
    ImGui::TextWrapped("The game is running. These values change with it; stop it to edit the scene.");
    ImGui::Spacing();
    if (!registry.valid(live_selection_)) {
        ImGui::TextDisabled("Select an entity in the list.");
        return;
    }
    if (const Name* name = registry.try_get<Name>(live_selection_)) ImGui::TextUnformatted(name->value.c_str());
    std::vector<const ComponentInfo*> all = session_->engine().components().all();
    std::stable_partition(all.begin(), all.end(), [](const ComponentInfo* info) { return info->name == "Transform"; });
    for (const ComponentInfo* info : all) {
        const void* data = info->const_data(registry, live_selection_);
        if (!data || !section(info->name.c_str(), true)) continue;
        if (!begin_fields(info->name.c_str())) continue;
        for (const FieldInfo& field : info->fields) {
            field_label(field.name.c_str(), false, field.options.help);
            ImGui::TableNextColumn();
            const Json value = field.get(data);
            std::string text = value.is_string() ? value.get<std::string>() : value.dump();
            if (value.is_number_float()) text = std::format("{:.6g}", value.get<double>());
            if (value.is_array() && !value.empty() && value[0].is_number()) {
                text.clear();
                for (const Json& number : value)
                    text += (text.empty() ? "" : ", ") + std::format("{:.5g}", number.get<double>());
            }
            if (field.type == FieldType::StringList) text = join(value);
            ImGui::TextWrapped("%s", text.c_str());
        }
        ImGui::EndTable();
    }
}

}  // namespace maze::editor

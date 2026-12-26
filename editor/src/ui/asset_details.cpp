// The right side of the asset browser in 3D projects: previews, the options of models and images, and a small editor for
// material files.
#include <imgui.h>

#include <algorithm>
#include <cmath>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/log.hpp"
#include "maze/platform/files.hpp"
#include "maze/render2d/renderer.hpp"
#include "maze/runtime/engine.hpp"
#include "ui/editor_ui.hpp"

namespace maze::editor {

namespace {

bool begin_rows(const char* id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.4f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.6f);
    return true;
}

void row(const char* name, const char* help = "") {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name);
    if (*help) ImGui::SetItemTooltip("%s", help);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1.0f);
}

std::string thousands(std::size_t number) {
    std::string text = std::to_string(number);
    for (int at = static_cast<int>(text.size()) - 3; at > 0; at -= 3)
        text.insert(static_cast<std::size_t>(at), " ");
    return text;
}

// Returns the choice when it changes.
std::optional<std::string> choose(const char* id, const std::string& current,
                                  std::initializer_list<const char*> values) {
    std::optional<std::string> result;
    if (!ImGui::BeginCombo(id, current.c_str())) return result;
    for (const char* value : values)
        if (ImGui::Selectable(value, current == value) && current != value) result = value;
    ImGui::EndCombo();
    return result;
}

}  // namespace

bool EditorUi::has_details(const std::string& type) { return Previews3D::has_thumbnail(type); }

void EditorUi::draw_asset_details(const AssetInfo& info, bool editing) {
    if (preview_.asset != info.id) {
        preview_ = {.asset = info.id};
        preview_plays_ = true;
    }
    const float unit = ImGui::GetFontSize();
    const ImVec2 space = ImGui::GetContentRegionAvail();
    const float edge = std::floor(std::clamp(space.y, unit * 4.0f, std::min(space.x * 0.45f, unit * 22.0f)));
    const float pixels = std::max(ImGui::GetIO().DisplayFramebufferScale.x, 0.1f);

    const Texture* picture = nullptr;
    if (previews_)
        picture = info.type == "image"
                      ? previews_->thumbnail(info)
                      : previews_->show(preview_, static_cast<int>(edge * pixels), static_cast<int>(edge * pixels));
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##preview", {edge, edge});
    if (picture) {
        float w = edge, h = edge;
        if (picture->width() > picture->height())
            h = edge * static_cast<float>(picture->height()) / static_cast<float>(picture->width());
        else
            w = edge * static_cast<float>(picture->width()) / static_cast<float>(picture->height());
        const ImVec2 low{at.x + (edge - w) * 0.5f, at.y + (edge - h) * 0.5f};
        ImGui::GetWindowDrawList()->AddImage(reinterpret_cast<ImTextureID>(picture->native()), low,
                                             {low.x + w, low.y + h});
    }
    if (info.type != "image") {
        if (ImGui::IsItemActive()) {
            preview_.yaw = std::remainder(preview_.yaw - ImGui::GetIO().MouseDelta.x * 0.6f, 360.0f);
            preview_.pitch = std::clamp(preview_.pitch - ImGui::GetIO().MouseDelta.y * 0.6f, -89.0f, 89.0f);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
            preview_.zoom = std::clamp(preview_.zoom * std::pow(1.15f, ImGui::GetIO().MouseWheel), 0.2f, 20.0f);
        }
    }
    ImGui::SameLine();
    if (ImGui::BeginChild("##values")) {
        ImGui::BeginDisabled(!editing);
        if (info.type == "model") draw_model_details(info, editing);
        if (info.type == "material") draw_material_editor(info, editing);
        if (info.type == "image") draw_image_details(info, editing);
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
}

// --- Model ---

void EditorUi::draw_model_details(const AssetInfo& info, bool editing) {
    const std::optional<ModelInfo> model = queries_->model_info(info.id);
    if (!model) {
        ImGui::TextDisabled("The model is loading, or it has an error. See the log.");
        return;
    }
    const Vec3 size = model->bounds.empty() ? Vec3{} : model->bounds.max - model->bounds.min;
    ImGui::Text("%.3g x %.3g x %.3g m", size.x, size.y, size.z);
    ImGui::SetItemTooltip("Width, height and depth");
    ImGui::TextDisabled("%s triangles, %zu %s", thousands(model->triangles).c_str(), model->materials.size(),
                        model->materials.size() == 1 ? "material" : "materials");
    // Loading a model takes a while, so changes are stored when the mouse button is up.
    if (begin_rows("##options")) {
        const auto numbers = [&](const char* name, const char* help, int count, std::vector<float> value, float speed,
                                 const std::function<Json(const std::vector<float>&)>& json) {
            row(name, help);
            const ImGuiID id = ImGui::GetID(name);
            if (edited_option_ == id) value = edited_values_;
            ImGui::PushID(name);
            ImGui::DragScalarN("##v", ImGuiDataType_Float, value.data(), count, speed, nullptr, nullptr, "%.4g");
            ImGui::PopID();
            if (ImGui::IsItemActive()) {
                edited_option_ = id;
                edited_values_ = value;
            } else if (edited_option_ == id) {
                edited_option_ = 0;
            }
            if (ImGui::IsItemDeactivatedAfterEdit() && editing)
                action([this, asset = info.id, name = std::string(name), next = json(value)] {
                    return session_->set_asset_option(asset, name, next);
                });
        };
        numbers("scale", "Changes the unit of the file into metres: 0.01 for centimetres.", 1,
                {info.options.value("scale", 1.0f)}, 0.01f,
                [](const std::vector<float>& v) { return v[0] == 1.0f || v[0] <= 0.0f ? Json() : Json(v[0]); });
        const Json angles = info.options.value("rotation", Json::array({0, 0, 0}));
        numbers("rotation", "Degrees. Use 0, 180, 0 when the model looks backwards.", 3,
                {angles.at(0).get<float>(), angles.at(1).get<float>(), angles.at(2).get<float>()}, 1.0f,
                [](const std::vector<float>& v) {
                    return v[0] == 0.0f && v[1] == 0.0f && v[2] == 0.0f ? Json() : Json(v);
                });
        ImGui::EndTable();
    }
    if (model->animations.empty()) {
        ImGui::TextDisabled("No animations");
        return;
    }
    ImGui::Separator();
    ImGui::Text("Animations: %zu", model->animations.size());
    ImGui::SameLine();
    ImGui::BeginDisabled(preview_.animation.empty());
    if (ImGui::SmallButton(preview_plays_ ? "Pause###preview_play" : "Play###preview_play"))
        preview_plays_ = !preview_plays_;
    ImGui::EndDisabled();
    const auto pick = [&](const std::string& name) {
        if (preview_.animation == name) return;
        preview_.animation = name;
        preview_.time = 0.0f;
        preview_plays_ = true;
    };
    if (ImGui::Selectable("(rest pose)", preview_.animation.empty())) pick("");
    for (std::size_t i = 0; i < model->animations.size(); ++i) {
        const ModelInfo::Animation& animation = model->animations[i];
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::Selectable(animation.name.c_str(), preview_.animation == animation.name)) pick(animation.name);
        const std::string seconds = std::format("{:.2f} s", animation.seconds);
        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(seconds.c_str()).x - 4.0f);
        ImGui::TextDisabled("%s", seconds.c_str());
        ImGui::PopID();
        if (preview_.animation != animation.name) continue;
        if (preview_plays_ && animation.seconds > 0.0f)
            preview_.time = std::fmod(preview_.time + ImGui::GetIO().DeltaTime, animation.seconds);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::SliderFloat("##time", &preview_.time, 0.0f, std::max(animation.seconds, 0.001f), "%.2f s"))
            preview_plays_ = false;
    }
}

// --- Image ---

void EditorUi::draw_image_details(const AssetInfo& info, bool editing) {
    if (!begin_rows("##image")) return;
    const auto option = [&](const char* name, const char* help, const char* standard,
                            std::initializer_list<const char*> values) {
        row(name, help);
        ImGui::PushID(name);
        if (const auto next = choose("##value", info.options.value(name, standard), values); next && editing)
            action([this, asset = info.id, name = std::string(name), value = *next == standard ? Json() : Json(*next)] {
                return session_->set_asset_option(asset, name, value);
            });
        ImGui::PopID();
    };
    if (info.path.ends_with(".hdr") || info.path.ends_with(".HDR")) {
        row("usage", "A picture with real light values, for the sky.");
        ImGui::TextUnformatted("hdr");
    } else {
        option(
            "usage",
            "color: what you see. normal: a map of small bumps. data: numbers, such as roughness, metal or occlusion.",
            "color", {"color", "normal", "data"});
    }
    option("filter", "nearest keeps the pixels of small pictures sharp.", "linear", {"linear", "nearest"});
    option("wrap", "What is next to the edge: the picture again, or its last pixel.", "repeat", {"repeat", "clamp"});
    ImGui::EndTable();
    ImGui::TextWrapped("Drag a picture of the sky into the scene to use it there. Others belong into a material.");
}

// --- Material ---

void EditorUi::save_material() {
    const AssetInfo* info = session_->engine().assets().info(material_id_);
    if (!info || !material_changed_) return;
    material_changed_ = false;
    material_saved_ = ImGui::GetTime();
    const std::filesystem::path file = session_->engine().assets().root() / path_from_utf8(info->path);
    if (!check(write_text(file, material_.dump(2) + "\n"))) return;
    std::error_code error;
    material_time_ = std::filesystem::last_write_time(file, error);
    session_->engine().assets().reload(material_id_);
}

void EditorUi::draw_material_editor(const AssetInfo& info, bool editing) {
    const std::filesystem::path file = session_->engine().assets().root() / path_from_utf8(info.path);
    std::error_code error;
    const auto time = std::filesystem::last_write_time(file, error);
    if (material_id_ != info.id || (!material_changed_ && time != material_time_)) {
        save_material();  // of the one before
        if (material_id_ != info.id) material_text_.clear();
        material_id_ = info.id;
        material_time_ = time;
        const Result<std::string> text = read_text(file);
        Result<Json> json = text ? parse_json(text.value(), info.path) : Result<Json>(Error{text.error()});
        material_error_ = !json ? json.error() : !is_material(json.value()) ? "This is not a material file." : "";
        material_ = json && material_error_.empty() ? std::move(json).value() : Json::object();
        if (text && material_text_.empty()) material_text_ = text.value();
    }
    if (!material_error_.empty()) {
        ImGui::TextWrapped("%s", material_error_.c_str());
        return;
    }
    // Values that are the default are left out of the file.
    const auto store = [&](const char* key, Json value, const Json& standard) {
        if (!editing) return;
        if (value == standard)
            material_.erase(key);
        else
            material_[key] = std::move(value);
        material_changed_ = true;
    };
    const auto color = [&](const char* name, const char* key, int channels, const Json& standard, const char* help) {
        row(name, help);
        const Json value = material_.value(key, standard);
        float rgba[4] = {1, 1, 1, 1};
        for (std::size_t i = 0; i < 4 && value.is_array() && i < value.size(); ++i)
            rgba[i] = value[i].is_number() ? value[i].get<float>() / 255.0f : 1.0f;
        ImGui::PushID(key);
        const ImGuiColorEditFlags flags = ImGuiColorEditFlags_AlphaPreviewHalf;
        if (channels == 4 ? ImGui::ColorEdit4("##v", rgba, flags) : ImGui::ColorEdit3("##v", rgba, flags)) {
            Json next = Json::array();
            for (int i = 0; i < channels; ++i)
                next.push_back(std::lround(std::clamp(rgba[i], 0.0f, 1.0f) * 255.0f));
            store(key, next, standard);
        }
        ImGui::PopID();
    };
    const auto number = [&](const char* name, const char* key, float standard, float high, const char* help) {
        row(name, help);
        const Json stored = material_.value(key, Json(standard));
        float value = stored.is_number() ? stored.get<float>() : standard;
        ImGui::PushID(key);
        const bool changed =
            high <= 1.0f ? ImGui::SliderFloat("##v", &value, 0.0f, high, "%.2f", ImGuiSliderFlags_AlwaysClamp)
                         : ImGui::DragFloat("##v", &value, 0.02f, 0.0f, high, "%.3g", ImGuiSliderFlags_AlwaysClamp);
        if (changed)
            store(key, value == standard ? Json(standard) : Json(std::round(value * 1000.0f) / 1000.0f),
                  Json(standard));
        ImGui::PopID();
    };
    const auto image = [&](const char* name, const char* key, const char* usage, const char* help) {
        row(name, help);
        const std::string stored = material_.value(key, "");
        const AssetId current = AssetId::is_valid_text(stored) ? AssetId(stored) : AssetId{};
        if (const auto next = asset_input(key, current, "image")) store(key, next->str(), "");
        const AssetInfo* used = current.empty() ? nullptr : session_->engine().assets().info(current);
        if (!used || used->options.value("usage", "color") == usage) return;
        // The engine refuses pictures with another usage.
        ImGui::PushStyleColor(ImGuiCol_Text, {1.0f, 0.5f, 0.45f, 1.0f});
        ImGui::TextWrapped("The usage of this image must be \"%s\".", usage);
        ImGui::PopStyleColor();
        ImGui::PushID(key);
        if (ImGui::SmallButton("Change it") && editing)
            action([this, id = used->id, usage = std::string(usage), material = material_id_]() -> Result<void> {
                Result<void> done = session_->set_asset_option(id, "usage", usage == "color" ? Json() : Json(usage));
                session_->engine().assets().reload(material);
                return done;
            });
        ImGui::PopID();
    };
    const auto pair = [&](const char* name, const char* key, float standard, const char* help) {
        row(name, help);
        const Json base = Json::array({standard, standard});
        const Json stored = material_.value(key, base);
        float value[2] = {stored.at(0).get<float>(), stored.at(1).get<float>()};
        ImGui::PushID(key);
        if (ImGui::DragFloat2("##v", value, 0.01f, 0.0f, 0.0f, "%.3g"))
            store(key, Json::array({value[0], value[1]}), base);
        ImGui::PopID();
    };

    if (begin_rows("##material")) {
        color("Colour", "base_color", 4, {255, 255, 255, 255}, "Multiplied with the picture below.");
        image("  picture", "base_color_image", "color", "");
        number("Metallic", "metallic", 0.0f, 1.0f, "0: wood, stone, plastic. 1: metal.");
        number("Roughness", "roughness", 1.0f, 1.0f, "0: smooth as a mirror. 1: dull.");
        image("  picture", "metallic_roughness_image", "data", "Roughness in green, metallic in blue.");
        image("Normal map", "normal_image", "normal", "Small bumps.");
        number("  strength", "normal_scale", 1.0f, 100.0f, "");
        color("Glow", "emissive", 3, {0, 0, 0}, "Light that the surface gives off. It does not light other things.");
        number("  strength", "emissive_strength", 1.0f, 100000.0f, "");
        ImGui::EndTable();
    }
    if (ImGui::TreeNode("More")) {
        if (begin_rows("##more")) {
            image("Glow picture", "emissive_image", "color", "");
            image("Occlusion", "occlusion_image", "data", "Dark corners, in red.");
            number("  strength", "occlusion_strength", 1.0f, 1.0f, "");
            row("Transparent", "mask: each pixel is there or not, for leaves. blend: glass.");
            if (const auto next =
                    choose("##alpha", material_.value("alpha_mode", "opaque"), {"opaque", "mask", "blend"}))
                store("alpha_mode", *next, "opaque");
            if (material_.value("alpha_mode", "opaque") == "mask")
                number("  limit", "alpha_cutoff", 0.5f, 1.0f, "Pixels with less alpha are not drawn.");
            row("Both sides", "Also draw the inside, for leaves and cloth.");
            bool both = material_.value("double_sided", false);
            if (ImGui::Checkbox("##both", &both)) store("double_sided", both, false);
            pair("Repeat", "uv_scale", 1.0f, "How often the pictures fit on the surface.");
            pair("Shift", "uv_offset", 0.0f, "");
            row("Turn", "Degrees");
            float angle = material_.value("uv_rotation", 0.0f);
            if (ImGui::DragFloat("##angle", &angle, 1.0f, -360.0f, 360.0f, "%.4g")) store("uv_rotation", angle, 0.0f);
            ImGui::EndTable();
        }
        ImGui::TreePop();
    }
    if (ImGui::SmallButton("Undo all changes") && editing) {
        if (Result<Json> before = parse_json(material_text_, info.path); before && is_material(before.value())) {
            material_ = std::move(before).value();
            material_changed_ = true;
        }
    }
    ImGui::SetItemTooltip("Back to the file as it was when you selected it. Changes are saved at once.");
    // While the mouse drags a value, a few times per second.
    if (material_changed_ && (!ImGui::IsAnyItemActive() || ImGui::GetTime() - material_saved_ > 0.15)) save_material();
}

}  // namespace maze::editor

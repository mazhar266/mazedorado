// The log and the profiler.
#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>

#include "maze/core/profiler.hpp"
#include "ui/editor_ui.hpp"

namespace maze::editor {

void EditorUi::draw_log_panel() {
    // Collect also while the panel is hidden, so that no message is lost.
    for (log::Message& message : log::recent(last_message_)) {
        last_message_ = message.sequence;
        messages_.push_back(std::move(message));
    }
    constexpr std::size_t kMaxMessages = 5000;
    if (messages_.size() > kMaxMessages)
        messages_.erase(messages_.begin(), messages_.end() - static_cast<std::ptrdiff_t>(kMaxMessages));

    if (!ImGui::Begin("Log")) {
        ImGui::End();
        return;
    }
    if (ImGui::Button("Clear")) messages_.clear();
    ImGui::SameLine();
    static constexpr const char* kLevels[] = {"Trace", "Debug", "Info", "Warnings", "Errors"};
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
    ImGui::Combo("##level", &log_level_, kLevels, IM_ARRAYSIZE(kLevels));
    ImGui::SetItemTooltip("Show messages of this level and above");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##search", "Search", &log_search_);

    if (ImGui::BeginChild("##messages", {0.0f, 0.0f}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar)) {
        std::vector<const log::Message*> shown;
        for (const log::Message& message : messages_)
            if (static_cast<int>(message.level) >= log_level_ && message.text.find(log_search_) != std::string::npos)
                shown.push_back(&message);
        for (const log::Message* message : shown) {
            ImVec4 color = ImGui::GetStyleColorVec4(ImGuiCol_Text);
            if (message->level == log::Level::Error)
                color = {1.0f, 0.5f, 0.45f, 1.0f};
            else if (message->level == log::Level::Warn)
                color = {1.0f, 0.8f, 0.4f, 1.0f};
            else if (message->level < log::Level::Info)
                color = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
            ImGui::PushID(static_cast<int>(message->sequence));
            ImGui::TextDisabled("%8.2f", message->seconds);
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Text, color);
            ImGui::TextUnformatted(message->text.c_str());
            ImGui::PopStyleColor();
            if (ImGui::BeginPopupContextItem("##menu")) {
                if (ImGui::MenuItem("Copy")) ImGui::SetClipboardText(message->text.c_str());
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
    ImGui::End();
}

void EditorUi::draw_profiler_panel() {
    if (!ImGui::Begin("Profiler")) {
        ImGui::End();
        return;
    }
    const Profiler& profiler = Profiler::instance();
    const ProfileFrame& frame = profiler.last_frame();
    const std::vector<float> history = profiler.frame_history();
    const RenderStats& stats = session_->engine().renderer().stats();
    ImGui::Text("%.2f ms    %.0f frames per second    %d draw calls    %d sprites    %d culled", frame.milliseconds,
                profiler.average_fps(), stats.draw_calls, stats.sprites, stats.culled);
    ImGui::SetItemTooltip("The numbers include the editor itself.");
    const float highest = history.empty() ? 0.0f : *std::max_element(history.begin(), history.end());
    ImGui::PlotLines("##history", history.data(), static_cast<int>(history.size()), 0,
                     std::format("highest: {:.1f} ms", highest).c_str(), 0.0f, std::max(highest, 1000.0f / 60.0f),
                     {-1.0f, ImGui::GetFontSize() * 3.5f});
    constexpr ImGuiTableFlags kFlags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg;
    if (ImGui::BeginTable("##scopes", 4, kFlags)) {
        ImGui::TableSetupColumn("Part of the frame", ImGuiTableColumnFlags_WidthStretch, 0.5f);
        ImGui::TableSetupColumn("ms", ImGuiTableColumnFlags_WidthStretch, 0.15f);
        ImGui::TableSetupColumn("Calls", ImGuiTableColumnFlags_WidthStretch, 0.1f);
        ImGui::TableSetupColumn("Share", ImGuiTableColumnFlags_WidthStretch, 0.25f);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (const ProfileEntry& entry : frame.entries) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%*s%s", entry.depth * 4, "", entry.name.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%.3f", entry.milliseconds);
            ImGui::TableNextColumn();
            ImGui::Text("%d", entry.calls);
            ImGui::TableNextColumn();
            const double share = frame.milliseconds > 0.0 ? entry.milliseconds / frame.milliseconds : 0.0;
            ImGui::ProgressBar(static_cast<float>(share), {-1.0f, ImGui::GetTextLineHeight()}, "");
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

}  // namespace maze::editor

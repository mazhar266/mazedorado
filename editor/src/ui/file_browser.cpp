#include "ui/file_browser.hpp"

#include <SDL3/SDL_filesystem.h>
#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <system_error>

#include "model/project_files.hpp"

namespace fs = std::filesystem;

namespace maze::editor {

fs::path home_dir() {
    const char* home = SDL_GetUserFolder(SDL_FOLDER_HOME);
    if (home) return path_from_utf8(home);
    std::error_code error;
    return fs::current_path(error);
}

void FileBrowser::open(Mode mode, const fs::path& start, Dimension dimension) {
    dimension_ = dimension;
    mode_ = mode;
    used_enter_ = false;
    std::error_code error;
    go(fs::is_directory(start, error) ? start : home_dir());
}

void FileBrowser::go(const fs::path& folder) {
    std::error_code error;
    fs::path target = fs::absolute(folder, error).lexically_normal();
    if (!target.has_filename() && target != target.root_path()) target = target.parent_path();  // no '/' at the end
    folder_text_ = path_to_utf8(target);
    selected_.clear();
    std::vector<Entry> entries;
    fs::directory_iterator it(target, fs::directory_options::skip_permission_denied, error);
    if (error) {
        error_ = "This folder cannot be opened.";
        return;
    }
    error_.clear();
    folder_ = target;
    for (const fs::directory_iterator end; it != end; it.increment(error)) {
        if (error) break;
        Entry entry;
        entry.path = it->path();
        entry.name = path_to_utf8(entry.path.filename());
        if (entry.name.empty() || entry.name[0] == '.') continue;
        std::error_code ignored;
        entry.folder = it->is_directory(ignored);
        if (!entry.folder && mode_ == Mode::Folder) continue;
        entry.project = entry.folder && is_project(entry.path);
        entry.usable = !entry.folder && asset_type_for(entry.path, dimension_).has_value();
        entries.push_back(std::move(entry));
    }
    std::sort(entries.begin(), entries.end(),
              [](const Entry& a, const Entry& b) { return a.folder != b.folder ? a.folder : a.name < b.name; });
    entries_ = std::move(entries);
}

void FileBrowser::draw(float height) {
    activated_ = false;
    used_enter_ = false;
    fs::path next;
    if (ImGui::Button("Up")) next = folder_.parent_path();
    ImGui::SameLine();
    if (ImGui::Button("Home")) next = home_dir();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputText("##folder", &folder_text_, ImGuiInputTextFlags_EnterReturnsTrue)) {
        next = path_from_utf8(folder_text_);
        used_enter_ = true;
    }
    if (!error_.empty()) ImGui::TextColored({1.0f, 0.6f, 0.5f, 1.0f}, "%s", error_.c_str());

    if (ImGui::BeginChild("##files", {0.0f, height}, ImGuiChildFlags_Borders)) {
        for (const Entry& entry : entries_) {
            ImGui::PushID(entry.name.c_str());
            const bool selected = std::find(selected_.begin(), selected_.end(), entry.path) != selected_.end();
            const std::string label = entry.folder ? entry.name + "/" : entry.name;
            ImGui::BeginDisabled(!entry.folder && !entry.usable);
            if (ImGui::Selectable(label.c_str(), selected, ImGuiSelectableFlags_AllowDoubleClick)) {
                const bool twice = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
                if (entry.folder) {
                    if (twice) {
                        next = entry.path;
                        activated_ = entry.project && mode_ == Mode::Folder;
                    }
                } else {
                    if (!ImGui::GetIO().KeyCtrl) selected_.clear();
                    if (selected && ImGui::GetIO().KeyCtrl)
                        std::erase(selected_, entry.path);
                    else
                        selected_.push_back(entry.path);
                    activated_ = twice;
                }
            }
            if (entry.project) {
                ImGui::SameLine();
                ImGui::TextDisabled("(project)");
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        if (entries_.empty()) ImGui::TextDisabled("Empty folder");
    }
    ImGui::EndChild();
    if (!next.empty()) go(next);
}

}  // namespace maze::editor

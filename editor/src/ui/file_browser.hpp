#pragma once
// A small list of folders and files, drawn inside a dialog.
#include <filesystem>
#include <string>
#include <vector>

#include "maze/ecs/component_registry.hpp"

namespace maze::editor {

class FileBrowser {
public:
    enum class Mode { Folder, Files };

    // `dimension`: of the project that the files are for.
    void open(Mode mode, const std::filesystem::path& start, Dimension dimension = Dimension::Two);
    void draw(float height);

    const std::filesystem::path& folder() const { return folder_; }
    const std::vector<std::filesystem::path>& selected() const { return selected_; }  // files
    bool activated() const { return activated_; }  // a file or project folder was double clicked in this frame
    // Enter went to the folder field in this frame, so it must not confirm the dialog.
    bool used_enter() const { return used_enter_; }

private:
    struct Entry {
        std::filesystem::path path;
        std::string name;
        bool folder = false;
        bool project = false;
        bool usable = false;
    };
    void go(const std::filesystem::path& folder);

    Mode mode_ = Mode::Folder;
    Dimension dimension_ = Dimension::Two;
    std::filesystem::path folder_;
    std::string folder_text_;
    std::string error_;
    std::vector<Entry> entries_;
    std::vector<std::filesystem::path> selected_;
    bool activated_ = false;
    bool used_enter_ = false;
};

std::filesystem::path home_dir();

}  // namespace maze::editor

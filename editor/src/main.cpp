// maze_editor: makes and changes projects. See docs/editor.md.
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <string>
#include <vector>

#include "maze/platform/console.hpp"
#include "ui/app.hpp"

int main(int argc, char** argv) {
    const maze::Utf8Console console;
    const std::vector<std::string> arguments(argv + 1, argv + argc);
    for (const std::string& argument : arguments) {
        if (argument == "--help" || argument == "-h") {
            std::fputs(maze::editor::usage().c_str(), stdout);
            return 0;
        }
    }
    maze::Result<maze::editor::AppOptions> options = maze::editor::parse_options(arguments);
    if (!options) {
        std::fprintf(stderr, "%s\n\n%s", options.error().c_str(), maze::editor::usage().c_str());
        return 2;
    }
    return maze::editor::App(options.value()).run();
}

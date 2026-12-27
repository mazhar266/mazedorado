// Gives main its arguments as UTF-8 on Windows too.
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <exception>

#include "maze/platform/console.hpp"
#include "maze/runtime/player.hpp"

int main(int argc, char** argv) {
    maze::close_own_console();
    const maze::Utf8Console console;
    try {
        return maze::run_player({argv + (argc > 0 ? 1 : 0), argv + argc});
    } catch (const std::exception& e) {
        std::fprintf(stderr, "maze_player: unexpected error: %s\n", e.what());
    } catch (...) { std::fputs("maze_player: unexpected error\n", stderr); }
    return 1;
}

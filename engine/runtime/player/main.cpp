#include "maze/runtime/player.hpp"

int main(int argc, char** argv) { return maze::run_player({argv + (argc > 0 ? 1 : 0), argv + argc}); }

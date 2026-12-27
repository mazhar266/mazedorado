#include "maze/platform/console.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace maze {

#ifdef _WIN32
Utf8Console::Utf8Console() {
    const unsigned current = GetConsoleOutputCP();
    if (current != 0 && current != CP_UTF8 && SetConsoleOutputCP(CP_UTF8)) previous_ = current;
}

Utf8Console::~Utf8Console() {
    if (previous_ != 0) SetConsoleOutputCP(previous_);
}

void close_own_console() {
    DWORD processes[2];
    if (GetConsoleProcessList(processes, 2) == 1) FreeConsole();
}
#else
Utf8Console::Utf8Console() = default;
Utf8Console::~Utf8Console() { static_cast<void>(previous_); }

void close_own_console() {}
#endif

}  // namespace maze

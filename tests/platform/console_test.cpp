#include "maze/platform/console.hpp"

#include <doctest/doctest.h>

#ifdef _WIN32
#include <windows.h>

TEST_CASE("the console shows UTF-8 and gets its old setting back") {
    const unsigned before = GetConsoleOutputCP();
    {
        const maze::Utf8Console console;
        if (before != 0) CHECK(GetConsoleOutputCP() == CP_UTF8);
    }
    CHECK(GetConsoleOutputCP() == before);
}

TEST_CASE("the console of another program stays") {
    const HWND before = GetConsoleWindow();
    DWORD processes[2];
    if (GetConsoleProcessList(processes, 2) == 1) return;  // started by itself
    maze::close_own_console();
    CHECK(GetConsoleWindow() == before);
}
#else
TEST_CASE("the console setting is only for Windows") {
    const maze::Utf8Console console;  // does nothing
    maze::close_own_console();
}
#endif

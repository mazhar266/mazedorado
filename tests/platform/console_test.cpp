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
#else
TEST_CASE("the console setting is only for Windows") {
    const maze::Utf8Console console;  // does nothing
}
#endif

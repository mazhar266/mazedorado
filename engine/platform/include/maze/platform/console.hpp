#pragma once

namespace maze {

// Makes the Windows console show the program's text as UTF-8, and puts the old setting back when destroyed: the
// console belongs to the shell, which goes on after the program. Make one at the start of main.
// Does nothing on other systems, and when there is no console.
class Utf8Console {
public:
    Utf8Console();
    ~Utf8Console();
    Utf8Console(const Utf8Console&) = delete;
    Utf8Console& operator=(const Utf8Console&) = delete;

private:
    unsigned previous_ = 0;   // 0: nothing to put back
};

// On Windows, a double click on a program for the console opens an empty console window beside it. This closes it, if no
// other program uses it: output to a terminal stays. Call it first in main. Does nothing on other systems.
void close_own_console();

}  // namespace maze

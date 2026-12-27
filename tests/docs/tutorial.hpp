#pragma once
// Makes the game of a tutorial from its text, the way a reader does, step by step.
//
// A code block with the language json or lua is a whole file; its name, such as `my-game/project.json`, is the last one
// in the text above the block. A comment above the block says when it is a part of a file that exists already:
//   <!-- append: <file> -->                      to the end of the last list in the file, after a comma
//   <!-- insert: <file> | <text> -->             above the first line with this text, as deep as that line
//   <!-- replace: <file> | <text> -->            instead of the first line with this text
//   <!-- replace: <file> | <text> | <end> -->    instead of all lines from there to the first one with <end>
// A line that names `samples/<file>` and then `my-game/<file>` copies that file.
#include <functional>
#include <string>

#include "maze/core/result.hpp"

namespace maze::docs {

struct Tutorial {
    std::string text;  // Markdown
    std::string game;  // name of the folder of the game, such as my-game
    std::string samples;  // the folder samples
    std::string output;  // an empty folder; the game is made in it
};

// Calls `done` with the heading of each step that wrote something, when the game is like at the end of it. A mistake,
// such as a block that says nowhere where it belongs, is an error with its line.
Result<void> build_tutorial(const Tutorial& tutorial, const std::function<void(const std::string& step)>& done);

// Links in a Markdown file that lead nowhere, one per line of the result: files that do not exist, and headings that
// the other file does not have.
std::string dead_links(const std::string& file);

}  // namespace maze::docs

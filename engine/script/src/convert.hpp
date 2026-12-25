#pragma once
// Conversion between Lua values and JSON.
#include <string>
#include <string_view>

#include "host.hpp"

namespace maze {
struct ComponentInfo;
}

namespace maze::script {

bool is_valid_utf8(std::string_view text);
// A copy with U+FFFD in the place of invalid bytes.
std::string to_valid_utf8(std::string_view text);

// Tables with the keys 1 to n become arrays, tables with string keys objects. Anything else throws Failure with
// a message that starts with `path`, such as "data.player".
Json to_json(Host& host, lua_State* L, int index, const std::string& path);

// The same for the fields of a component: knows which empty tables are lists, and turns 2.0 into 2 where the
// field needs whole numbers. Unknown fields are left for ComponentRegistry to report.
Json fields_to_json(Host& host, lua_State* L, int index, const ComponentInfo& info, const std::string& path);

// A table by component name, each with its fields.
Json components_to_json(Host& host, lua_State* L, int index, const std::string& path);

// Pushes one value. Throws Failure if it is nested too deeply.
void push_json(lua_State* L, const Json& value, int depth = 0);

// Pushes a copy of the table at `index`, including the tables inside it.
void push_copy(lua_State* L, int index, int depth = 0);

}  // namespace maze::script

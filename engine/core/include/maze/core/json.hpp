#pragma once
// The JSON type used by every module, and the JSON form of the math types.
// from_json throws nlohmann exceptions; code that reads files catches them and returns a Result.
#include <nlohmann/json.hpp>

#include <string>
#include <string_view>

#include "maze/core/math.hpp"
#include "maze/core/result.hpp"

namespace maze {

using Json = nlohmann::json;

// parse_json refuses files that are nested deeper, because they would overflow the stack later.
inline constexpr int kMaxJsonDepth = 200;

// Never throws. `source` is the file name used in the error, which includes line and column.
Result<Json> parse_json(std::string_view text, std::string_view source);

// For files that people read: two spaces of indentation, short lists and objects on one line, ends with a newline.
std::string format_json(const Json& j);
// The double with the fewest digits that is the same float again. Writes 0.1f as 0.1, not 0.10000000149011612.
double shortest_double(float value);

void to_json(Json& j, const Vec2& v);   // [x, y]
void from_json(const Json& j, Vec2& v);
// Written as [x, y, z]. Reads [x, y, z]; [x, y] leaves z unchanged; a single number sets only z,
// so a 2D rotation can be written as "rotation": 90.
void to_json(Json& j, const Vec3& v);
void from_json(const Json& j, Vec3& v);
void to_json(Json& j, const Rect& r);   // [x, y, w, h]
void from_json(const Json& j, Rect& r);
void to_json(Json& j, const Color& c);  // [r, g, b, a], integers 0-255; a may be left out when reading
void from_json(const Json& j, Color& c);

}  // namespace maze

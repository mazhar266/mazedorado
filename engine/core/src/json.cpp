#include "maze/core/json.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <format>
#include <utility>

namespace maze {
namespace {

float read_number(const Json& j) {
    if (!j.is_number()) throw Json::type_error::create(302, std::string("expected a number, got ") + j.type_name(), &j);
    return j.get<float>();
}

void check_array(const Json& j, std::size_t min, std::size_t max, const char* what) {
    if (j.is_array() && j.size() >= min && j.size() <= max) return;
    throw Json::type_error::create(302, std::string("expected ") + what, &j);
}

bool is_scalar(const Json& j) { return !j.is_structured() || j.empty(); }

// Never throws: bytes that are not UTF-8 are replaced.
std::string dump(const Json& j) { return j.dump(-1, ' ', false, Json::error_handler_t::replace); }

// Scalars, and arrays and objects of scalars, on one line.
bool write_inline(const Json& j, std::string& out) {
    if (is_scalar(j)) {
        out += dump(j);
        return true;
    }
    for (const Json& child : j)
        if (!is_scalar(child)) return false;
    bool first = true;
    if (j.is_array()) {
        out += '[';
        for (const Json& child : j) {
            if (!std::exchange(first, false)) out += ", ";
            out += dump(child);
        }
        out += ']';
    } else {
        out += "{ ";
        for (const auto& [key, child] : j.items()) {
            if (!std::exchange(first, false)) out += ", ";
            out += dump(Json(key)) + ": " + dump(child);
        }
        out += " }";
    }
    return true;
}

void write_pretty(const Json& j, std::size_t indent, std::size_t used, std::string& out) {
    constexpr std::size_t kLineLength = 100;
    std::string line;
    if (write_inline(j, line) && (is_scalar(j) || used + line.size() <= kLineLength)) {
        out += line;
        return;
    }
    const std::string space(indent + 2, ' ');
    const bool array = j.is_array();
    out += array ? "[" : "{";
    bool first = true;
    for (const auto& [key, child] : j.items()) {
        out += std::exchange(first, false) ? "\n" : ",\n";
        out += space;
        const std::string prefix = array ? std::string() : dump(Json(key)) + ": ";
        out += prefix;
        write_pretty(child, indent + 2, space.size() + prefix.size(), out);
    }
    out += '\n';
    out.append(indent, ' ');
    out += array ? ']' : '}';
}

std::string at_position(std::string_view source, std::string_view text, std::size_t position) {
    const std::string_view before = text.substr(0, position);
    const auto line = 1 + std::count(before.begin(), before.end(), '\n');
    const auto line_start = before.rfind('\n');
    const auto column = position - (line_start == std::string_view::npos ? 0 : line_start + 1) + 1;
    return std::format("{}:{}:{}", source, line, column);
}

// Position of the bracket that goes deeper than kMaxJsonDepth, or npos.
std::size_t find_too_deep(std::string_view text) {
    int depth = 0;
    bool in_string = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (in_string) {
            if (c == '\\')
                ++i;
            else if (c == '"')
                in_string = false;
        } else if (c == '"') {
            in_string = true;
        } else if (c == '[' || c == '{') {
            if (++depth > kMaxJsonDepth) return i;
        } else if (c == ']' || c == '}') {
            --depth;
        }
    }
    return std::string_view::npos;
}

}  // namespace

Result<Json> parse_json(std::string_view text, std::string_view source) {
    // Before parsing: code that copies, compares or writes JSON calls itself for each level.
    if (const std::size_t position = find_too_deep(text); position != std::string_view::npos) {
        return Error{std::format("{}: lists and objects are nested more than {} levels deep",
                                 at_position(source, text, position), kMaxJsonDepth)};
    }
    try {
        return Json::parse(text);
    } catch (const Json::parse_error& e) {
        // The library's text is "[json.exception...] parse error at line 1, column 2: details".
        std::string_view details = e.what();
        if (auto end = details.find("] "); end != std::string_view::npos) details.remove_prefix(end + 2);
        if (auto column = details.find("column "); column != std::string_view::npos) {
            if (auto colon = details.find(": ", column); colon != std::string_view::npos)
                details.remove_prefix(colon + 2);
        }
        const std::size_t position = std::min(e.byte > 0 ? e.byte - 1 : 0, text.size());
        return Error{std::format("{}: {}", at_position(source, text, position), details)};
    } catch (const std::exception& e) { return Error{std::format("{}: {}", source, e.what())}; }
}

std::string format_json(const Json& j) {
    std::string out;
    write_pretty(j, 0, 0, out);
    out += '\n';
    return out;
}

double shortest_double(float value) {
    // Whole numbers of this size are exact in both types.
    if (value == std::trunc(value) || !std::isfinite(value)) return value;
    char text[64];
    const auto end = std::to_chars(text, text + sizeof text - 1, value).ptr;
    *end = '\0';
    char* parsed = nullptr;
    const double result = std::strtod(text, &parsed);
    return parsed == end ? result : value;  // a locale with a decimal comma stops at the point
}

void to_json(Json& j, const Vec2& v) { j = Json::array({shortest_double(v.x), shortest_double(v.y)}); }

void from_json(const Json& j, Vec2& v) {
    check_array(j, 2, 2, "[x, y]");
    v = {read_number(j[0]), read_number(j[1])};
}

void to_json(Json& j, const Vec3& v) {
    j = Json::array({shortest_double(v.x), shortest_double(v.y), shortest_double(v.z)});
}

void from_json(const Json& j, Vec3& v) {
    if (j.is_number()) {
        v.z = j.get<float>();
        return;
    }
    check_array(j, 2, 3, "[x, y, z], [x, y] or a number");
    v = {read_number(j[0]), read_number(j[1]), j.size() == 3 ? read_number(j[2]) : v.z};
}

void to_json(Json& j, const Rect& r) {
    j = Json::array({shortest_double(r.x), shortest_double(r.y), shortest_double(r.w), shortest_double(r.h)});
}

void from_json(const Json& j, Rect& r) {
    check_array(j, 4, 4, "[x, y, width, height]");
    r = {read_number(j[0]), read_number(j[1]), read_number(j[2]), read_number(j[3])};
}

void to_json(Json& j, const Color& c) { j = Json::array({int{c.r}, int{c.g}, int{c.b}, int{c.a}}); }

void from_json(const Json& j, Color& c) {
    check_array(j, 3, 4, "[r, g, b] or [r, g, b, a]");
    std::uint8_t parts[4] = {0, 0, 0, 255};
    for (std::size_t i = 0; i < j.size(); ++i) {
        const double value = j[i].is_number() ? j[i].get<double>() : -1.0;
        if (!(value >= 0.0 && value <= 255.0) || value != std::floor(value))
            throw Json::other_error::create(501, "color values must be integers from 0 to 255", &j);
        parts[i] = static_cast<std::uint8_t>(value);
    }
    c = {parts[0], parts[1], parts[2], parts[3]};
}

}  // namespace maze

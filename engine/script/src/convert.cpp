#include "convert.hpp"

#include <algorithm>
#include <cmath>

#include "maze/ecs/component_registry.hpp"

namespace maze::script {
namespace {

constexpr int kMaxDepth = 100;

std::string text_at(lua_State* L, int index, const std::string& path) {
    std::size_t size = 0;
    const char* data = lua_tolstring(L, index, &size);
    if (!is_valid_utf8({data, size})) throw Failure(path + " is not valid UTF-8 text");
    return {data, size};
}

struct Converter {
    Host& host;
    lua_State* L;
    bool whole_numbers;                 // write 2.0 as 2
    std::vector<const void*> parents;   // tables around the current one

    Json value(int index, const std::string& path) {
        host.check_time();
        switch (lua_type(L, index)) {
        case LUA_TBOOLEAN: return lua_toboolean(L, index) != 0;
        case LUA_TSTRING: return text_at(L, index, path);
        case LUA_TNUMBER: return number(index, path);
        case LUA_TTABLE: return table(index, path);
        default:
            throw Failure(path + " is " + type_name(L, index) + ", allowed are numbers, strings, booleans and tables");
        }
    }

    Json number(int index, const std::string& path) const {
        if (lua_isinteger(L, index) != 0) return static_cast<std::int64_t>(lua_tointeger(L, index));
        const double v = lua_tonumber(L, index);
        if (!std::isfinite(v)) throw Failure(path + " is not a finite number");
        if (whole_numbers && v == std::floor(v) && std::abs(v) < 1e15) return static_cast<std::int64_t>(v);
        return v;
    }

    Json table(int index, const std::string& path) {
        index = lua_absindex(L, index);
        const void* identity = lua_topointer(L, index);
        if (std::find(parents.begin(), parents.end(), identity) != parents.end()) {
            throw Failure(path + " is a table that contains itself");
        }
        if (parents.size() >= kMaxDepth) throw Failure(path + " is nested too deeply");
        if (lua_checkstack(L, 10) == 0) throw Failure("not enough memory");
        parents.push_back(identity);

        lua_Integer count = 0;
        bool strings = false;
        bool integers = false;
        lua_pushnil(L);
        while (lua_next(L, index) != 0) {
            ++count;
            if (lua_type(L, -2) == LUA_TSTRING) {
                strings = true;
            } else if (lua_isinteger(L, -2) != 0) {
                integers = true;
            } else {
                throw Failure(path + " has a key that is " + type_name(L, -2) + ", keys must be strings or 1 to n");
            }
            lua_pop(L, 1);
        }
        if (strings && integers) throw Failure(path + " mixes string keys and numbers as keys");

        Json result = integers ? Json::array() : Json::object();
        if (integers) {
            for (lua_Integer i = 1; i <= count; ++i) {
                if (lua_rawgeti(L, index, i) == LUA_TNIL) {
                    throw Failure(path + " is not a list with the keys 1 to n: key " + std::to_string(i) +
                                  " is missing");
                }
                result.push_back(value(-1, path + "[" + std::to_string(i) + "]"));
                lua_pop(L, 1);
            }
        } else {
            lua_pushnil(L);
            while (lua_next(L, index) != 0) {
                std::string key = text_at(L, -2, "a key of " + path);
                Json v = value(-1, path + "." + key);
                result[std::move(key)] = std::move(v);
                lua_pop(L, 1);
            }
        }
        parents.pop_back();
        return result;
    }
};

bool is_list(FieldType type) {
    switch (type) {
    case FieldType::Vec2:
    case FieldType::Vec3:
    case FieldType::Rect:
    case FieldType::Color:
    case FieldType::StringList: return true;
    default: return false;
    }
}

// Length of the valid character at `i`, or 0.
std::size_t character_length(std::string_view s, std::size_t i) {
    const auto byte = [&](std::size_t at) { return static_cast<unsigned char>(s[at]); };
    const unsigned char first = byte(i);
    if (first < 0x80) return 1;
    const std::size_t extra = (first >> 5) == 6 ? 1 : (first >> 4) == 14 ? 2 : (first >> 3) == 30 ? 3 : 0;
    if (extra == 0 || i + extra >= s.size()) return 0;
    unsigned code = first & (0x3Fu >> extra);
    for (std::size_t k = 1; k <= extra; ++k) {
        if ((byte(i + k) & 0xC0) != 0x80) return 0;
        code = (code << 6) | (byte(i + k) & 0x3Fu);
    }
    constexpr unsigned kSmallest[] = {0, 0x80, 0x800, 0x10000};
    if (code < kSmallest[extra] || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) return 0;
    return extra + 1;
}

}  // namespace

bool is_valid_utf8(std::string_view text) {
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t length = character_length(text, i);
        if (length == 0) return false;
        i += length;
    }
    return true;
}

std::string to_valid_utf8(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t length = character_length(text, i);
        if (length == 0) {
            result += "\xEF\xBF\xBD";
            ++i;
        } else {
            result += text.substr(i, length);
            i += length;
        }
    }
    return result;
}

Json to_json(Host& host, lua_State* L, int index, const std::string& path) {
    return Converter{host, L, false, {}}.value(index, path);
}

Json fields_to_json(Host& host, lua_State* L, int index, const ComponentInfo& info, const std::string& path) {
    index = lua_absindex(L, index);
    Json result = Json::object();
    lua_pushnil(L);
    while (lua_next(L, index) != 0) {
        if (lua_type(L, -2) != LUA_TSTRING) throw Failure(path + " must have field names as keys");
        std::string key = text_at(L, -2, "a key of " + path);
        const FieldInfo* field = info.find_field(key);
        const bool exact = field != nullptr && field->type == FieldType::Json;
        Json v = Converter{host, L, !exact, {}}.value(-1, path + "." + key);
        if (field != nullptr && is_list(field->type) && v.is_object() && v.empty()) v = Json::array();
        result[std::move(key)] = std::move(v);
        lua_pop(L, 1);
    }
    return result;
}

Json components_to_json(Host& host, lua_State* L, int index, const std::string& path) {
    index = lua_absindex(L, index);
    Json result = Json::object();
    lua_pushnil(L);
    while (lua_next(L, index) != 0) {
        if (lua_type(L, -2) != LUA_TSTRING) throw Failure(path + " must have component names as keys");
        const std::string key = text_at(L, -2, "a key of " + path);
        const ComponentInfo* info = host.services.components.find(key);
        if (info == nullptr) throw Failure("there is no component \"" + key + "\"");
        if (!lua_istable(L, -1)) throw Failure(path + "." + key + " must be a table, got " + type_name(L, -1));
        result[key] = fields_to_json(host, L, -1, *info, path + "." + key);
        lua_pop(L, 1);
    }
    return result;
}

void push_json(lua_State* L, const Json& value, int depth) {
    if (depth > kMaxDepth) throw Failure("the data is nested too deeply");
    if (lua_checkstack(L, 10) == 0) throw Failure("not enough memory");
    switch (value.type()) {
    case Json::value_t::boolean: lua_pushboolean(L, value.get<bool>() ? 1 : 0); break;
    case Json::value_t::number_integer: lua_pushinteger(L, value.get<lua_Integer>()); break;
    case Json::value_t::number_unsigned:
        if (value.get<std::uint64_t>() <= static_cast<std::uint64_t>(LUA_MAXINTEGER)) {
            lua_pushinteger(L, value.get<lua_Integer>());
        } else {
            lua_pushnumber(L, value.get<double>());
        }
        break;
    case Json::value_t::number_float: lua_pushnumber(L, value.get<double>()); break;
    case Json::value_t::string: {
        const auto& text = value.get_ref<const std::string&>();
        lua_pushlstring(L, text.data(), text.size());
        break;
    }
    case Json::value_t::array: {
        lua_createtable(L, static_cast<int>(value.size()), 0);
        lua_Integer i = 0;
        for (const Json& item : value) {
            push_json(L, item, depth + 1);
            lua_rawseti(L, -2, ++i);
        }
        break;
    }
    case Json::value_t::object:
        lua_createtable(L, 0, static_cast<int>(value.size()));
        for (const auto& [key, item] : value.items()) {
            lua_pushlstring(L, key.data(), key.size());
            push_json(L, item, depth + 1);
            lua_rawset(L, -3);
        }
        break;
    default: lua_pushnil(L); break;
    }
}

void push_copy(lua_State* L, int index, int depth) {
    if (depth > kMaxDepth) throw Failure("a table is nested too deeply or contains itself");
    if (lua_checkstack(L, 10) == 0) throw Failure("not enough memory");
    index = lua_absindex(L, index);
    lua_newtable(L);
    lua_pushnil(L);
    while (lua_next(L, index) != 0) {
        lua_pushvalue(L, -2);
        if (lua_istable(L, -2)) {
            push_copy(L, -2, depth + 1);
        } else {
            lua_pushvalue(L, -2);
        }
        lua_rawset(L, -5);
        lua_pop(L, 1);
    }
}

}  // namespace maze::script

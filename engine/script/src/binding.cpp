// Calling C++ functions from Lua: argument checks and the way from exceptions to Lua errors.
#include <cmath>
#include <cstring>
#include <limits>

#include "convert.hpp"

namespace maze::script {
namespace {

constexpr const char* kEntityType = "Entity";

constexpr int kError = -1;

// Runs a binding. After an error the message is on top of the stack. No C++ object is alive when it returns.
int run_binding(lua_State* L, const Binding& binding) {
    Host& host = Host::of(L);
    lua_State* previous = host.L;
    host.L = L;
    int result = kError;
    try {
        Args args(host, L, binding.name);
        result = binding.function(args);
        if (host.timed_out()) throw Failure(host.timeout_message());
    } catch (const std::exception& e) {
        result = kError;
        lua_checkstack(L, 5);
        luaL_where(L, 1);
        lua_pushstring(L, e.what());
        lua_concat(L, 2);
    }
    host.L = previous;
    return result;
}

int call_binding(lua_State* L) {
    const auto* binding = static_cast<const Binding*>(lua_touserdata(L, lua_upvalueindex(1)));
    const int result = run_binding(L, *binding);
    if (result == kError) return lua_error(L);
    if (result == Args::kTailCall) {
        lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
        return lua_gettop(L);
    }
    return result;
}

}  // namespace

void push_binding(lua_State* L, const Binding& binding) {
    lua_pushlightuserdata(L, const_cast<Binding*>(&binding));
    lua_pushcclosure(L, call_binding, 1);
}

void add_bindings(sol::table& target, std::span<const Binding> bindings) {
    lua_State* L = target.lua_state();
    target.push(L);
    for (const Binding& binding : bindings) {
        push_binding(L, binding);
        const std::string_view name = binding.name;
        lua_setfield(L, -2, binding.name + name.find_last_of(".:") + 1);
    }
    lua_pop(L, 1);
}

void set_field(lua_State* L, const char* key, float value) {
    lua_pushnumber(L, static_cast<double>(value));
    lua_setfield(L, -2, key);
}

const Entity* to_entity(lua_State* L, int index) {
    return static_cast<const Entity*>(luaL_testudata(L, index, kEntityType));
}

std::string type_name(lua_State* L, int index) {
    if (to_entity(L, index) != nullptr) return "an entity";
    const int type = lua_type(L, index);
    if (type == LUA_TNONE) return "nothing";
    if (type == LUA_TNIL) return "nil";
    return std::string("a ") + lua_typename(L, type);
}

void Args::fail(const std::string& problem) const { throw Failure(std::string(name) + ": " + problem); }

void Args::need_3d() const {
    if (!host.in_3d()) fail("works only in 3D scenes");
}

void Args::need_2d(const std::string& instead) const {
    if (host.in_3d()) fail("works only in 2D scenes, " + instead);
}

void Args::bad(int i, const char* argument, const std::string& expected) const {
    // The entity before the colon is not counted as an argument.
    const int number = std::strchr(name, ':') != nullptr ? i - 1 : i;
    fail("argument " + std::to_string(number) + " (" + argument + ") must be " + expected + ", got " + type_name(L, i));
}

double Args::real(int i, const char* argument) const {
    if (lua_type(L, i) != LUA_TNUMBER) bad(i, argument, "a number");
    return lua_tonumber(L, i);
}

double Args::finite(int i, const char* argument) const {
    const double value = real(i, argument);
    if (!std::isfinite(value)) {
        fail("argument " + std::string(argument) + " must be a finite number, got " + std::to_string(value));
    }
    return value;
}

float Args::number(int i, const char* argument) const {
    const double value = finite(i, argument);
    if (std::abs(value) > static_cast<double>(std::numeric_limits<float>::max())) {
        fail("argument " + std::string(argument) + " is too large");
    }
    return static_cast<float>(value);
}

bool Args::boolean(int i, const char* argument) const {
    if (!lua_isboolean(L, i)) bad(i, argument, "true or false");
    return lua_toboolean(L, i) != 0;
}

std::string_view Args::text(int i, const char* argument) const {
    if (lua_type(L, i) != LUA_TSTRING) bad(i, argument, "a string");
    std::size_t size = 0;
    const char* data = lua_tolstring(L, i, &size);
    if (!is_valid_utf8({data, size})) fail("argument " + std::string(argument) + " is not valid UTF-8 text");
    return {data, size};
}

std::int64_t Args::integer(int i, const char* argument, const char* expected) const {
    if (lua_isinteger(L, i) == 0) bad(i, argument, expected);
    return lua_tointeger(L, i);
}

std::int64_t Args::whole_number(int i, const char* argument) const {
    int exact = 0;
    const lua_Integer value = lua_type(L, i) == LUA_TNUMBER ? lua_tointegerx(L, i, &exact) : 0;
    if (exact == 0) bad(i, argument, "a whole number");
    return value;
}

void Args::table(int i, const char* argument) const {
    if (!lua_istable(L, i)) bad(i, argument, "a table");
}

void Args::function(int i, const char* argument) const {
    if (!lua_isfunction(L, i)) bad(i, argument, "a function");
}

Entity Args::any_entity(int i, const char* argument) const {
    const Entity* e = to_entity(L, i);
    if (e == nullptr) bad(i, argument, "an entity");
    return *e;
}

Entity Args::entity(int i, const char* argument) const {
    const Entity e = any_entity(i, argument);
    if (!host.alive(e)) fail("argument " + std::string(argument) + " is an entity that was destroyed");
    return e;
}

AssetId Args::asset(int i, const char* argument, std::string_view type) const {
    const std::string_view id = text(i, argument);
    if (!AssetId::is_valid_text(id)) {
        fail("\"" + std::string(id) + "\" is not a valid asset ID (allowed: a-z 0-9 _ - . /)");
    }
    const AssetId asset(id);
    const AssetInfo* info = host.services.assets.info(asset);
    if (info == nullptr) fail("there is no asset \"" + std::string(id) + "\"");
    if (info->type != type) {
        fail("asset \"" + std::string(id) + "\" has the type " + info->type + ", expected " + std::string(type));
    }
    return asset;
}

Entity Args::self_or_destroyed() const {
    const Entity* e = to_entity(L, 1);
    if (e == nullptr) fail("must be called on an entity with a colon, as in " + std::string(name) + "()");
    return *e;
}

Entity Args::self() const {
    const Entity e = self_or_destroyed();
    if (!host.alive(e)) fail("the entity was destroyed");
    return e;
}

int Args::push(const std::vector<Entity>& list) const {
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (std::size_t i = 0; i < list.size(); ++i) {
        host.push_entity(L, list[i]);
        lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
    }
    return 1;
}

Options::Options(const Args& args, int index, const char* argument, std::span<const std::string_view> known)
    : args_(args), index_(index), argument_(argument), present_(!args.absent(index)) {
    if (!present_) return;
    args.table(index, argument);
    lua_State* L = args.L;
    lua_pushnil(L);
    while (lua_next(L, index_) != 0) {
        bool found = false;
        std::string key = type_name(L, -2);
        if (lua_type(L, -2) == LUA_TSTRING) {
            key = lua_tostring(L, -2);
            for (std::string_view k : known)
                found = found || k == key;
        }
        if (!found) {
            std::string message = "unknown key \"" + key + "\" in " + argument_ + ", allowed are:";
            for (std::string_view k : known)
                message += " " + std::string(k);
            args.fail(message);
        }
        lua_pop(L, 1);
    }
}

int Options::push(const char* key) const {
    lua_State* L = args_.L;
    if (!present_) {
        lua_pushnil(L);
        return LUA_TNIL;
    }
    lua_pushstring(L, key);
    return lua_rawget(L, index_);
}

void Options::bad(const char* key, const char* expected) const {
    args_.fail(std::string(argument_) + "." + key + " must be " + expected + ", got " + type_name(args_.L, -1));
}

bool Options::has(const char* key) const {
    const int type = push(key);
    lua_pop(args_.L, 1);
    return type != LUA_TNIL;
}

float Options::number(const char* key, float fallback) const {
    const int type = push(key);
    if (type != LUA_TNIL) {
        if (type != LUA_TNUMBER) bad(key, "a number");
        fallback = static_cast<float>(lua_tonumber(args_.L, -1));
        if (!std::isfinite(fallback)) bad(key, "a finite number");
    }
    lua_pop(args_.L, 1);
    return fallback;
}

bool Options::boolean(const char* key, bool fallback) const {
    const int type = push(key);
    if (type != LUA_TNIL) {
        if (type != LUA_TBOOLEAN) bad(key, "true or false");
        fallback = lua_toboolean(args_.L, -1) != 0;
    }
    lua_pop(args_.L, 1);
    return fallback;
}

std::string Options::text(const char* key) const {
    if (push(key) != LUA_TSTRING) bad(key, "a string");
    std::size_t size = 0;
    const char* data = lua_tolstring(args_.L, -1, &size);
    std::string result(data, size);
    if (!is_valid_utf8(result)) args_.fail(std::string(argument_) + "." + key + " is not valid UTF-8 text");
    lua_pop(args_.L, 1);
    return result;
}

std::vector<std::string> Options::text_list(const char* key) const {
    lua_State* L = args_.L;
    std::vector<std::string> result;
    const int type = push(key);
    if (type != LUA_TNIL) {
        if (type != LUA_TTABLE) bad(key, "a list of strings");
        const int list = lua_gettop(L);
        std::size_t keys = 0;
        lua_pushnil(L);
        while (lua_next(L, list) != 0) {
            ++keys;
            lua_pop(L, 1);
        }
        for (std::size_t i = 1; i <= keys; ++i) {
            if (lua_rawgeti(L, list, static_cast<lua_Integer>(i)) != LUA_TSTRING) {
                args_.fail(std::string(argument_) + "." + key + " must be a list of strings");
            }
            std::size_t size = 0;
            const char* data = lua_tolstring(L, -1, &size);
            result.emplace_back(data, size);
            if (!is_valid_utf8(result.back())) {
                args_.fail(std::string(argument_) + "." + key + " contains text that is not valid UTF-8");
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return result;
}

Entity Options::entity(const char* key) const {
    Entity result;
    if (push(key) != LUA_TNIL) {
        const Entity* e = to_entity(args_.L, -1);
        if (e == nullptr) bad(key, "an entity");
        result = *e;
    }
    lua_pop(args_.L, 1);
    return result;
}

bool Options::is_text(const char* key) const {
    const int type = push(key);
    lua_pop(args_.L, 1);
    return type == LUA_TSTRING;
}

void Options::push_table(const char* key) const {
    if (push(key) != LUA_TTABLE) bad(key, "a table");
}

}  // namespace maze::script

// The Lua libraries that scripts may use.
//
// The time limit works with a hook that Lua calls every few thousand instructions. Lua switches hooks off in
// three places, where an endless loop could not be stopped, so the functions that lead there are replaced:
//  - Finalizers (__gc). `setmetatable` refuses them.
//  - The message handler of `xpcall`, when the hook itself raised the error. It is skipped then.
//  - A coroutine that was stopped by the hook. Closing it would run __close functions without a hook, so it is
//    left to the garbage collector, which does not run them.
// `pcall`, `xpcall` and the coroutine functions also pass a time limit error on instead of catching it.
#include "host.hpp"

#include "maze/core/log.hpp"

namespace maze::script {
namespace {

constexpr int kHookInterval = 5000;   // instructions, well below a millisecond

// Its address is the registry key of a table with weak keys: the coroutines that the hook stopped.
const char kStoppedThreads = 0;

// `index` is the stack or upvalue index of the coroutine.
bool stopped_by_hook(lua_State* L, int index) {
    lua_pushvalue(L, index);
    lua_rawgetp(L, LUA_REGISTRYINDEX, &kStoppedThreads);
    lua_insert(L, -2);
    lua_rawget(L, -2);
    const bool stopped = lua_toboolean(L, -1) != 0;
    lua_pop(L, 2);
    return stopped;
}

int finish_pcall(lua_State* L, int status, lua_KContext extra) {
    if (status != LUA_OK && status != LUA_YIELD) {
        if (Host::of(L).timed_out()) return lua_error(L);
        lua_pushboolean(L, 0);
        lua_pushvalue(L, -2);
        return 2;
    }
    return lua_gettop(L) - static_cast<int>(extra);
}

int safe_pcall(lua_State* L) {
    luaL_checkany(L, 1);
    lua_pushboolean(L, 1);
    lua_insert(L, 1);
    const int status = lua_pcallk(L, lua_gettop(L) - 2, LUA_MULTRET, 0, 0, finish_pcall);
    return finish_pcall(L, status, 0);
}

// Upvalue 1 is the script's message handler.
int guarded_handler(lua_State* L) {
    if (Host::of(L).timed_out()) return 1;
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, 1);
    return 1;
}

int safe_xpcall(lua_State* L) {
    const int arguments = lua_gettop(L) - 2;
    luaL_checktype(L, 2, LUA_TFUNCTION);
    lua_pushvalue(L, 2);
    lua_pushcclosure(L, guarded_handler, 1);
    lua_replace(L, 2);
    lua_pushboolean(L, 1);
    lua_pushvalue(L, 1);
    lua_rotate(L, 3, 2);
    const int status = lua_pcallk(L, arguments, LUA_MULTRET, 2, 2, finish_pcall);
    return finish_pcall(L, status, 2);
}

int safe_setmetatable(lua_State* L) {
    const int type = lua_type(L, 2);
    luaL_checktype(L, 1, LUA_TTABLE);
    luaL_argexpected(L, type == LUA_TNIL || type == LUA_TTABLE, 2, "nil or table");
    if (luaL_getmetafield(L, 1, "__metatable") != LUA_TNIL) {
        return luaL_error(L, "cannot change a protected metatable");
    }
    if (type == LUA_TTABLE) {
        lua_pushliteral(L, "__gc");
        if (lua_rawget(L, 2) != LUA_TNIL) return luaL_error(L, "setmetatable: '__gc' is not available");
        lua_pop(L, 1);
    }
    lua_settop(L, 2);
    lua_setmetatable(L, 1);
    return 1;
}

// Returns the number of results on L, or -1 with an error message on L.
int resume(lua_State* L, lua_State* co, int arguments) {
    if (lua_checkstack(co, arguments) == 0) {
        lua_pushliteral(L, "too many arguments to resume");
        return -1;
    }
    lua_xmove(L, co, arguments);
    int results = 0;
    const int status = lua_resume(co, L, arguments, &results);
    if (status == LUA_OK || status == LUA_YIELD) {
        if (lua_checkstack(L, results + 1) == 0) {
            lua_pop(co, results);
            lua_pushliteral(L, "too many results to resume");
            return -1;
        }
        lua_xmove(co, L, results);
        return results;
    }
    lua_xmove(co, L, 1);
    if (Host::of(L).timed_out()) lua_error(L);
    return -1;
}

lua_State* check_coroutine(lua_State* L) {
    lua_State* co = lua_tothread(L, 1);
    luaL_argexpected(L, co != nullptr, 1, "coroutine");
    return co;
}

int safe_resume(lua_State* L) {
    lua_State* co = check_coroutine(L);
    const int results = resume(L, co, lua_gettop(L) - 1);
    if (results < 0) {
        lua_pushboolean(L, 0);
        lua_insert(L, -2);
        return 2;
    }
    lua_pushboolean(L, 1);
    lua_insert(L, -(results + 1));
    return results + 1;
}

int wrapped(lua_State* L) {
    lua_State* co = lua_tothread(L, lua_upvalueindex(1));
    const int results = resume(L, co, lua_gettop(L));
    if (results >= 0) return results;
    const int status = lua_status(co);
    if (status != LUA_OK && status != LUA_YIELD && !stopped_by_hook(L, lua_upvalueindex(1))) {
        lua_closethread(co, L);
        lua_xmove(co, L, 1);
    }
    if (lua_type(L, -1) == LUA_TSTRING) {
        luaL_where(L, 1);
        lua_insert(L, -2);
        lua_concat(L, 2);
    }
    return lua_error(L);
}

int safe_wrap(lua_State* L) {
    luaL_checktype(L, 1, LUA_TFUNCTION);
    lua_State* co = lua_newthread(L);
    lua_pushvalue(L, 1);
    lua_xmove(L, co, 1);
    lua_pushcclosure(L, wrapped, 1);
    return 1;
}

// Upvalue 1 is Lua's own coroutine.close.
int safe_close(lua_State* L) {
    check_coroutine(L);
    if (stopped_by_hook(L, 1)) {
        lua_pushboolean(L, 0);
        lua_pushliteral(L, "the coroutine ran for too long");
        return 2;
    }
    lua_settop(L, 1);
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, 1, LUA_MULTRET);
    return lua_gettop(L);
}

void warning(void*, const char* message, int to_be_continued) {
    if (message[0] == '@' && to_be_continued == 0) return;   // control messages such as "@on"
    log::write(log::Level::Warn, message);
}

}  // namespace

void Host::hook(lua_State* L, lua_Debug*) {
    Host& host = of(L);
    if (host.depth_ == 0 || (!host.timed_out_ && std::chrono::steady_clock::now() < host.deadline_)) return;
    host.timed_out_ = true;
    lua_rawgetp(L, LUA_REGISTRYINDEX, &kStoppedThreads);
    lua_pushthread(L);
    lua_pushboolean(L, 1);
    lua_rawset(L, -3);
    luaL_where(L, 0);
    lua_pushfstring(L, "stopped, the callback ran for more than %f seconds", host.config.max_callback_seconds);
    lua_concat(L, 2);
    lua_error(L);
}

void open_sandbox(sol::state& lua) {
    lua_State* L = lua.lua_state();
    constexpr luaL_Reg kLibraries[] = {
        {LUA_GNAME, luaopen_base},        {LUA_COLIBNAME, luaopen_coroutine}, {LUA_TABLIBNAME, luaopen_table},
        {LUA_STRLIBNAME, luaopen_string}, {LUA_MATHLIBNAME, luaopen_math},    {LUA_UTF8LIBNAME, luaopen_utf8},
        {LUA_OSLIBNAME, luaopen_os},
    };
    for (const luaL_Reg& library : kLibraries) {
        luaL_requiref(L, library.name, library.func, 1);
        lua_pop(L, 1);
    }
    for (const char* name : {"dofile", "loadfile", "load", "collectgarbage"})
        lua[name] = sol::lua_nil;
    // Bytecode cannot be loaded either: chunks are compiled in text mode only.
    lua["string"]["dump"] = sol::lua_nil;

    sol::table os = lua.create_table();
    for (const char* name : {"time", "date", "clock", "difftime"})
        os[name] = lua["os"][name].get<sol::object>();
    lua["os"] = os;

    lua_newtable(L);
    lua_newtable(L);
    lua_pushliteral(L, "k");
    lua_setfield(L, -2, "__mode");
    lua_setmetatable(L, -2);
    lua_rawsetp(L, LUA_REGISTRYINDEX, &kStoppedThreads);

    lua_register(L, "pcall", safe_pcall);
    lua_register(L, "xpcall", safe_xpcall);
    lua_register(L, "setmetatable", safe_setmetatable);

    lua_getglobal(L, "coroutine");
    lua_pushcfunction(L, safe_resume);
    lua_setfield(L, -2, "resume");
    lua_pushcfunction(L, safe_wrap);
    lua_setfield(L, -2, "wrap");
    lua_getfield(L, -1, "close");
    lua_pushcclosure(L, safe_close, 1);
    lua_setfield(L, -2, "close");
    lua_pop(L, 1);

    lua_setwarnf(L, warning, nullptr);
    lua_sethook(L, Host::hook, LUA_MASKCOUNT, kHookInterval);
}

void hide_internal_globals(lua_State* L) {
    lua_pushglobaltable(L);
    lua_pushnil(L);
    while (lua_next(L, -2) != 0) {
        lua_pop(L, 1);
        if (lua_type(L, -1) != LUA_TSTRING || !std::string_view(lua_tostring(L, -1)).starts_with("sol.")) continue;
        lua_pushvalue(L, -1);
        lua_pushnil(L);
        lua_rawset(L, -4);
    }
    lua_pop(L, 1);
}

}  // namespace maze::script

// Hot reload: runs a changed file again and puts its functions in the place of the old ones.
#include <algorithm>
#include <unordered_set>
#include <utility>

#include "convert.hpp"
#include "maze/platform/files.hpp"

namespace maze::script {
namespace {

// Replaces every reference to the table at `from` by the table at `to` in everything that can be reached from
// `to`: fields, metatables and the local variables that functions use. After a module was copied into its old
// table, this makes the new functions use the old table too.
void replace_references(lua_State* L, int from, int to) {
    std::unordered_set<const void*> seen;
    lua_getglobal(L, "_G");
    seen.insert(lua_topointer(L, -1));
    lua_getfield(L, -1, "maze");
    seen.insert(lua_topointer(L, -1));
    lua_pop(L, 2);

    lua_newtable(L);   // values that wait for their turn
    const int queue = lua_gettop(L);
    lua_Integer count = 0;
    const auto add = [&](int index) {
        index = lua_absindex(L, index);
        const int type = lua_type(L, index);
        if (type != LUA_TTABLE && (type != LUA_TFUNCTION || lua_iscfunction(L, index) != 0)) return;
        if (!seen.insert(lua_topointer(L, index)).second) return;
        lua_pushvalue(L, index);
        lua_rawseti(L, queue, ++count);
    };
    add(to);
    while (count > 0) {
        lua_rawgeti(L, queue, count);
        lua_pushnil(L);
        lua_rawseti(L, queue, count--);
        const int value = lua_gettop(L);
        if (lua_istable(L, value)) {
            if (lua_getmetatable(L, value) != 0) {
                if (lua_rawequal(L, -1, from) != 0) {
                    lua_pushvalue(L, to);
                    lua_setmetatable(L, value);
                } else {
                    add(-1);
                }
                lua_pop(L, 1);
            }
            lua_pushnil(L);
            while (lua_next(L, value) != 0) {
                if (lua_rawequal(L, -1, from) != 0) {
                    lua_pushvalue(L, -2);
                    lua_pushvalue(L, to);
                    lua_rawset(L, value);   // changing an existing field is allowed inside the loop
                } else {
                    add(-1);
                }
                lua_pop(L, 1);
            }
        } else {
            for (int i = 1; lua_getupvalue(L, value, i) != nullptr; ++i) {
                if (lua_rawequal(L, -1, from) != 0) {
                    lua_pushvalue(L, to);
                    lua_setupvalue(L, value, i);
                } else {
                    add(-1);
                }
                lua_pop(L, 1);
            }
        }
        lua_settop(L, value - 1);
    }
    lua_pop(L, 1);
}

// Makes the table at `to` a copy of the one at `from`.
void replace_contents(lua_State* L, int from, int to) {
    lua_pushnil(L);
    while (lua_next(L, to) != 0) {
        lua_pop(L, 1);
        lua_pushvalue(L, -1);
        lua_pushnil(L);
        lua_rawset(L, to);
    }
    lua_pushnil(L);
    while (lua_next(L, from) != 0) {
        lua_pushvalue(L, -2);
        lua_insert(L, -2);
        lua_rawset(L, to);
    }
    if (lua_getmetatable(L, from) == 0) lua_pushnil(L);
    lua_setmetatable(L, to);
    replace_references(L, from, to);
}

}  // namespace

Result<void> Host::reload(AssetId script) {
    if (depth_ > 0) {   // a script cannot be replaced while it runs
        pending_reloads_.push_back(script);
        return {};
    }
    const AssetInfo* info = services.assets.info(script);
    if (info == nullptr || info->type != "script") return Error{"there is no script \"" + script.str() + "\""};
    const auto path = join_inside(services.assets.root(), info->path);
    if (!path) return Error{path.error()};
    const auto text = read_text(path.value());
    if (!text) return Error{text.error()};
    return reload_text(script, text.value());
}

void Host::run_pending_reloads() {
    for (AssetId script : std::exchange(pending_reloads_, {})) {
        const auto source = services.assets.load_now<ScriptSource>(script).share();
        if (source != nullptr) (void)reload_text(script, source->text);   // errors were reported
    }
}

Result<void> Host::reload_text(AssetId script, const std::string& text) {
    std::vector<Entity> reloaded;
    std::string error;

    if (const auto it = modules.find(script); it != modules.end() && it->second.loaded) {
        // Running the file can add modules. That makes iterators of the map invalid, but not references.
        const Module& module = it->second;
        const Context context{script, {}, "loading the script"};
        try {
            push_chunk(L, script, text);
        } catch (const Failure& e) { return Error{report(context, e.what(), {})}; }
        if (!protected_call(0, 1, context, &error)) return Error{error};
        const int value = lua_gettop(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, module.value);
        if (lua_istable(L, value) && lua_istable(L, value + 1)) {
            replace_contents(L, value, value + 1);
        } else if (!lua_isnil(L, value)) {
            lua_pushvalue(L, value);
            lua_rawseti(L, LUA_REGISTRYINDEX, module.value);
        }
        lua_settop(L, value - 1);
    }

    if (const auto it = classes_.find(script); it != classes_.end() && it->second.loaded) {
        const ScriptClass& script_class = it->second;   // stays valid, as above
        if (!run_class_file(script, text, error)) return Error{error};
        const int table = lua_gettop(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, script_class.metatable);
        lua_pushvalue(L, table);
        lua_setfield(L, -2, "__index");
        lua_rawgeti(L, LUA_REGISTRYINDEX, script_class.table);
        lua_pushliteral(L, "properties");
        lua_rawget(L, -2);
        const int old_defaults = lua_gettop(L);
        lua_pushliteral(L, "properties");
        lua_rawget(L, table);
        const int defaults = lua_gettop(L);

        for (auto entry = instances_.begin(); entry != instances_.end();) {
            Instance& instance = entry->second;
            if (instance.script != script) {
                ++entry;
                continue;
            }
            if (instance.self == LUA_NOREF) {   // could not be made with the old file: try again
                entry = instances_.erase(entry);
                continue;
            }
            lua_rawgeti(L, LUA_REGISTRYINDEX, instance.self);
            lua_pushliteral(L, "properties");
            const bool has_properties = lua_rawget(L, -2) == LUA_TTABLE;
            const int properties = lua_gettop(L);
            if (has_properties && lua_istable(L, defaults)) {
                lua_pushnil(L);
                while (lua_next(L, defaults) != 0) {
                    lua_pushvalue(L, -2);
                    const bool set = lua_rawget(L, properties) != LUA_TNIL;
                    lua_pop(L, 1);
                    bool existed = false;
                    if (lua_istable(L, old_defaults)) {
                        lua_pushvalue(L, -2);
                        existed = lua_rawget(L, old_defaults) != LUA_TNIL;
                        lua_pop(L, 1);
                    }
                    if (!set && !existed) {
                        lua_pushvalue(L, -2);
                        try {
                            if (lua_istable(L, -2))
                                push_copy(L, -2);
                            else
                                lua_pushvalue(L, -2);
                        } catch (const Failure& e) {
                            lua_settop(L, defaults);
                            report({script, entry->first, "reloading"}, script.str() + ": " + e.what(), {});
                            break;
                        }
                        lua_rawset(L, properties);
                    }
                    lua_pop(L, 1);
                }
            }
            lua_settop(L, defaults);
            instance.failed = false;
            if (instance.started) reloaded.push_back(entry->first);
            ++entry;
        }
        lua_pushvalue(L, table);
        lua_rawseti(L, LUA_REGISTRYINDEX, script_class.table);
        lua_settop(L, table - 1);
    }

    // Scripts that could not be loaded get another chance, also those that may have failed because of this module.
    std::vector<AssetId> retry;
    for (const auto& [id, script_class] : classes_) {
        if (!script_class.loaded && (id == script || modules.contains(script))) retry.push_back(id);
    }
    for (AssetId id : retry) {
        classes_.erase(id);
        const ScriptClass& script_class = load_class(id, id == script ? &text : nullptr);
        if (!script_class.loaded) {
            if (id == script) error = script_class.error;
            continue;
        }
        std::erase_if(instances_, [&](const auto& entry) { return entry.second.script == id; });
    }

    std::sort(reloaded.begin(), reloaded.end(), [](Entity a, Entity b) { return a.index < b.index; });
    for (Entity e : reloaded) {
        if (runnable(e) != nullptr) call_reload(e);
    }
    if (!error.empty()) return Error{error};
    return {};
}

}  // namespace maze::script

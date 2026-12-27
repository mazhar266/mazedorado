#pragma once
// Private state of the script module. Everything here runs on the main thread.
//
// Two rules keep C++ and Lua errors apart. Lua is compiled as C, so a Lua error jumps over C++ destructors:
//  - Functions of the API run inside `call_binding`, which turns C++ exceptions into Lua errors after all C++
//    objects are gone. They use only Lua functions that raise nothing but memory errors.
//  - Code that can raise other errors is called with `protected_call`, or as the last thing of a binding
//    (`tail_call`).
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <sol/sol.hpp>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/math.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"

namespace maze::script {

// Becomes a Lua error with the position of the calling script.
class Failure : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Where an error happened, for the report.
struct Context {
    AssetId script;
    Entity entity;      // null outside entity callbacks
    std::string what;   // "on_update", "timer", ...
};

// A contact or animation callback.
struct Notice {
    enum class Kind { ContactBegin, ContactEnd, AnimationEvent, AnimationEnd };
    Kind kind = Kind::ContactBegin;
    Entity other;
    bool sensor = false;
    bool three = false;  // from a 3D world: with z and speed
    Vec3 point;
    Vec3 normal;   // from `other` to the receiver
    float speed = 0.0f;
    std::string clip;
    std::string event;
};

struct Instance {
    AssetId script;
    std::uint64_t serial = 0;
    int self = LUA_NOREF;   // registry reference; LUA_NOREF when the script could not be loaded
    bool started = false;
    bool failed = false;                 // no callbacks until the script is reloaded
    std::vector<Notice> waiting;         // arrived before on_start
    std::vector<Entity> skipped_begins;  // these get no on_contact_end either
};

struct ScriptClass {
    AssetHandle<ScriptSource> source;   // keeps the file loaded, so that it is watched for changes
    int table = LUA_NOREF;              // what the script returned
    int metatable = LUA_NOREF;          // shared by all instances; __index is the table
    bool loaded = false;
    std::string error;
};

struct Module {
    AssetHandle<ScriptSource> source;
    int value = LUA_NOREF;
    bool loading = false;
    bool loaded = false;
};

struct Timer {
    int function = LUA_NOREF;
    double due = 0.0;
    double interval = 0.0;
    bool repeat = false;
    bool owned = false;
    Entity owner;
};

struct Handler {
    std::string event;
    int function = LUA_NOREF;
    bool owned = false;
    Entity owner;
};

class Host {
public:
    Host(ScriptServices services, ScriptConfig config);
    ~Host();
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    static Host& of(lua_State* L) { return **static_cast<Host**>(lua_getextraspace(L)); }

    void reset();
    lua_State* main_state() const { return lua_ ? lua_->lua_state() : nullptr; }

    Result<void> run_startup(AssetId script);
    void update(float dt);
    void late_update(float dt);
    void dispatch_contacts(std::span<const ContactEvent> contacts);
    void dispatch_animations(std::span<const AnimationFinished> finished);
    void dispatch_contacts_3d(std::span<const ContactEvent3D> contacts);
    void dispatch_animations_3d(std::span<const AnimationEvent3D> events,
                                std::span<const AnimationFinished3D> finished);
    Result<void> reload(AssetId script);
    Result<Json> script_properties(AssetId script);

    // --- Used by the API functions ---
    bool in_3d() const { return services.scenes.dimension() == Dimension::Three; }
    bool project_3d() const { return services.physics_3d != nullptr || in_3d(); }
    Registry& registry() const { return services.scenes.registry(); }
    bool alive(Entity e) const { return registry().valid(e) && !registry().destroy_queued(e); }
    bool findable(Entity e) const;   // alive and not inside entity:destroy()
    void destroy_entity(Entity e);   // and everything below it
    std::string label(Entity e) const;

    // Pushes the one userdata of this entity, so handles work as table keys.
    void push_entity(lua_State* L, Entity e);

    // The instance of the entity's Script component, made if needed. nullptr without a script.
    Instance* ensure_instance(Entity e);

    // After the Script component was changed by a script: gives its instance the new property values.
    void set_properties(Entity e, const Json& properties);

    std::int64_t add_timer(Timer timer, double seconds);
    void cancel_timer(std::int64_t id);
    std::int64_t add_handler(Handler handler);
    void remove_handler(std::int64_t id);
    void emit(lua_State* L, const std::string& event, int first_argument, int last_argument);

    // Compiles a script and leaves the function on the stack. Throws Failure.
    void push_chunk(lua_State* L, AssetId script, std::string_view text);
    AssetHandle<ScriptSource> load_source(AssetId script);   // throws Failure

    // Loading files is not the script's fault, so it does not count towards the time limit. Loading may report
    // changed scripts; they wait, because the caller can be in the middle of using the old version.
    template <class F> auto uncounted(F&& load) {
        struct Extend {
            Host& host;
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
            ~Extend() {
                host.deadline_ += std::chrono::steady_clock::now() - start;
                --host.loading_;
            }
        } extend{*this};
        ++loading_;
        return load();
    }

    // The callback time limit, checked by a Lua hook and in long C++ loops.
    bool timed_out() const { return timed_out_; }
    std::string timeout_message() const;
    void check_time();   // throws Failure

    static void hook(lua_State* L, lua_Debug* info);
    static int message_handler(lua_State* L);

    ScriptServices services;
    ScriptConfig config;
    lua_State* L = nullptr;   // the Lua thread that runs now
    std::unordered_map<AssetId, Module> modules;

    Json project_graphics;   // the graphics settings before any script changed them

    std::vector<ScriptError> errors;
    std::uint64_t error_count = 0;

private:
    void open_state();
    void close_state();
    void end_scene_callbacks();   // timers and event handlers

    // Calls the function below its arguments. An error is reported and false returned, with nothing pushed.
    bool protected_call(int arguments, int results, const Context& context, std::string* error = nullptr);
    std::string report(const Context& context, std::string message, std::string trace);

    // `text` replaces the text from the asset manager.
    ScriptClass& load_class(AssetId script, const std::string* text = nullptr);
    // Runs the file and checks the result. Pushes the script's table, or reports an error and returns false.
    bool run_class_file(AssetId script, std::string_view text, std::string& error);
    void build_instance(Entity e, Instance& instance, const ScriptClass& script_class, const Json& properties);
    void drop_instance(std::unordered_map<Entity, Instance>::iterator it);
    Instance* runnable(Entity e);

    // push_arguments pushes the arguments on L and returns their number.
    template <class F> bool call_method(Entity e, const char* name, F&& push_arguments);
    bool runs_when_paused(Entity e);
    void start(Entity e);
    void call_reload(Entity e);
    void notify_both(Entity a, Entity b, Notice notice);   // a contact, with the normal from a to b
    void notify(Entity e, Notice notice);
    void deliver(Entity e, const Notice& notice);
    void run_timers();
    Context function_context(int function, std::string what);
    void unref(int& reference);

    Result<void> reload_text(AssetId script, const std::string& text);
    void run_pending_reloads();

    std::unique_ptr<sol::state> lua_;
    int entity_cache_ = LUA_NOREF;   // weak table: entity number -> userdata
    std::unordered_map<Entity, Instance> instances_;
    std::unordered_map<AssetId, ScriptClass> classes_;
    std::uint64_t next_serial_ = 1;
    std::unordered_set<Entity> destroying_;

    std::map<std::int64_t, Timer> timers_;
    std::map<std::int64_t, Handler> handlers_;
    std::int64_t next_id_ = 1;
    double clock_ = 0.0;   // game time, without pauses
    bool step_paused_ = false;
    bool focused_ = true;   // what the scripts know about the window
    Vec2 screen_size_;

    int depth_ = 0;   // nested protected calls
    int loading_ = 0;   // nested `uncounted` calls
    bool timed_out_ = false;
    std::chrono::steady_clock::time_point deadline_;
    std::string trace_;            // call stack of the last error
    std::string trace_message_;    // the error it belongs to
    std::vector<AssetId> pending_reloads_;

    Subscription on_script_removed_;
    Subscription on_asset_reloaded_;
    Subscription on_scene_unloading_;
    Subscription on_scene_loaded_;
};

// The arguments of one API call.
class Args {
public:
    Args(Host& h, lua_State* state, const char* function) : host(h), L(state), name(function) {}

    Host& host;
    lua_State* const L;
    const char* const name;   // "maze.spawn", "entity:name"

    bool absent(int i) const { return lua_isnoneornil(L, i); }
    [[noreturn]] void fail(const std::string& problem) const;              // "maze.spawn: <problem>"
    [[noreturn]] void bad(int i, const char* argument, const std::string& expected) const;

    double real(int i, const char* argument) const;     // any number
    double finite(int i, const char* argument) const;   // not infinite or NaN
    float number(int i, const char* argument) const;    // finite, also as float
    Vec2 vec2(int i, const char* x, const char* y) const { return {number(i, x), number(i + 1, y)}; }
    Vec3 vec3(int i, const char* x, const char* y, const char* z) const {
        return {number(i, x), number(i + 1, y), number(i + 2, z)};
    }
    void need_3d() const;                                    // fails in 2D scenes
    void need_2d(const std::string& instead) const;          // fails in 3D scenes, `instead` says what to use
    bool boolean(int i, const char* argument) const;
    std::string_view text(int i, const char* argument) const;
    std::int64_t integer(int i, const char* argument, const char* expected) const;
    void table(int i, const char* argument) const;
    void function(int i, const char* argument) const;
    Entity entity(int i, const char* argument) const;        // valid
    Entity any_entity(int i, const char* argument) const;    // may be destroyed
    std::int64_t whole_number(int i, const char* argument) const;   // also 3.0
    AssetId asset(int i, const char* argument, std::string_view type) const;

    // `self` of a method.
    Entity self() const;
    Entity self_or_destroyed() const;

    // Results.
    int none() const { return 0; }
    int push(bool v) const {
        lua_pushboolean(L, v ? 1 : 0);
        return 1;
    }
    int push(double v) const {
        lua_pushnumber(L, v);
        return 1;
    }
    int push(float v) const { return push(static_cast<double>(v)); }
    int push2(double x, double y) const {
        push(x);
        push(y);
        return 2;
    }
    int push(Vec2 v) const { return push2(static_cast<double>(v.x), static_cast<double>(v.y)); }
    int push(Vec3 v) const {
        push(v.x);
        push(v.y);
        push(v.z);
        return 3;
    }
    int push(std::int64_t v) const {
        lua_pushinteger(L, static_cast<lua_Integer>(v));
        return 1;
    }
    int push(std::string_view v) const {
        lua_pushlstring(L, v.data(), v.size());
        return 1;
    }
    int push(const std::string& v) const { return push(std::string_view(v)); }
    int push(const char*) const = delete;   // would become a bool
    int push(Entity e) const {
        host.push_entity(L, e);
        return 1;
    }
    int push(const std::vector<Entity>& list) const;
    int nil() const {
        lua_pushnil(L);
        return 1;
    }
    int nil(const std::string& message) const {
        lua_pushnil(L);
        push(message);
        return 2;
    }
    // Calls the function at stack index 1 with everything above it, and returns all its results.
    int tail_call() const { return kTailCall; }

    static constexpr int kTailCall = -1000;
};

// Reads a table of named options. An unknown key is an error.
class Options {
public:
    // A missing table counts as empty.
    Options(const Args& args, int index, const char* argument, std::span<const std::string_view> known);
    Options(const Args& args, int index, const char* argument, std::initializer_list<std::string_view> known)
        : Options(args, index, argument, std::span(known.begin(), known.size())) {}

    bool has(const char* key) const;
    float number(const char* key, float fallback) const;
    bool boolean(const char* key, bool fallback) const;
    std::string text(const char* key) const;
    std::vector<std::string> text_list(const char* key) const;
    Entity entity(const char* key) const;
    bool is_text(const char* key) const;
    // Pushes the value, which must be a table.
    void push_table(const char* key) const;

private:
    [[noreturn]] void bad(const char* key, const char* expected) const;   // the value is on top of the stack
    int push(const char* key) const;                                      // returns its Lua type
    const Args& args_;
    int index_;
    const char* argument_;
    bool present_;
};

struct Binding {
    const char* name;
    int (*function)(Args&);
};

// Pushes a Lua function for a binding, which must live as long as the program.
void push_binding(lua_State* L, const Binding& binding);
// Adds functions to a table. Their key is the part of the name after the last '.' or ':'.
void add_bindings(sol::table& target, std::span<const Binding> bindings);

// Lua function (self, name, ...): calls self[name](self, ...) if it exists, else returns nil.
int call_method_of(lua_State* L);

const Entity* to_entity(lua_State* L, int index);   // nullptr for other values
std::string type_name(lua_State* L, int index);

// sandbox.cpp: opens the allowed libraries and replaces what could get around the limits.
void open_sandbox(sol::state& lua);
// sol2 keeps pointers to C++ functions and objects in global variables. Nothing here needs them.
void hide_internal_globals(lua_State* L);

// Lua fields of the table on top of the stack.
void set_field(lua_State* L, const char* key, float value);

// The API tables.
void add_entity_type(sol::state& lua);
void add_world_api(sol::state& lua, sol::table& maze);     // maze, scene, camera, physics, tilemap
void add_service_api(sol::state& lua, sol::table& maze);   // everything else
void add_math_api(sol::table& maze);

}  // namespace maze::script

#include "host.hpp"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <span>
#include <utility>

#include "convert.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/components.hpp"
#include "maze/physics2d/physics_world.hpp"
#include "maze/platform/files.hpp"
#include "maze/scene/scene_manager.hpp"

namespace maze::script {
namespace {

constexpr std::size_t kMaxErrors = 100;
constexpr double kTimerTolerance = 1e-5;   // sums of step lengths are not exact

// Removes the last lines of a call stack, which only show that C++ called Lua.
void trim_trace(std::string& trace) {
    constexpr std::string_view kEnd = "\n\t[C]: in ?";
    while (trace.ends_with(kEnd))
        trace.resize(trace.size() - kEnd.size());
}

int read_field(lua_State* L) {
    lua_gettable(L, 1);
    return 1;
}

}  // namespace

int call_method_of(lua_State* L) {
    lua_pushvalue(L, 2);
    if (lua_gettable(L, 1) == LUA_TNIL) return 1;
    lua_replace(L, 2);      // self, function, ...
    lua_pushvalue(L, 1);
    lua_insert(L, 3);       // self, function, self, ...
    lua_call(L, lua_gettop(L) - 2, LUA_MULTRET);
    return lua_gettop(L) - 1;
}

Host::Host(ScriptServices s, ScriptConfig c) : services(s), config(c), screen_size_(services.renderer.virtual_size()) {
    open_state();
    on_script_removed_ = registry().on_remove<Script>([this](Registry&, Entity e) {
        if (auto it = instances_.find(e); it != instances_.end()) drop_instance(it);
    });
    on_asset_reloaded_ = services.events.subscribe<AssetReloaded>([this](const AssetReloaded& event) {
        if (event.type != "script") return;
        pending_reloads_.push_back(event.id);
        if (depth_ == 0 && loading_ == 0) run_pending_reloads();
    });
    on_scene_unloading_ =
        services.events.subscribe<SceneUnloading>([this](const SceneUnloading&) { end_scene_callbacks(); });
    // Also for what the startup script made before the first scene.
    on_scene_loaded_ = services.events.subscribe<SceneLoaded>([this](const SceneLoaded&) { end_scene_callbacks(); });
}

Host::~Host() { close_state(); }

void Host::open_state() {
    lua_ = std::make_unique<sol::state>();
    L = lua_->lua_state();
    *static_cast<Host**>(lua_getextraspace(L)) = this;   // new Lua threads copy it
    open_sandbox(*lua_);
    // The runtime brings them back to the values of the project before it resets the scripts.
    if (services.graphics_settings) project_graphics = services.graphics_settings();

    lua_newtable(L);
    lua_newtable(L);
    lua_pushliteral(L, "v");
    lua_setfield(L, -2, "__mode");
    lua_setmetatable(L, -2);
    entity_cache_ = luaL_ref(L, LUA_REGISTRYINDEX);

    sol::table maze = lua_->create_named_table("maze");
    add_entity_type(*lua_);
    add_world_api(*lua_, maze);
    add_service_api(*lua_, maze);
    hide_internal_globals(L);
}

void Host::close_state() {
    // References die with the state.
    instances_.clear();
    classes_.clear();
    modules.clear();
    timers_.clear();
    handlers_.clear();
    pending_reloads_.clear();
    lua_.reset();
    L = nullptr;
}

void Host::reset() {
    if (depth_ > 0) {
        log::error("ScriptSystem::reset was called by a script callback and is ignored");
        return;
    }
    close_state();
    clock_ = 0.0;
    step_paused_ = false;
    focused_ = services.state.focused;
    screen_size_ = services.renderer.virtual_size();
    open_state();
}

void Host::unref(int& reference) {
    luaL_unref(L, LUA_REGISTRYINDEX, reference);
    reference = LUA_NOREF;
}

// --- Errors and calls --------------------------------------------------------------------------------------

std::string Host::timeout_message() const {
    char text[64];
    std::snprintf(text, sizeof text, "%g", config.max_callback_seconds);
    return std::string("stopped, the callback ran for more than ") + text + " seconds";
}

void Host::check_time() {
    if (depth_ == 0 || (!timed_out_ && std::chrono::steady_clock::now() < deadline_)) return;
    timed_out_ = true;
    throw Failure(timeout_message());
}

int Host::message_handler(lua_State* L) {
    Host& host = of(L);
    if (lua_type(L, 1) != LUA_TSTRING) {
        if (luaL_getmetafield(L, 1, "__tostring") != LUA_TNIL) {
            luaL_tolstring(L, 1, nullptr);
        } else {
            lua_pushfstring(L, "error value is a %s", luaL_typename(L, 1));
        }
        lua_replace(L, 1);
        lua_settop(L, 1);
    }
    const char* message = lua_tostring(L, 1);
    // An error in a file loaded by `require` arrives here twice; the first call stack is the complete one.
    if (host.trace_.empty() || host.trace_message_ != message) {
        luaL_traceback(L, L, nullptr, 1);
        try {
            host.trace_message_ = message;
            host.trace_ = lua_tostring(L, -1);
        } catch (const std::exception&) {
            // Out of memory: report the error without its call stack.
        }
        lua_settop(L, 1);
    }
    return 1;
}

std::string Host::report(const Context& context, std::string message, std::string trace) {
    // Text of the editor, the log and JSON must be UTF-8, whatever a script used as its error.
    message = to_valid_utf8(message);
    trace = to_valid_utf8(trace);
    trim_trace(trace);
    std::string text = message;
    const std::string entity = context.entity ? label(context.entity) : std::string();
    std::string place;
    if (!entity.empty()) place = "entity \"" + entity + "\"";
    if (!context.what.empty()) place += (place.empty() ? "" : ", ") + context.what;
    if (!place.empty()) text += "\n  " + place;
    if (!trace.empty()) {
        text += "\n" + trace;
        message += "\n" + trace;
    }
    log::write(log::Level::Error, text);
    ++error_count;
    if (errors.size() >= kMaxErrors) errors.erase(errors.begin());
    errors.push_back({context.script, entity, message});
    return message;
}

bool Host::protected_call(int arguments, int results, const Context& context, std::string* error) {
    lua_State* state = L;
    const int handler = lua_gettop(state) - arguments;
    lua_pushcfunction(state, message_handler);
    lua_insert(state, handler);
    if (depth_ == 0) {
        timed_out_ = false;
        deadline_ = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                                           std::chrono::duration<double>(config.max_callback_seconds));
        trace_.clear();
        trace_message_.clear();
    }
    ++depth_;
    const int status = lua_pcall(state, arguments, results, handler);
    --depth_;
    lua_remove(state, handler);
    if (status == LUA_OK) return true;

    // Without the handler there is no text: a memory error, or an error inside the handler.
    std::string message = lua_type(state, -1) == LUA_TSTRING ? lua_tostring(state, -1) : "error in error handling";
    if (timed_out_ && status == LUA_ERRERR) message = timeout_message();
    lua_pop(state, 1);
    std::string trace = trace_message_ == message ? trace_ : std::string();
    trace_.clear();
    trace_message_.clear();
    message = report(context, std::move(message), std::move(trace));
    if (error != nullptr) *error = std::move(message);
    return false;
}

Context Host::function_context(int function, std::string what) {
    Context context;
    context.what = std::move(what);
    lua_Debug info;
    lua_rawgeti(L, LUA_REGISTRYINDEX, function);
    if (lua_getinfo(L, ">S", &info) != 0 && info.source[0] == '=' && AssetId::is_valid_text(info.source + 1)) {
        context.script = AssetId(info.source + 1);
    }
    return context;
}

// --- Entities ----------------------------------------------------------------------------------------------

std::string Host::label(Entity e) const {
    const Name* name = registry().try_get<Name>(e);
    return name != nullptr && !name->value.empty() ? name->value : "#" + std::to_string(e.index);
}

bool Host::findable(Entity e) const { return alive(e) && !destroying_.contains(e); }

void Host::push_entity(lua_State* state, Entity e) {
    const auto key = static_cast<lua_Integer>((std::uint64_t{e.generation} << 32) | e.index);
    lua_rawgeti(state, LUA_REGISTRYINDEX, entity_cache_);
    if (lua_rawgeti(state, -1, key) == LUA_TNIL) {
        lua_pop(state, 1);
        auto* data = static_cast<Entity*>(lua_newuserdatauv(state, sizeof(Entity), 0));
        *data = e;
        luaL_setmetatable(state, "Entity");
        lua_pushvalue(state, -1);
        lua_rawseti(state, -3, key);
    }
    lua_remove(state, -2);
}

void Host::destroy_entity(Entity e) {
    if (destroying_.contains(e)) return;
    struct Dying {
        Entity entity;
        Entity parent;   // when it was found; the script of a parent can still give a child away
    };
    Registry& all = registry();
    const auto add_children = [&](std::vector<Dying>& list, Entity parent) {
        for (Entity child : all.children(parent)) {
            if (findable(child)) list.push_back({child, parent});
        }
    };
    std::vector<Entity> dying;
    std::vector<Dying> waiting{{e, {}}};
    while (!waiting.empty()) {
        // A parent comes before what is below it. The lists grow while scripts run.
        for (std::size_t i = 0; i < waiting.size(); ++i) {
            if (timed_out()) break;   // the rest goes without on_destroy
            const auto [entity, parent] = waiting[i];
            if (!findable(entity) || (parent && all.parent(entity) != parent)) continue;
            destroying_.insert(entity);
            dying.push_back(entity);
            if (ensure_instance(entity) != nullptr) call_method(entity, "on_destroy", [](lua_State*) { return 0; });
            add_children(waiting, entity);
        }
        waiting.clear();
        if (timed_out()) break;
        // What got a dying parent later.
        for (Entity entity : dying)
            add_children(waiting, entity);
    }
    const std::unordered_set<Entity> gone(dying.begin(), dying.end());
    const auto ends = [&](const auto& owned) { return owned.owned && gone.contains(owned.owner); };
    for (auto it = timers_.begin(); it != timers_.end();) {
        if (ends(it->second)) {
            unref(it->second.function);
            it = timers_.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = handlers_.begin(); it != handlers_.end();) {
        if (ends(it->second)) {
            unref(it->second.function);
            it = handlers_.erase(it);
        } else {
            ++it;
        }
    }
    for (Entity entity : dying) {
        destroying_.erase(entity);
        all.queue_destroy(entity);
    }
    all.queue_destroy(e);   // also when the time limit was reached before
}

// --- Loading scripts ---------------------------------------------------------------------------------------

AssetHandle<ScriptSource> Host::load_source(AssetId script) {
    const std::string name = "\"" + script.str() + "\"";
    const AssetInfo* info = services.assets.info(script);
    if (info == nullptr) throw Failure("there is no script " + name);
    if (info->type != "script") throw Failure("asset " + name + " has the type " + info->type + ", expected script");
    AssetHandle<ScriptSource> source = uncounted([&] { return services.assets.load_now<ScriptSource>(script); });
    if (!source) throw Failure("script " + name + " could not be loaded");
    return source;
}

void Host::push_chunk(lua_State* state, AssetId script, std::string_view text) {
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    if (lua_checkstack(state, 10) == 0) throw Failure("not enough memory");
    // Text only: bytecode could break out of the sandbox.
    if (luaL_loadbufferx(state, text.data(), text.size(), ("=" + script.str()).c_str(), "t") != LUA_OK) {
        std::string message = lua_tostring(state, -1);
        lua_pop(state, 1);
        throw Failure(message);
    }
}

bool Host::run_class_file(AssetId script, std::string_view text, std::string& error) {
    const Context context{script, {}, "loading the script"};
    const int top = lua_gettop(L);
    try {
        push_chunk(L, script, text);
        if (!protected_call(0, 1, context, &error)) return false;
        if (!lua_istable(L, -1)) {
            throw Failure(script.str() + ": the script must return a table, got " + type_name(L, -1));
        }
        lua_pushliteral(L, "properties");
        const int type = lua_rawget(L, -2);
        if (type != LUA_TNIL && type != LUA_TTABLE) {
            throw Failure(script.str() + ": properties must be a table, got " + type_name(L, -1));
        }
        lua_pop(L, 1);
        return true;
    } catch (const Failure& e) {
        lua_settop(L, top);
        error = report(context, e.what(), {});
        return false;
    }
}

ScriptClass& Host::load_class(AssetId script, const std::string* text) {
    if (auto it = classes_.find(script); it != classes_.end()) return it->second;
    ScriptClass& result = classes_[script];   // references stay valid when the map grows
    result.error = "script \"" + script.str() + "\" needs itself while it is loading";
    std::shared_ptr<const ScriptSource> source;
    try {
        result.source = load_source(script);
        source = result.source.share();
    } catch (const Failure& e) {
        if (text == nullptr) {
            result.error = report({script, {}, "loading the script"}, e.what(), {});
            return result;
        }
    }
    if (!run_class_file(script, text != nullptr ? *text : source->text, result.error)) return result;

    lua_newtable(L);
    lua_pushvalue(L, -2);
    lua_setfield(L, -2, "__index");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");   // hides it, and keeps scripts from replacing it
    result.metatable = luaL_ref(L, LUA_REGISTRYINDEX);
    result.table = luaL_ref(L, LUA_REGISTRYINDEX);
    result.loaded = true;
    result.error.clear();
    return result;
}

void Host::drop_instance(std::unordered_map<Entity, Instance>::iterator it) {
    luaL_unref(L, LUA_REGISTRYINDEX, it->second.self);
    instances_.erase(it);
}

Instance* Host::ensure_instance(Entity e) {
    auto it = instances_.find(e);
    const Script* component = registry().try_get<Script>(e);
    if (it != instances_.end()) {
        if (component != nullptr && component->script == it->second.script) return &it->second;
        drop_instance(it);
    }
    if (component == nullptr || component->script.empty()) return nullptr;

    const AssetId script = component->script;
    const Json properties = component->properties;
    const std::uint64_t serial = next_serial_++;
    // In the map before the file runs: its main part may ask for this entity's script.
    Instance placeholder;
    placeholder.script = script;
    placeholder.serial = serial;
    placeholder.failed = true;
    instances_.emplace(e, std::move(placeholder));

    const ScriptClass& script_class = load_class(script);
    it = instances_.find(e);
    if (it == instances_.end() || it->second.serial != serial) return it == instances_.end() ? nullptr : &it->second;
    if (!script_class.loaded) return &it->second;

    const int top = lua_gettop(L);
    try {
        build_instance(e, it->second, script_class, properties);
    } catch (const Failure& failure) {
        lua_settop(L, top);
        report({script, e, "making the script instance"}, script.str() + ": " + failure.what(), {});
    }
    return &it->second;
}

void Host::build_instance(Entity e, Instance& instance, const ScriptClass& script_class, const Json& properties) {
    if (!properties.is_object() && !properties.is_null()) throw Failure("properties must be an object");
    if (lua_checkstack(L, 10) == 0) throw Failure("not enough memory");
    lua_newtable(L);
    push_entity(L, e);
    lua_setfield(L, -2, "entity");

    lua_rawgeti(L, LUA_REGISTRYINDEX, script_class.table);
    lua_pushliteral(L, "properties");
    if (lua_rawget(L, -2) == LUA_TTABLE) {
        push_copy(L, -1);
    } else {
        lua_newtable(L);
    }
    for (const auto& [key, value] : properties.items()) {
        lua_pushlstring(L, key.data(), key.size());
        push_json(L, value);
        lua_rawset(L, -3);
    }
    lua_setfield(L, -4, "properties");
    lua_pop(L, 2);

    lua_rawgeti(L, LUA_REGISTRYINDEX, script_class.metatable);
    lua_setmetatable(L, -2);
    instance.self = luaL_ref(L, LUA_REGISTRYINDEX);
    instance.failed = false;
}

void Host::set_properties(Entity e, const Json& properties) {
    const Instance* instance = ensure_instance(e);
    if (instance == nullptr || instance->self == LUA_NOREF || !properties.is_object()) return;
    if (lua_checkstack(L, 10) == 0) throw Failure("not enough memory");
    lua_rawgeti(L, LUA_REGISTRYINDEX, instance->self);
    lua_pushliteral(L, "properties");
    if (lua_rawget(L, -2) == LUA_TTABLE) {
        for (const auto& [key, value] : properties.items()) {
            lua_pushlstring(L, key.data(), key.size());
            push_json(L, value);
            lua_rawset(L, -3);
        }
    }
    lua_pop(L, 2);
}

Result<void> Host::run_startup(AssetId script) {
    const Context context{script, {}, "startup script"};
    try {
        const AssetHandle<ScriptSource> source = load_source(script);
        push_chunk(L, script, source->text);
    } catch (const Failure& e) { return Error{report(context, e.what(), {})}; }
    std::string error;
    if (!protected_call(0, 0, context, &error)) return Error{error};
    return {};
}

Result<Json> Host::script_properties(AssetId script) {
    const ScriptClass& script_class = load_class(script);
    if (!script_class.loaded) return Error{script_class.error};
    const int top = lua_gettop(L);
    Json result = Json::object();
    try {
        lua_rawgeti(L, LUA_REGISTRYINDEX, script_class.table);
        lua_pushliteral(L, "properties");
        if (lua_rawget(L, -2) == LUA_TTABLE) result = to_json(*this, L, -1, "properties");
    } catch (const Failure& e) {
        lua_settop(L, top);
        return Error{script.str() + ": " + e.what()};
    }
    lua_settop(L, top);
    if (!result.is_object()) return Error{script.str() + ": properties must have names as keys"};
    return result;
}

// --- Callbacks ---------------------------------------------------------------------------------------------

Instance* Host::runnable(Entity e) {
    if (!alive(e)) return nullptr;
    Instance* instance = ensure_instance(e);
    return instance != nullptr && !instance->failed ? instance : nullptr;
}

template <class F> bool Host::call_method(Entity e, const char* name, F&& push_arguments) {
    auto it = instances_.find(e);
    if (it == instances_.end() || it->second.failed) return false;
    const std::uint64_t serial = it->second.serial;
    const Context context{it->second.script, e, name};
    if (lua_checkstack(L, 20) == 0) return false;
    lua_pushcfunction(L, call_method_of);
    lua_rawgeti(L, LUA_REGISTRYINDEX, it->second.self);
    lua_pushstring(L, name);
    const int arguments = push_arguments(L);
    if (protected_call(2 + arguments, 0, context)) return true;
    // The callback may have removed or replaced the instance.
    it = instances_.find(e);
    if (it != instances_.end() && it->second.serial == serial) {
        it->second.failed = true;
        it->second.waiting.clear();
        it->second.skipped_begins.clear();
    }
    return false;
}

bool Host::runs_when_paused(Entity e) {
    const Instance& instance = instances_.at(e);
    lua_pushcfunction(L, read_field);
    lua_rawgeti(L, LUA_REGISTRYINDEX, instance.self);
    lua_pushliteral(L, "runs_when_paused");
    if (!protected_call(2, 1, {instance.script, e, "runs_when_paused"})) return false;
    const bool result = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return result;
}

void Host::start(Entity e) {
    const std::uint64_t serial = instances_.at(e).serial;
    if (!call_method(e, "on_start", [](lua_State*) { return 0; })) return;
    auto it = instances_.find(e);
    if (it == instances_.end() || it->second.serial != serial) return;
    it->second.started = true;
    const std::vector<Notice> waiting = std::exchange(it->second.waiting, {});
    for (const Notice& notice : waiting)
        deliver(e, notice);
}

void Host::call_reload(Entity e) {
    call_method(e, "on_reload", [](lua_State*) { return 0; });
}

void Host::update(float dt) {
    run_pending_reloads();
    step_paused_ = services.state.paused;
    // Entities made from here on start in the next step.
    const std::vector<Entity> entities = registry().view<Script>().entities();
    for (Entity e : entities) {
        if (alive(e)) ensure_instance(e);
    }
    if (!step_paused_) clock_ += static_cast<double>(dt);

    for (Entity e : entities) {
        const Instance* instance = runnable(e);
        if (instance == nullptr || instance->started) continue;
        if (step_paused_ && !runs_when_paused(e)) continue;
        start(e);
    }
    if (focused_ != services.state.focused) {
        focused_ = !focused_;
        emit(L, focused_ ? "window:focus_gained" : "window:focus_lost", 1, 0);
    }
    if (const Vec2 size = services.renderer.virtual_size(); size != screen_size_) {
        screen_size_ = size;
        lua_pushnumber(L, static_cast<double>(size.x));
        lua_pushnumber(L, static_cast<double>(size.y));
        const int top = lua_gettop(L);
        emit(L, "screen:resized", top - 1, top);
        lua_settop(L, top - 2);
    }
    if (!step_paused_) run_timers();

    // The step length in full precision, so that dt == maze.time.step().
    const double step = services.state.step_seconds;
    const double seconds = static_cast<float>(step) == dt ? step : static_cast<double>(dt);
    for (Entity e : entities) {
        const Instance* instance = runnable(e);
        if (instance == nullptr || !instance->started) continue;
        if (step_paused_ && !runs_when_paused(e)) continue;
        call_method(e, "on_update", [&](lua_State* state) {
            lua_pushnumber(state, seconds);
            return 1;
        });
    }
}

void Host::late_update(float dt) {
    const double step = services.state.step_seconds;
    const double seconds = static_cast<float>(step) == dt ? step : static_cast<double>(dt);
    for (Entity e : registry().view<Script>().entities()) {
        const Instance* instance = runnable(e);
        if (instance == nullptr || !instance->started) continue;
        if (step_paused_ && !runs_when_paused(e)) continue;
        call_method(e, "on_late_update", [&](lua_State* state) {
            lua_pushnumber(state, seconds);
            return 1;
        });
    }
}

void Host::notify(Entity e, Notice notice) {
    Instance* instance = runnable(e);
    if (instance == nullptr) return;
    if (!instance->started) {
        instance->waiting.push_back(std::move(notice));
    } else {
        deliver(e, notice);
    }
}

void Host::deliver(Entity e, const Notice& notice) {
    Instance* instance = runnable(e);
    if (instance == nullptr) return;
    if (notice.kind == Notice::Kind::AnimationEvent) {
        call_method(e, "on_animation_event", [&](lua_State* state) {
            lua_pushlstring(state, notice.event.data(), notice.event.size());
            lua_pushlstring(state, notice.clip.data(), notice.clip.size());
            return 2;
        });
        return;
    }
    if (notice.kind == Notice::Kind::AnimationEnd) {
        call_method(e, "on_animation_end", [&](lua_State* state) {
            lua_pushlstring(state, notice.clip.data(), notice.clip.size());
            return 1;
        });
        return;
    }
    const bool begin = notice.kind == Notice::Kind::ContactBegin;
    auto& skipped = instance->skipped_begins;
    if (begin && !alive(notice.other)) {
        // The other script destroyed its entity in the same contact.
        skipped.push_back(notice.other);
        return;
    }
    if (auto it = std::find(skipped.begin(), skipped.end(), notice.other); !begin && it != skipped.end()) {
        skipped.erase(it);
        return;
    }
    call_method(e, begin ? "on_contact_begin" : "on_contact_end", [&](lua_State* state) {
        push_entity(state, notice.other);
        lua_createtable(state, 0, notice.three ? 8 : 5);
        lua_pushboolean(state, notice.sensor ? 1 : 0);
        lua_setfield(state, -2, "sensor");
        if (begin && !notice.sensor) {
            set_field(state, "x", notice.point.x);
            set_field(state, "y", notice.point.y);
            set_field(state, "normal_x", notice.normal.x);
            set_field(state, "normal_y", notice.normal.y);
            if (notice.three) {
                set_field(state, "z", notice.point.z);
                set_field(state, "normal_z", notice.normal.z);
                set_field(state, "speed", notice.speed);
            }
        }
        return 2;
    });
}

void Host::notify_both(Entity a, Entity b, Notice notice) {
    const Vec3 normal = notice.normal;
    notice.other = b;
    notice.normal = Vec3{} - normal;   // not -0
    notify(a, notice);
    notice.other = a;
    notice.normal = normal;
    notify(b, std::move(notice));
}

void Host::dispatch_contacts(std::span<const ContactEvent> contacts) {
    if (step_paused_) return;
    for (const ContactEvent& event : std::vector<ContactEvent>(contacts.begin(), contacts.end())) {
        Notice notice;
        notice.kind = event.kind == ContactEvent::Kind::Begin ? Notice::Kind::ContactBegin : Notice::Kind::ContactEnd;
        notice.sensor = event.sensor;
        notice.point = {event.point.x, event.point.y, 0.0f};
        notice.normal = {event.normal.x, event.normal.y, 0.0f};
        notify_both(event.a, event.b, std::move(notice));
    }
}

void Host::dispatch_animations(std::span<const AnimationFinished> finished) {
    if (step_paused_) return;
    for (const AnimationFinished& event : finished) {
        Notice notice;
        notice.kind = Notice::Kind::AnimationEnd;
        notice.clip = event.clip;
        notify(event.entity, std::move(notice));
    }
}

// --- Timers and events -------------------------------------------------------------------------------------

std::int64_t Host::add_timer(Timer timer, double seconds) {
    timer.interval = seconds;
    timer.due = clock_ + seconds;
    timers_.emplace(next_id_, timer);
    return next_id_++;
}

void Host::cancel_timer(std::int64_t id) {
    if (auto it = timers_.find(id); it != timers_.end()) {
        unref(it->second.function);
        timers_.erase(it);
    }
}

void Host::run_timers() {
    std::vector<std::pair<double, std::int64_t>> due;
    for (auto it = timers_.begin(); it != timers_.end();) {
        if (it->second.owned && !alive(it->second.owner)) {
            unref(it->second.function);
            it = timers_.erase(it);
            continue;
        }
        if (it->second.due <= clock_ + kTimerTolerance) due.emplace_back(it->second.due, it->first);
        ++it;
    }
    std::sort(due.begin(), due.end());
    for (const auto& [time, id] : due) {
        auto it = timers_.find(id);
        if (it == timers_.end() || (it->second.owned && !alive(it->second.owner))) continue;
        Timer& timer = it->second;
        const Context context = function_context(timer.function, "timer");
        lua_rawgeti(L, LUA_REGISTRYINDEX, timer.function);
        if (!timer.repeat) {
            cancel_timer(id);
            protected_call(0, 0, context);
            continue;
        }
        // At most once per step; the average rate stays exact when the interval is longer than a step.
        timer.due = std::max(timer.due + timer.interval, clock_);
        if (!protected_call(0, 1, context)) {
            cancel_timer(id);
            continue;
        }
        const bool stop = lua_isboolean(L, -1) && lua_toboolean(L, -1) == 0;
        lua_pop(L, 1);
        if (stop) cancel_timer(id);
    }
}

std::int64_t Host::add_handler(Handler handler) {
    handlers_.emplace(next_id_, std::move(handler));
    return next_id_++;
}

void Host::remove_handler(std::int64_t id) {
    if (auto it = handlers_.find(id); it != handlers_.end()) {
        unref(it->second.function);
        handlers_.erase(it);
    }
}

void Host::emit(lua_State* state, const std::string& event, int first, int last) {
    std::vector<std::int64_t> ids;
    for (const auto& [id, handler] : handlers_) {
        if (handler.event == event) ids.push_back(id);
    }
    const int arguments = std::max(last - first + 1, 0);
    for (std::int64_t id : ids) {
        auto it = handlers_.find(id);
        if (it == handlers_.end()) continue;
        if (it->second.owned && !alive(it->second.owner)) {
            remove_handler(id);
            continue;
        }
        if (lua_checkstack(state, arguments + 5) == 0) throw Failure("not enough memory");
        const Context context = function_context(it->second.function, "event \"" + event + "\"");
        lua_rawgeti(state, LUA_REGISTRYINDEX, it->second.function);
        for (int i = first; i <= last; ++i)
            lua_pushvalue(state, i);
        if (!protected_call(arguments, 0, context)) remove_handler(id);
        if (timed_out_) return;
    }
}

void Host::end_scene_callbacks() {
    for (auto& [id, timer] : timers_)
        unref(timer.function);
    for (auto& [id, handler] : handlers_)
        unref(handler.function);
    timers_.clear();
    handlers_.clear();
}

}  // namespace maze::script

// maze.window, input, audio, timer, events, save, text, time, log, debug, and `require`.
#include <algorithm>
#include <cmath>
#include <iterator>

#include "convert.hpp"
#include "maze/audio/audio.hpp"
#include "maze/core/log.hpp"
#include "maze/platform/input.hpp"
#include "maze/platform/save_store.hpp"
#include "maze/render2d/text.hpp"

namespace maze::script {
namespace {

// --- maze.input ---

int down(Args& a) { return a.push(a.host.services.input.down(a.text(1, "action"))); }
int pressed(Args& a) { return a.push(a.host.services.input.pressed(a.text(1, "action"))); }
int released(Args& a) { return a.push(a.host.services.input.released(a.text(1, "action"))); }
int axis(Args& a) { return a.push(a.host.services.input.axis(a.text(1, "axis"))); }
int mouse(Args& a) { return a.push(a.host.services.state.view.screen_to_world(a.host.services.input.mouse())); }
int mouse_screen(Args& a) { return a.push(a.host.services.input.mouse()); }
int wheel(Args& a) { return a.push(a.host.services.input.wheel()); }
int mouse_motion(Args& a) { return a.push(a.host.services.input.mouse_motion()); }
int capture_mouse(Args& a) {
    a.host.services.input.capture_mouse(a.boolean(1, "captured"));
    return a.none();
}
int mouse_captured(Args& a) { return a.push(a.host.services.input.mouse_captured()); }
int gamepad_connected(Args& a) { return a.push(a.host.services.input.gamepad_connected()); }

// --- maze.audio ---

int play(Args& a) {
    const AssetId sound = a.asset(1, "sound", "sound");
    constexpr std::string_view kKnown[] = {"volume", "pitch", "loop", "x", "y", "z", "min_distance", "max_distance"};
    const bool three = a.host.in_3d();   // only then is there a listener
    const Options options(a, 2, "options", std::span(kKnown).first(three ? std::size(kKnown) : 3));
    PlayOptions play_options;
    play_options.volume = options.number("volume", 1.0f);
    play_options.pitch = options.number("pitch", 1.0f);
    play_options.loop = options.boolean("loop", false);
    if (play_options.volume < 0.0f) a.fail("options.volume must not be negative");
    if (play_options.pitch <= 0.0f) a.fail("options.pitch must be more than 0");
    const bool x = options.has("x");
    if (three && (x || options.has("y") || options.has("z"))) {
        if (!x || !options.has("y") || !options.has("z")) a.fail("options.x, y and z belong together");
        play_options.position = Vec3{options.number("x", 0.0f), options.number("y", 0.0f), options.number("z", 0.0f)};
    }
    if (three && (options.has("min_distance") || options.has("max_distance"))) {
        if (!x) a.fail("options.min_distance and max_distance need x, y and z");
        SoundRange& range = play_options.range;
        range.min_distance = options.number("min_distance", range.min_distance);
        range.max_distance = options.number("max_distance", std::max(range.max_distance, range.min_distance));
        if (range.min_distance <= 0.0f) a.fail("options.min_distance must be more than 0");
        if (range.max_distance < range.min_distance) a.fail("options.max_distance must not be less than min_distance");
    }
    return a.push(static_cast<std::int64_t>(a.host.services.audio.play(sound, play_options)));
}

VoiceId voice(const Args& a) { return static_cast<VoiceId>(a.integer(1, "voice", "a voice from maze.audio.play")); }

float volume(const Args& a, int i) {
    const float v = a.number(i, "volume");
    if (v < 0.0f) a.fail("volume must not be negative");
    return v;
}

int stop(Args& a) {
    a.host.services.audio.stop(voice(a));
    return a.none();
}

int set_volume(Args& a) {
    const VoiceId id = voice(a);
    a.host.services.audio.set_volume(id, volume(a, 2));
    return a.none();
}

int set_pitch(Args& a) {
    const VoiceId id = voice(a);
    const float pitch = a.number(2, "pitch");
    if (pitch <= 0.0f) a.fail("pitch must be more than 0");
    a.host.services.audio.set_pitch(id, pitch);
    return a.none();
}

int set_position(Args& a) {
    a.need_3d();
    const VoiceId id = voice(a);
    a.host.services.audio.set_position(id, a.vec3(2, "x", "y", "z"));
    return a.none();
}

int level(Args& a) { return a.push(a.host.services.audio.level(voice(a)).value_or(0.0f)); }

int playing(Args& a) { return a.push(a.host.services.audio.playing(voice(a))); }

int play_music(Args& a) {
    const AssetId sound = a.asset(1, "sound", "sound");
    const Options options(a, 2, "options", {"volume", "fade", "loop"});
    const float level = options.number("volume", 1.0f);
    const float fade = options.number("fade", 0.0f);
    if (level < 0.0f || fade < 0.0f) a.fail("options.volume and fade must not be negative");
    a.host.services.audio.play_music(sound, level, fade, options.boolean("loop", true));
    return a.none();
}

int stop_music(Args& a) {
    const float fade = a.absent(1) ? 0.0f : a.number(1, "fade");
    if (fade < 0.0f) a.fail("fade must not be negative");
    a.host.services.audio.stop_music(fade);
    return a.none();
}

int set_master_volume(Args& a) {
    a.host.services.audio.set_master_volume(std::min(volume(a, 1), 1.0f));
    return a.none();
}
int set_sfx_volume(Args& a) {
    a.host.services.audio.set_bus_volume(AudioBus::Sfx, std::min(volume(a, 1), 1.0f));
    return a.none();
}
int set_music_volume(Args& a) {
    a.host.services.audio.set_bus_volume(AudioBus::Music, std::min(volume(a, 1), 1.0f));
    return a.none();
}

// --- maze.timer and maze.events ---

int reference(const Args& a, int i) {
    lua_pushvalue(a.L, i);
    return luaL_ref(a.L, LUA_REGISTRYINDEX);
}

int add_timer(Args& a, bool repeat) {
    const double seconds = a.finite(1, "seconds");
    if (seconds < 0.0) a.fail("seconds must not be negative");
    a.function(2, "fn");
    Timer timer;
    timer.repeat = repeat;
    timer.owned = !a.absent(3);
    if (timer.owned) timer.owner = a.entity(3, "owner");
    timer.function = reference(a, 2);
    return a.push(a.host.add_timer(timer, seconds));
}
int after(Args& a) { return add_timer(a, false); }
int every(Args& a) { return add_timer(a, true); }

int cancel(Args& a) {
    a.host.cancel_timer(a.integer(1, "timer", "a timer from maze.timer.after or every"));
    return a.none();
}

int on(Args& a) {
    Handler handler;
    handler.event = a.text(1, "name");
    a.function(2, "fn");
    handler.owned = !a.absent(3);
    if (handler.owned) handler.owner = a.entity(3, "owner");
    handler.function = reference(a, 2);
    return a.push(a.host.add_handler(std::move(handler)));
}

int off(Args& a) {
    a.host.remove_handler(a.integer(1, "handler", "a handler from maze.events.on"));
    return a.none();
}

int emit(Args& a) {
    const std::string name(a.text(1, "name"));
    a.host.emit(a.L, name, 2, lua_gettop(a.L));
    return a.none();
}

// --- maze.save ---

std::string slot(const Args& a) {
    std::string name(a.text(1, "slot"));
    if (!SaveStore::is_valid_slot(name)) {
        a.fail("\"" + name + "\" is not a valid slot name: use 1 to 64 letters, digits, _ or -");
    }
    return name;
}

int write(Args& a) {
    const std::string name = slot(a);
    a.table(2, "data");
    const std::string text = to_json(a.host, a.L, 2, "data").dump(2);
    const Result<void> result = a.host.services.saves.write(name, text);
    return result ? a.push(true) : a.nil(result.error());
}

int read(Args& a) {
    const std::string name = slot(a);
    const Result<std::optional<std::string>> text = a.host.services.saves.read(name);
    if (!text) return a.nil(text.error());
    if (!text.value()) return a.nil();
    const Result<Json> data = parse_json(*text.value(), name + ".json");
    if (!data) return a.nil(data.error());
    if (!data.value().is_structured()) return a.nil(name + ".json does not contain a table");
    const int top = lua_gettop(a.L);
    try {
        push_json(a.L, data.value());
    } catch (const Failure& e) {
        lua_settop(a.L, top);
        return a.nil(e.what());
    }
    return 1;
}

int exists(Args& a) { return a.push(a.host.services.saves.exists(slot(a))); }

int remove(Args& a) {
    const Result<void> result = a.host.services.saves.remove(slot(a));
    return result ? a.push(true) : a.nil(result.error());
}

int list(Args& a) {
    lua_newtable(a.L);
    lua_Integer i = 0;
    for (const std::string& name : a.host.services.saves.list()) {
        a.push(name);
        lua_rawseti(a.L, -2, ++i);
    }
    return 1;
}

// --- maze.text ---

int text_length(Args& a) { return a.push(static_cast<std::int64_t>(grapheme_ends(a.text(1, "text")).size())); }

int text_sub(Args& a) {
    const std::string_view text = a.text(1, "text");
    std::int64_t first = a.whole_number(2, "first");
    std::int64_t last = a.absent(3) ? -1 : a.whole_number(3, "last");
    const std::vector<std::size_t> ends = grapheme_ends(text);
    // The rules of string.sub: counted from 1, negative numbers count from the end.
    const auto count = static_cast<std::int64_t>(ends.size());
    if (first < 0) first = std::max<std::int64_t>(first < -count ? 1 : count + first + 1, 1);
    first = std::max<std::int64_t>(first, 1);
    if (last < 0) last = last < -count ? 0 : count + last + 1;
    last = std::min(last, count);
    if (first > last) return a.push(std::string_view());
    const std::size_t begin = first == 1 ? 0 : ends[static_cast<std::size_t>(first - 2)];
    return a.push(text.substr(begin, ends[static_cast<std::size_t>(last - 1)] - begin));
}

// --- maze.time ---

int now(Args& a) { return a.push(a.host.services.state.time); }
int step(Args& a) { return a.push(a.host.services.state.step_seconds); }
int fps(Args& a) { return a.push(a.host.services.state.fps); }

// --- maze.graphics ---

void need_graphics(const Args& a) {
    if (!a.host.services.graphics_settings || !a.host.services.set_graphics_settings) {
        a.fail("works only in 3D projects, and project.json does not say \"dimension\": \"3d\"");
    }
}

int get_graphics(Args& a) {
    need_graphics(a);
    Json settings = a.host.services.graphics_settings();
    if (!settings.contains("quality")) settings["quality"] = "high";   // so that a menu has something to show
    push_json(a.L, settings);
    return 1;
}

int set_graphics(Args& a) {
    need_graphics(a);
    a.table(1, "settings");
    const Json changes = to_json(a.host, a.L, 1, "settings");
    if (!changes.is_object()) a.fail("settings must have names as keys");
    Json settings = a.host.services.graphics_settings();
    for (const auto& [key, value] : changes.items()) {
        const double number = value.is_number_float() ? value.get<double>() : 0.5;
        // Lua calculates 512.0 where a whole number is needed.
        const bool whole = number == std::floor(number) && std::abs(number) < 1e15;
        settings[key] = whole ? Json(static_cast<std::int64_t>(number)) : value;
    }
    if (const Result<void> done = a.host.services.set_graphics_settings(settings); !done) a.fail(done.error());
    return a.none();
}

int reset_graphics(Args& a) {
    need_graphics(a);
    if (const Result<void> done = a.host.services.set_graphics_settings(a.host.project_graphics); !done) {
        a.fail(done.error());
    }
    return a.none();
}

// --- maze.water ---

std::optional<WaterPlace> water_place(Args& a) {
    if (!a.host.services.water_at)
        a.fail("works only in 3D projects, and project.json does not say \"dimension\": \"3d\"");
    return a.host.services.water_at(a.vec3(1, "x", "y", "z"));
}
int water_height(Args& a) {
    const std::optional<WaterPlace> water = water_place(a);
    if (water) return a.push(water->height);
    lua_pushnil(a.L);
    return 1;
}
int water_at(Args& a) {
    const std::optional<WaterPlace> water = water_place(a);
    if (water) {
        push_json(a.L, Json{{"height", water->height},
                            {"normal_x", water->normal.x},
                            {"normal_y", water->normal.y},
                            {"normal_z", water->normal.z},
                            {"flow_x", water->flow.x},
                            {"flow_z", water->flow.z}});
    } else {
        lua_pushnil(a.L);
    }
    return 1;
}

// --- maze.window ---

int fullscreen(Args& a) { return a.push(a.host.services.state.fullscreen); }
int set_fullscreen(Args& a) {
    a.host.services.state.fullscreen = a.boolean(1, "on");
    return a.none();
}
int focused(Args& a) { return a.push(a.host.services.state.focused); }

// --- maze.debug ---

int show_colliders(Args& a) {
    a.host.services.state.show_colliders = a.boolean(1, "show");
    return a.none();
}
int colliders_shown(Args& a) { return a.push(a.host.services.state.show_colliders); }

// --- maze.log ---

// Joins its arguments with spaces. Converting them can run Lua code (__tostring), so this is a plain Lua
// function without C++ objects.
int write_log(lua_State* L) {
    const int count = lua_gettop(L);
    luaL_checkstack(L, count + 5, "too many arguments");
    luaL_Buffer buffer;
    for (int i = 1; i <= count; ++i) {
        luaL_tolstring(L, i, nullptr);
        lua_replace(L, i);
    }
    luaL_buffinit(L, &buffer);
    for (int i = 1; i <= count; ++i) {
        if (i > 1) luaL_addchar(&buffer, ' ');
        std::size_t size = 0;
        const char* text = lua_tolstring(L, i, &size);
        luaL_addlstring(&buffer, text, size);
    }
    luaL_pushresult(&buffer);
    std::size_t size = 0;
    const char* text = lua_tolstring(L, -1, &size);
    const auto level = static_cast<log::Level>(lua_tointeger(L, lua_upvalueindex(1)));
    if (log::enabled(level)) log::write(level, to_valid_utf8({text, size}));
    return 0;
}

// --- require ---

// Returns the module's value and false, or the function that makes it and true.
int prepare_module(Args& a) {
    const AssetId id = a.asset(1, "id", "script");
    lua_settop(a.L, 1);
    Module& module = a.host.modules[id];
    if (module.loaded) {
        lua_rawgeti(a.L, LUA_REGISTRYINDEX, module.value);
        a.push(false);
        return 2;
    }
    if (module.loading) a.fail("\"" + id.str() + "\" requires itself, directly or through another script");
    module.source = a.host.load_source(id);
    a.host.push_chunk(a.L, id, module.source->text);
    module.loading = true;
    a.push(true);
    return 2;
}

// (id, ok, value): stores the value of a module that was run.
int finish_module(Args& a) {
    Module& module = a.host.modules[AssetId(a.text(1, "id"))];
    module.loading = false;
    if (lua_toboolean(a.L, 2) == 0) return 0;
    if (lua_isnil(a.L, 3)) {
        lua_pushboolean(a.L, 1);
        lua_replace(a.L, 3);
    }
    module.value = reference(a, 3);
    module.loaded = true;
    return 0;
}

constexpr Binding kPrepareModule = {"require", prepare_module};
constexpr Binding kFinishModule = {"require", finish_module};

// A plain Lua function: the module's code may raise errors.
int require(lua_State* L) {
    lua_settop(L, 1);
    lua_pushcfunction(L, Host::message_handler);   // 2
    push_binding(L, kPrepareModule);
    lua_pushvalue(L, 1);
    lua_call(L, 1, 2);   // 3 and 4
    const bool run = lua_toboolean(L, 4) != 0;
    lua_settop(L, 3);
    if (run) {
        const int status = lua_pcall(L, 0, 1, 2);   // 3: value or error
        push_binding(L, kFinishModule);
        lua_pushvalue(L, 1);
        lua_pushboolean(L, status == LUA_OK ? 1 : 0);
        lua_pushvalue(L, 3);
        lua_call(L, 3, 0);
        if (status != LUA_OK) return lua_error(L);
        lua_settop(L, 1);
        return require(L);
    }
    return 1;
}

constexpr Binding kInput[] = {
    {"maze.input.down", down},
    {"maze.input.pressed", pressed},
    {"maze.input.released", released},
    {"maze.input.axis", axis},
    {"maze.input.mouse", mouse},
    {"maze.input.mouse_screen", mouse_screen},
    {"maze.input.wheel", wheel},
    {"maze.input.gamepad_connected", gamepad_connected},
    {"maze.input.mouse_motion", mouse_motion},
    {"maze.input.capture_mouse", capture_mouse},
    {"maze.input.mouse_captured", mouse_captured},
};
constexpr Binding kAudio[] = {
    {"maze.audio.play", play},
    {"maze.audio.stop", stop},
    {"maze.audio.set_volume", set_volume},
    {"maze.audio.set_pitch", set_pitch},
    {"maze.audio.set_position", set_position},
    {"maze.audio.playing", playing},
    {"maze.audio.level", level},
    {"maze.audio.play_music", play_music},
    {"maze.audio.stop_music", stop_music},
    {"maze.audio.set_master_volume", set_master_volume},
    {"maze.audio.set_sfx_volume", set_sfx_volume},
    {"maze.audio.set_music_volume", set_music_volume},
};
constexpr Binding kTimer[] = {
    {"maze.timer.after", after},
    {"maze.timer.every", every},
    {"maze.timer.cancel", cancel},
};
constexpr Binding kEvents[] = {
    {"maze.events.on", on},
    {"maze.events.off", off},
    {"maze.events.emit", emit},
};
constexpr Binding kSave[] = {
    {"maze.save.write", write},   {"maze.save.read", read}, {"maze.save.exists", exists},
    {"maze.save.delete", remove}, {"maze.save.list", list},
};
constexpr Binding kText[] = {
    {"maze.text.length", text_length},
    {"maze.text.sub", text_sub},
};
constexpr Binding kTime[] = {
    {"maze.time.now", now},
    {"maze.time.step", step},
    {"maze.time.fps", fps},
};
constexpr Binding kGraphics[] = {
    {"maze.graphics.get", get_graphics},
    {"maze.graphics.set", set_graphics},
    {"maze.graphics.reset", reset_graphics},
};
constexpr Binding kWater[] = {
    {"maze.water.height", water_height},
    {"maze.water.at", water_at},
};
constexpr Binding kWindow[] = {
    {"maze.window.fullscreen", fullscreen},
    {"maze.window.set_fullscreen", set_fullscreen},
    {"maze.window.focused", focused},
};
constexpr Binding kDebug[] = {
    {"maze.debug.show_colliders", show_colliders},
    {"maze.debug.colliders_shown", colliders_shown},
};

}  // namespace

void add_service_api(sol::state& lua, sol::table& maze) {
    const auto add = [&](const char* name, std::span<const Binding> bindings) {
        sol::table table = maze.create_named(name);
        add_bindings(table, bindings);
    };
    add("input", kInput);
    add("audio", kAudio);
    add("timer", kTimer);
    add("events", kEvents);
    add("save", kSave);
    add("text", kText);
    add("time", kTime);
    add_math_api(maze);
    add("graphics", kGraphics);
    add("water", kWater);
    add("window", kWindow);
    add("debug", kDebug);

    lua_State* L = lua.lua_state();
    maze.push(L);
    lua_newtable(L);
    for (const auto& [name, level] : {std::pair{"debug", log::Level::Debug}, std::pair{"info", log::Level::Info},
                                      std::pair{"warn", log::Level::Warn}, std::pair{"error", log::Level::Error}}) {
        lua_pushinteger(L, static_cast<lua_Integer>(level));
        lua_pushcclosure(L, write_log, 1);
        if (level == log::Level::Info) {
            lua_pushvalue(L, -1);
            lua_setglobal(L, "print");
        }
        lua_setfield(L, -2, name);
    }
    lua_setfield(L, -2, "log");
    lua_pop(L, 1);
    lua_register(L, "require", require);
}

}  // namespace maze::script

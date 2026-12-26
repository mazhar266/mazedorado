-- Every function that docs/lua-api.md promised in version 2.0. Do not remove names: games use them.
return {
    maze = { "spawn", "create", "find", "find_all", "quit" },
    entity = {
        "valid", "destroy", "name", "set_name", "has_tag", "add_tag", "remove_tag",
        "position", "set_position", "teleport", "rotation", "set_rotation", "scale", "set_scale",
        "velocity", "set_velocity", "apply_impulse", "apply_force", "mass", "play",
        "has", "get", "set", "add", "remove", "script", "call",
    },
    ["maze.input"] = { "down", "pressed", "released", "axis", "mouse", "mouse_screen", "wheel", "gamepad_connected" },
    ["maze.physics"] = { "raycast", "overlap_box", "overlap_circle", "set_gravity", "gravity" },
    ["maze.audio"] = {
        "play", "stop", "set_volume", "playing", "play_music", "stop_music",
        "set_master_volume", "set_sfx_volume", "set_music_volume",
    },
    ["maze.scene"] = { "load", "loading", "current", "set_paused", "paused" },
    ["maze.camera"] = { "to_world", "to_screen", "bounds", "screen_size" },
    ["maze.tilemap"] = { "size", "objects", "tile", "solid" },
    ["maze.timer"] = { "after", "every", "cancel" },
    ["maze.events"] = { "on", "off", "emit" },
    ["maze.save"] = { "write", "read", "exists", "delete", "list" },
    ["maze.text"] = { "length", "sub" },
    ["maze.time"] = { "now", "step", "fps" },
    ["maze.math"] = { "clamp", "lerp", "length", "distance", "normalize", "angle", "direction" },
    ["maze.log"] = { "debug", "info", "warn", "error" },
    ["maze.debug"] = { "show_colliders", "colliders_shown" },

    -- Lua itself: what scripts can use, and what they cannot.
    available = {
        "assert", "error", "ipairs", "next", "pairs", "pcall", "print", "rawequal", "rawget", "rawlen", "rawset",
        "require", "select", "setmetatable", "getmetatable", "tonumber", "tostring", "type", "xpcall",
        "math.floor", "math.random", "math.randomseed", "string.format", "string.gsub", "table.concat", "table.sort",
        "utf8.char", "utf8.codes", "utf8.len", "coroutine.create", "coroutine.wrap", "coroutine.yield",
        "os.time", "os.date", "os.clock", "os.difftime",
    },
    missing = {
        "io", "debug", "package", "load", "loadfile", "dofile", "loadstring", "collectgarbage", "string.dump",
        "os.execute", "os.remove", "os.getenv", "os.exit",
    },
}

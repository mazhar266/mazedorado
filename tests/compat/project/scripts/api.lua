-- Calls every function of the version 2 Lua API and checks what it returns.
-- The input comes from tests/compat/input.json, the saved game from tests/compat/saves.
local inventory = require("scripts/inventory")

local Api = { runs_when_paused = true, properties = { answer = 42 } }

local called = {}

-- maze with a note of every function that is called.
local function recorded(name, functions)
    return setmetatable({}, { __index = function(_, key)
        local fn = functions[key]
        assert(type(fn) == "function", name .. "." .. key .. " is missing")
        return function(...)
            called[name .. "." .. key] = true
            return fn(...)
        end
    end })
end

local api = {}
for name, functions in pairs(inventory) do
    if name:find("^maze%.") then api[name:sub(6)] = recorded(name, maze[name:sub(6)]) end
end
local world = recorded("maze", maze)

-- call(e, "name", ...) is e:name(...)
local function call(e, name, ...)
    called["entity." .. name] = true
    return e[name](e, ...)
end

local function near(a, b, tolerance) return math.abs(a - b) <= (tolerance or 0.01) end
local function check(what, ok, ...)
    if not ok then
        local values = {}
        for i = 1, select("#", ...) do values[i] = tostring((select(i, ...))) end
        error(what .. " failed: " .. table.concat(values, ", "), 2)
    end
end
local function check2(what, x, y, want_x, want_y, tolerance)
    if not (near(x, want_x, tolerance) and near(y, want_y, tolerance)) then
        error(("%s failed: %s, %s instead of %s, %s"):format(what, x, y, want_x, want_y), 2)
    end
end
local function refuses(what, part, fn, ...)
    local ok, message = pcall(fn, ...)
    check(what .. " must be refused", not ok)
    check(what, tostring(message):find(part, 1, true), message)
end
local function wait(steps)
    for _ = 1, steps do coroutine.yield() end
end

local function lookup(path)
    local value = _G
    for part in path:gmatch("[^.]+") do
        value = type(value) == "table" and value[part] or nil
    end
    return value
end

local function test_inventory(self)
    for name, functions in pairs(inventory) do
        local place = name == "entity" and self.entity or name:find("^maze") and lookup(name) or nil
        if place then
            for _, fn in ipairs(functions) do check(name .. "." .. fn, type(place[fn]) == "function", place[fn]) end
        end
    end
    for _, name in ipairs(inventory.available) do check(name, type(lookup(name)) == "function") end
    for _, name in ipairs(inventory.missing) do check(name .. " must be missing", lookup(name) == nil) end
    refuses("__gc", "__gc", setmetatable, {}, { __gc = function() end })
    check("print", print ~= nil)
    print("printed", 1, true)
end

function Api:run()
    test_inventory(self)
    maze.state.kept = "kept"
    maze.state.module_runs = require("scripts/module").runs
    check("the startup script", maze.state.started == 1, maze.state.started)
    check("own properties", self.properties.answer == 42)

    -- Entities
    local e = world.spawn("prefabs/probe", {
        x = 10, y = 20, rotation = 30, velocity_x = 1, velocity_y = 2, name = "spawned", tags = { "a", "b" },
        properties = { speed = 9, more = { 1, 2 } }, components = { Sprite = { layer = 6 } },
    })
    check("valid", call(e, "valid") == true)
    local x, y = call(e, "position")
    check2("position", x, y, 10, 20)
    check("z of the prefab", call(e, "get", "Transform", "position")[3] == 4)
    check("rotation", near(call(e, "rotation"), 30))
    x, y = call(e, "velocity")
    check2("velocity", x, y, 1, 2)
    check("name", call(e, "name") == "spawned")
    check("tags", call(e, "has_tag", "a") and call(e, "has_tag", "b") and not call(e, "has_tag", "probe"))
    check("components option", call(e, "get", "Sprite", "layer") == 6)
    local script = call(e, "script")
    check("properties", script.properties.speed == 9 and script.properties.label == "probe" and script.properties.more[2] == 2)
    check("the script knows its entity", script.entity == e)
    refuses("an unknown option", "unknown key", maze.spawn, "prefabs/probe", { z = 1 })
    refuses("an unknown asset", "there is no asset", maze.spawn, "prefabs/none")

    call(e, "set_name", "changed")
    check("find", world.find("changed") == e and world.find("spawned") == nil)
    call(e, "add_tag", "c")
    check("find_all", #world.find_all("c") == 1 and #world.find_all("nothing") == 0)
    call(e, "remove_tag", "c")
    check("remove_tag", not call(e, "has_tag", "c"))
    call(e, "set_position", 11, 21)
    x, y = call(e, "position")
    check2("set_position", x, y, 11, 21)
    call(e, "teleport", 200, 20)
    x, y = call(e, "position")
    check2("teleport", x, y, 200, 20)
    call(e, "set_rotation", -45)
    check("set_rotation", near(call(e, "rotation"), -45))
    call(e, "set_rotation", 0)
    call(e, "set_scale", 2, 3)
    x, y = call(e, "scale")
    check2("set_scale", x, y, 2, 3)
    call(e, "set_scale", 1, 1)

    -- Components
    check("has", call(e, "has", "Sprite") and not call(e, "has", "Shape"))
    check("get without the component", call(e, "get", "Shape") == nil)
    call(e, "add", "Shape", { size = { 3, 4 } })
    call(e, "set", "Shape", { color = { 1, 2, 3 }, shape = "circle" })
    local shape = call(e, "get", "Shape")
    check("Shape", shape.size[1] == 3 and shape.size[2] == 4 and shape.color[4] == 255 and shape.shape == "circle"
        and shape.filled == true and shape.space == "world")
    call(e, "remove", "Shape")
    check("remove", not call(e, "has", "Shape"))
    refuses("set without the component", "use add", e.set, e, "Shape", {})
    refuses("an unknown field", "foo", e.set, e, "Sprite", { foo = 1 })
    call(e, "set", "Script", { properties = { speed = 10 } })
    check("properties through set", script.properties.speed == 10)
    local sum, speed = call(e, "call", "add", 2, 3)
    check("call", sum == 5 and speed == 10, sum, speed)
    check("call of nothing", call(e, "call", "nothing") == nil)

    local made = world.create({ name = "made", tags = { "t" }, components = { Transform = { position = { 1, 2 }, rotation = 90 } } })
    check("create", made:rotation() == 90 and made:has_tag("t") and made:script() == nil)
    local from_prefab = world.create({ prefab = "prefabs/crate", components = { Transform = { position = { 60, 20 } } } })
    check("create from a prefab", from_prefab:name() == "crate")
    refuses("an unknown component", "Foo", maze.create, { components = { Foo = {} } })
    from_prefab:destroy()

    check("on_start is one step later", script.notes == nil)
    wait(2)
    check("order of the callbacks", table.concat(script.notes, " ") == "start update late", table.concat(script.notes or {}, " "))
    check("dt", near(script.updated, 0.02, 1e-6) and near(script.late, 0.02, 1e-6), script.updated)

    -- Movement and physics. 20 units are one meter, so 8 x 8 units have the mass 0.16.
    call(e, "set_velocity", 0, 0)
    e:teleport(200, 20)
    check("mass", near(call(e, "mass"), 0.16, 0.001), call(e, "mass"))
    call(e, "apply_impulse", 1.6, 0)
    wait(1)
    check("apply_impulse", near(e:velocity(), 10, 0.1), e:velocity())
    e:set_velocity(0, 0)
    call(e, "apply_force", 80, 0)
    wait(1)
    check("apply_force", near(e:velocity(), 10, 0.1), e:velocity())
    e:set_velocity(50, 0)
    local before = e:position()
    wait(10)
    check("a velocity in units per second", near(e:position() - before, 10, 0.1), e:position() - before)
    e:set_velocity(0, 0)

    x, y = api.physics.gravity()
    check2("gravity", x, y, 0, 200)
    local crate = maze.spawn("prefabs/crate", { x = 120, y = 60, name = "falling" })
    wait(60)
    x, y = crate:position()
    check2("a crate that fell on the floor", x, y, 120, 91, 0.2)
    crate:destroy()
    wait(1)
    api.physics.set_gravity(0, 0)

    local floor, area = maze.find("floor"), maze.find("area")
    local hit = api.physics.raycast(100, 0, 100, 200)
    check("raycast", hit.entity == floor and near(hit.x, 100) and near(hit.y, 95, 0.05) and near(hit.normal_x, 0)
        and near(hit.normal_y, -1) and near(hit.distance, 95, 0.05), hit.y)
    check("raycast that ignores", maze.physics.raycast(100, 0, 100, 200, { ignore = floor }) == nil)
    check("raycast with sensors", maze.physics.raycast(100, 0, 100, 200, { sensors = true }).entity == area)
    check("raycast with layers", maze.physics.raycast(100, 0, 100, 200, { layers = { "area" } }) == nil)
    check("overlap_box", #api.physics.overlap_box(100, 100, 10, 10) == 1 and #maze.physics.overlap_box(0, 0, 1, 1) == 0)
    check("overlap_circle", api.physics.overlap_circle(100, 40, 5, { sensors = true })[1] == area)

    -- Contacts
    e:teleport(100, 80)
    e:set_velocity(0, 100)
    wait(20)
    local contact = script.began and script.began.contact
    check("on_contact_begin", contact and script.began.other == floor and contact.sensor == false)
    check2("contact normal", contact.normal_x, contact.normal_y, 0, -1)
    check("contact position", near(contact.y, 95, 1), contact.y)
    e:teleport(100, 40)
    wait(3)
    check("on_contact_end", script.ended and script.ended.valid == true)
    check("a sensor", script.began.other == area and script.began.contact.sensor == true and script.began.contact.x == nil)
    e:set_velocity(0, 0)
    e:teleport(200, 20)

    -- Animation: two frames at 25 per second
    call(e, "play", "once")
    check("play", e:get("SpriteAnimation", "clip") == "once" and script.animation_ended == nil)
    wait(2)
    check("Sprite.region", e:get("Sprite", "region")[2] == 8, e:get("Sprite", "region")[2])
    wait(4)
    check("on_animation_end", script.animation_ended == "once", script.animation_ended)
    call(e, "play", "walk", true)
    refuses("an unknown clip", "has no clip", e.play, e, "none")

    -- Audio
    local voice = api.audio.play("sounds/beep", { volume = 0.5, pitch = 1.5, loop = true })
    api.audio.set_volume(voice, 0.2)
    check("playing", type(api.audio.playing(voice)) == "boolean")
    api.audio.stop(voice)
    check("stop", maze.audio.playing(voice) == false)
    maze.audio.play("sounds/mp3")
    maze.audio.play("sounds/flac")
    api.audio.play_music("music/tone", { volume = 0.5, fade = 0.1, loop = true })
    api.audio.set_master_volume(0.5)
    api.audio.set_sfx_volume(0.5)
    api.audio.set_music_volume(0.5)
    api.audio.stop_music(0.1)
    refuses("a wrong pitch", "pitch", maze.audio.play, "sounds/beep", { pitch = 0 })

    -- Camera: centre 120, 67.5 and zoom 2 on a screen of 240 x 135
    x, y = api.camera.screen_size()
    check2("screen_size", x, y, 240, 135)
    x, y = api.camera.to_world(0, 0)
    check2("to_world", x, y, 60, 33.75)
    x, y = api.camera.to_screen(120, 67.5)
    check2("to_screen", x, y, 120, 67.5)
    local width, height
    x, y, width, height = api.camera.bounds()
    check2("bounds", x, y, 60, 33.75)
    check2("size of the bounds", width, height, 120, 67.5)

    -- Tilemap: 6 x 4 tiles of 8 units at 1000, 1000, twice as large
    local map = maze.find("map")
    x, y = api.tilemap.size(map)
    check2("size", x, y, 96, 64)
    check("tile", api.tilemap.tile(map, "ground", 1017, 1001) == 2 and maze.tilemap.tile(map, "ground", 1001, 1017) == 9
        and maze.tilemap.tile(map, "ground", 0, 0) == 0 and maze.tilemap.tile(map, "none", 1001, 1001) == 0)
    check("solid", api.tilemap.solid(map, 1001, 1062) and maze.tilemap.solid(map, 1001, 1040)
        and maze.tilemap.solid(map, 1050, 1017) and not maze.tilemap.solid(map, 1001, 1001))
    local things = api.tilemap.objects(map, "things")
    check("objects", #things == 3 and #maze.tilemap.objects(map, "none") == 0)
    local door, slope = things[1], things[2]
    check("an object", door.id == 1 and door.name == "door" and door.type == "exit" and door.width == 16 and door.height == 8
        and door.properties.to == "scenes/second" and door.properties.count == 3 and door.properties.open == true
        and door.properties.weight == 1.5)
    check2("place of an object", door.x, door.y, 1024, 1036)
    check("a turned object", slope.type == "ramp" and slope.rotation == 90)
    check2("place of a turned object", slope.x, slope.y, 1044, 1040)
    check("a map is found as its entity", maze.physics.overlap_box(1008, 1056, 4, 4)[1] == map)

    -- Timers and events
    local fired, repeated = {}, 0
    api.timer.after(0.1, function() fired.once = maze.time.now() end)
    api.timer.cancel(maze.timer.after(0.05, function() fired.cancelled = true end))
    api.timer.every(0.04, function()
        repeated = repeated + 1
        return repeated < 3
    end)
    local owner = maze.spawn("prefabs/crate", { x = 220, y = 120 })
    maze.timer.after(0.1, function() fired.owned = true end, owner)
    owner:destroy()
    local start = api.time.now()
    wait(12)
    check("after", fired.once and near(fired.once - start, 0.1, 0.021), fired.once)
    check("cancel and owner", not fired.cancelled and not fired.owned)
    check("every", repeated == 3, repeated)
    check("now", near(maze.time.now() - start, 0.24, 1e-6))
    check("step", near(api.time.step(), 0.02, 1e-9))
    check("fps", type(api.time.fps()) == "number")

    maze.state.pings = 0
    api.events.on("ping", function() maze.state.pings = maze.state.pings + 1 end)
    local sum_of = 0
    local handler = maze.events.on("add", function(a, b) sum_of = sum_of + a + b end)
    api.events.emit("add", 2, 3)
    api.events.off(handler)
    maze.events.emit("add", 2, 3)
    check("events", sum_of == 5, sum_of)

    -- Saved games
    local old = api.save.read("old-game")
    check("a saved game of version 2.0", old and old.name == "খেলা" and old.position.y == -3.25 and old.list[2] == 2.5
        and old.list[4] == true and next(old.empty) == nil)
    check("write", api.save.write("new", { a = { 1, 2 }, b = "ß", c = false, d = {} }) == true)
    local data = maze.save.read("new")
    check("read", data.a[2] == 2 and data.b == "ß" and data.c == false and next(data.d) == nil)
    check("exists", api.save.exists("new") and not maze.save.exists("other"))
    check("list", table.concat(api.save.list(), " ") == "new old-game", table.concat(maze.save.list(), " "))
    check("delete", api.save.delete("new") == true and not maze.save.exists("new"))
    check("read of nothing", maze.save.read("new") == nil)
    refuses("a path as slot", "slot", maze.save.write, "../x", {})

    -- Text, numbers and the log
    check("length", api.text.length("aäক্ষ") == 3, maze.text.length("aäক্ষ"))
    check("sub", api.text.sub("aäক্ষ", 2, 2) == "ä" and maze.text.sub("aäক্ষ", -1) == "ক্ষ")
    check("clamp", api.math.clamp(5, 0, 3) == 3 and maze.math.clamp(-1, 0, 3) == 0)
    check("lerp", api.math.lerp(10, 20, 0.25) == 12.5)
    check("length and distance", api.math.length(3, 4) == 5 and api.math.distance(1, 1, 4, 5) == 5)
    x, y = api.math.normalize(0, -2)
    check2("normalize", x, y, 0, -1, 0)
    check("angle", near(api.math.angle(0, 1), 90, 1e-9) and maze.math.angle(1, 0) == 0)
    x, y = api.math.direction(90)
    check2("direction", x, y, 0, 1, 0)
    api.log.debug("debug")
    api.log.info("info", 1, nil, true)
    api.log.warn("a warning is not an error")
    called["maze.log.error"] = type(maze.log.error) == "function"   -- calling it would fail the test run

    check("colliders_shown", api.debug.colliders_shown() == false)
    api.debug.show_colliders(true)
    check("show_colliders", maze.debug.colliders_shown() == true)
    maze.debug.show_colliders(false)

    -- The end of an entity
    e:set_name("victim")
    call(e, "destroy")
    check("destroy", not e:valid() and maze.state.destroyed == "victim" and maze.find("victim") == nil)
    refuses("a destroyed entity", "destroyed", e.position, e)
    check("entities as keys", ({ [floor] = 1 })[maze.find("floor")] == 1)

    -- Pause: only scripts with runs_when_paused go on
    local still = maze.spawn("prefabs/probe", { x = 220, y = 20 })
    api.scene.set_paused(true)
    check("paused", api.scene.paused() == true)
    wait(1)
    local time = maze.time.now()
    wait(5)
    check("time stands still", maze.time.now() == time)
    check("other scripts stand still", still:script().notes == nil or #still:script().notes <= 3)
    maze.scene.set_paused(false)
    wait(2)
    check("time goes on", maze.time.now() > time)

    -- Input was noted in on_update while the rest ran.
    local input = self.input
    check("pressed and released", input.pressed == 1 and input.released == 1 and input.down == 4,
        input.pressed, input.released, input.down)
    check("axis", input.right == 4 and near(input.left, -4), input.right, input.left)
    x, y = api.input.mouse_screen()
    check2("mouse_screen", x, y, 120, 60)
    x, y = api.input.mouse()
    check2("mouse", x, y, 120, 63.75)
    check("wheel", api.input.wheel() == 0)
    check("gamepad_connected", type(api.input.gamepad_connected()) == "boolean")

    -- Scenes
    check("current", api.scene.current() == "scenes/api" and api.scene.loading() == false)
    maze.state.pings_before = maze.state.pings
    api.scene.load("scenes/second")
    check("loading", maze.scene.loading() == true)
    called["maze.quit"] = type(maze.quit) == "function"   -- called by scripts/second

    local count, forgotten = 0, {}
    for name, functions in pairs(inventory) do
        if name == "entity" or name:find("^maze") then
            for _, fn in ipairs(functions) do
                count = count + 1
                if not called[name .. "." .. fn] then forgotten[#forgotten + 1] = name .. "." .. fn end
            end
        end
    end
    check("a test for every function", #forgotten == 0, table.concat(forgotten, ", "))
    maze.log.info("compat: " .. count .. " functions passed")
end

function Api:on_start()
    self.input = { pressed = 0, released = 0, down = 0, left = 0, right = 0 }
    self.test = coroutine.create(function() self:run() end)
end

function Api:on_update()
    local input, now = self.input, api.input
    if now.pressed("fire") then input.pressed = input.pressed + 1 end
    if now.released("fire") then input.released = input.released + 1 end
    if now.down("fire") then input.down = input.down + 1 end
    local x = now.axis("move_x")
    if x > 0 then input.right = input.right + x else input.left = input.left + x end

    if coroutine.status(self.test) == "suspended" then
        local ok, message = coroutine.resume(self.test)
        if not ok then error(message, 0) end
    end
end

return Api

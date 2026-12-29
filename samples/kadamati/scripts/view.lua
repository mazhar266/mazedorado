-- What one sees of the car: body, wheels, lamps, dust, water, tracks on the ground, and the car of the best run.
local Car = require("scripts/car")
local Game = require("scripts/game")
local clamp = maze.math.clamp
local degrees = 57.29577951308232
local View = {}

local function emitter(fields, parent)
    local e = { rate = 0, max_particles = 260, lifetime_random = 0.4, speed_random = 0.5, size_random = 0.5, lit = true, softness = 0.5 }
    for k, v in pairs(fields) do e[k] = v end
    return maze.create({ name = "effect", parent = parent, components = { Transform = { position = { 0, -100, 0 } }, ParticleEmitter3D = e } })
end

local tracks = 300 -- pieces of tyre track; the oldest one is used again

function View.start()
    View.car = maze.find("car")
    View.wheels, View.last = {}, {}
    for i = 1, 4 do View.wheels[i] = maze.find("wheel_" .. i) end
    View.ghost = maze.find("ghost")
    View.dust, View.clods, View.spray = {}, {}, {}
    for i = 1, 2 do
        View.dust[i] = emitter({ box = { 0.3, 0.1, 0.4 }, spread = 40, speed = 1.6, lifetime = 1.7, drag = 1.6, wind = { 0.5, 0.35, 0.2 }, gravity = -0.25, size_start = 0.5, size_end = 3.2, texture = "images/smoke",
            color_start = { 196, 134, 96, 120 }, color_end = { 206, 156, 120, 0 }, fade_in = 0.12, spin = 40 })
        View.clods[i] = emitter({ box = { 0.2, 0.05, 0.2 }, spread = 24, speed = 6, lifetime = 0.8, gravity = 12, size_start = 0.085, size_end = 0.06, stretch = 0.012,
            color_start = { 70, 46, 32, 255 }, color_end = { 70, 46, 32, 255 }, fade_in = 0, softness = 0.05 })
        View.spray[i] = emitter({ max_particles = 500, box = { 0.3, 0.1, 0.9 }, spread = 26, speed = 6, lifetime = 0.85, gravity = 10, drag = 0.5, size_start = 0.18, size_end = 0.95, texture = "images/splash",
            color_start = { 222, 228, 226, 130 }, color_end = { 230, 236, 236, 0 }, fade_in = 0.05, stretch = 0.02, softness = 0.2 })
    end
    View.fire = emitter({ rate = 0, local_space = true, direction = { 0, 0.05, 1 }, spread = 25, speed = 3.0, lifetime = 0.14, size_start = 0.22, size_end = 0.06, color_start = { 255, 190, 90, 255 }, color_end = { 255, 80, 20, 0 }, blend = "additive", intensity = 6, lit = false, fade_in = 0 }, View.car)
    View.fire:set_position(-0.42, 0.33, 2.05)
    View.bangs = 0
    View.marks, View.next_mark = {}, 1
    for i = 1, tracks do
        View.marks[i] = maze.create({ name = "track", components = { Transform = { position = { 0, -100, 0 } },
            MeshRenderer = { model = "models/track", materials = { "materials/track" }, cast_shadows = false, draw_distance = 90, visible = false } } })
    end
    View.lamps = {}
    for i, x in ipairs({ -0.5, 0.5 }) do
        View.lamps[i] = maze.create({ name = "headlight", parent = View.car, components = { Transform = { position = { x, 0.75, -2.05 }, rotation = { -4.5, x * -5, 0 } },
            SpotLight = { color = { 255, 236, 200 }, intensity = 0, range = 75, inner_angle = 12, outer_angle = 31, cast_shadows = i == 1 } } })
    end
    View.braking, View.lit = nil, nil
    View.squat = 0
end

function View.paint(bird) 
    View.bird = bird
    View.materials()
end

function View.light(on)
    if on == View.lit then return end
    View.lit = on
    for _, lamp in ipairs(View.lamps) do lamp:set("SpotLight", { intensity = on and 1500 or 0 }) end
    View.materials()
end

function View.materials()
    View.car:set("MeshRenderer", { materials = { "materials/paint_" .. View.bird, "materials/trim", "materials/dark", "materials/glass", "materials/metal",
        View.lit and "materials/lamp_lit" or "materials/lamp", View.braking and "materials/brake_lit" or "materials/brake", "materials/tail" } })
end

-- After a jump of the car to another place: nothing is drawn as a movement.
function View.jump(car)
    View.place(car, "teleport")
    for i = 1, 4 do View.last[i] = nil end
end

function View.place(car, move)
    View.car[move](View.car, car.x, car.y, car.z)
    View.car:set_rotation(car.pitch * degrees, car.yaw, car.roll * degrees)
    for i = 1, 4 do
        local w, wheel = Car.wheels[i], View.wheels[i]
        local left = w[1] < 0
        -- Up and down with the ground, and a little inside the arch.
        local x, y, z = View.car:to_world(w[1] * 1.0, Car.radius + clamp(car.travel[i], -0.12, 0.09), w[2])
        wheel[move](wheel, x, y, z)
        local turn = i <= 2 and -car.steer * 26 or 0
        local rx, ry, rz = maze.math.combine_rotations(car.pitch * degrees, car.yaw, car.roll * degrees, 0, turn + (left and 180 or 0), 0)
        rx, ry, rz = maze.math.combine_rotations(rx, ry, rz, left and car.spin or -car.spin, 0, 0)
        wheel:set_rotation(rx, ry, rz)
    end
end

function View.update(car, input, dt)
    View.place(car, "set_position")
    local braking = input.brake > 0 and car.speed > 0.5 or input.handbrake
    if braking ~= View.braking then
        View.braking = braking
        View.materials()
    end
    -- A small fire at the exhaust when the driver lets go of the throttle.
    if View.throttle and input.throttle == 0 and car.revs > 0.72 then
        View.bangs = View.bangs + 1
        View.fire:set("ParticleEmitter3D", { burst = 7, trigger = View.bangs })
        car.events.bang = true
    end
    View.throttle = input.throttle > 0
    local pace = math.abs(car.speed)
    local fx, _, fz = View.car:forward()
    for i = 1, 4 do View.track(car, i) end
    for k = 1, 2 do
        local i = k + 2
        local on, wet = car.on[i], car.depth[i] > 0.02
        local x, y, z = car.wx[i], car.ground[i], car.wz[i]
        local surface = car.surface[i]
        local dusty = Game.settings.time == "mist" and 0.45 or 1
        local slide = car.slip + (input.throttle > 0 and pace < 10 and 0.7 or 0)
        local rate = on and not wet and (surface == "gravel" and dusty or surface == "grass" and 0.15 or 0.08) * clamp(pace / 22 + slide * 0.9, 0, 1.8) * 46 or 0
        if pace < 1.5 and slide < 0.3 then rate = 0 end
        View.dust[k]:set_position(x, y + 0.15, z)
        View.dust[k]:set("ParticleEmitter3D", { rate = rate, direction = { -fx * 0.8, 0.6, -fz * 0.8 }, speed = 1 + pace * 0.05 })
        local throws = on and not wet and (surface == "mud" and 1 or surface == "gravel" and 0.4 or 0.3) * clamp(pace / 25 + slide * 0.6 - 0.15, 0, 1.4) * 80 or 0
        if pace < 1.5 and slide < 0.3 then throws = 0 end
        View.clods[k]:set_position(x, y + 0.1, z)
        View.clods[k]:set("ParticleEmitter3D", { rate = throws, direction = { -fx, 0.75, -fz }, speed = 3 + pace * 0.16 })
        -- Water flies to the sides from the front wheels.
        local side = k == 1 and -1 or 1
        local depth = car.depth[k]
        View.spray[k]:set_position(car.wx[k], car.ground[k] + depth + 0.05, car.wz[k])
        View.spray[k]:set("ParticleEmitter3D", { rate = car.on[k] and depth > 0.02 and clamp(pace - 1.5, 0, 16) * 24 or 0,
            direction = { -fz * side - fx * 0.2 + fx * 0.5, 0.85, fx * side - fz * 0.2 + fz * 0.5 }, speed = 2 + pace * 0.22 })
    end
end

-- Tyre tracks: thin pictures on the ground, one for each metre. Always in mud and grass, on gravel only when the wheels slide.
function View.track(car, i)
    local x, y, z = car.wx[i], car.ground[i], car.wz[i]
    local surface = car.surface[i]
    if not car.on[i] or car.depth[i] > 0.02 or (surface == "gravel" and car.slip < 0.3 and not car.braking) or (i <= 2 and surface ~= "grass" and car.slip < 0.3) then
        View.last[i] = nil
        return
    end
    local last = View.last[i]
    if not last then
        View.last[i] = { x, y, z }
        return
    end
    local dx, dy, dz = x - last[1], y - last[2], z - last[3]
    local far = math.sqrt(dx * dx + dz * dz)
    if far < 0.95 then return end
    if far < 3 then
        local mark = View.marks[View.next_mark]
        View.next_mark = View.next_mark % tracks + 1
        mark:teleport((x + last[1]) / 2, (y + last[2]) / 2 + 0.03, (z + last[3]) / 2)
        mark:set_rotation(math.deg(math.atan(dy, far)), (maze.math.yaw_pitch(dx, 0, dz)), car.roll * degrees * 0.7)
        mark:set_scale(1, 1, far * 1.12)
        mark:set("MeshRenderer", { visible = true })
    end
    last[1], last[2], last[3] = x, y, z
end

function View.clear_tracks()
    for _, mark in ipairs(View.marks) do mark:set("MeshRenderer", { visible = false }) end
end

-- After the simulation stands still (menus), nothing new flies.
function View.quiet()
    for k = 1, 2 do
        for _, kind in ipairs({ "dust", "clods", "spray" }) do View[kind][k]:set("ParticleEmitter3D", { rate = 0 }) end
    end
end

-- --- The best run -------------------------------------------------------------------------

View.every = 5 -- steps between two places of the recording
function View.show_ghost(places, step, car)
    local at = step / View.every
    local i = math.floor(at)
    local t = at - i
    local k = i * 6
    local on = places ~= nil and places[k + 12] ~= nil
    -- Close to the car it disappears, so that it never hides the road.
    local clear = 0
    if on and car then
        clear = clamp((maze.math.length(places[k + 1] / 100 - car.x, places[k + 3] / 100 - car.z) - 3) / 5, 0, 1)
        on = clear > 0
    end
    if on ~= View.ghost_on then
        View.ghost_on = on
        View.ghost:set("MeshRenderer", { visible = on })
        step = 0 -- it appears somewhere else: not drawn as a movement
    end
    if not on then return end
    View.ghost:set("MeshRenderer", { color = { 255, 255, 255, math.floor(255 * clear) } })
    local function mix(n) return (places[k + n] + (places[k + n + 6] - places[k + n]) * t) / 100 end
    local move = step == 0 and "teleport" or "set_position"
    View.ghost[move](View.ghost, mix(1), mix(2), mix(3))
    View.ghost:set_rotation(maze.math.lerp_angle(places[k + 5] / 100, places[k + 11] / 100, t), maze.math.lerp_angle(places[k + 4] / 100, places[k + 10] / 100, t), maze.math.lerp_angle(places[k + 6] / 100, places[k + 12] / 100, t))
end

function View.hide_ghost()
    View.ghost_on = false
    View.ghost:set("MeshRenderer", { visible = false })
end

function View.record(car, places)
    local n = #places
    local function whole(v) return math.floor(v * 100 + 0.5) end
    places[n + 1], places[n + 2], places[n + 3] = whole(car.x), whole(car.y), whole(car.z)
    places[n + 4], places[n + 5], places[n + 6] = whole(car.yaw), whole(car.pitch * degrees), whole(car.roll * degrees)
end

return View

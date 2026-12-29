-- Three cameras for driving, and moving ones behind the title and after the finish.
local Exact = require("scripts/exact")
local Track = require("scripts/track")
local Game = require("scripts/game")
local clamp = maze.math.clamp
local Camera = { names = { "Behind the car", "Close behind", "On the hood" } }
local ground_only = { layers = { "ground" } }

function Camera.start()
    Camera.entity = maze.find("camera")
    Camera.shaking, Camera.time, Camera.fov = 0, 0, 58
    Camera.film_time, Camera.film = 0, nil
    Camera.cut = true
end

function Camera.shake(amount)
    if Game.settings.shake then Camera.shaking = math.max(Camera.shaking, amount) end
end

local function above_ground(x, y, z, room)
    local hit = maze.physics.raycast(x, y + 30, z, x, y - 30, z, ground_only)
    return hit and math.max(y, hit.y + room) or y
end

local function put(x, y, z, tx, ty, tz)
    local e = Camera.entity
    if Camera.cut then e:teleport(x, y, z) else e:set_position(x, y, z) end
    Camera.x, Camera.y, Camera.z = x, y, z
    local yaw, pitch = maze.math.yaw_pitch(tx - x, ty - y, tz - z)
    e:set_rotation(pitch, yaw, 0)
    Camera.cut = false
end

local function zoom(fov, dt)
    Camera.fov = Camera.cut and fov or maze.math.damp(Camera.fov, fov, 5, dt)
    Camera.entity:set("Camera3D", { fov = Camera.fov })
end

-- Follows the car while the player drives.
function Camera.follow(car, dt)
    Camera.time = Camera.time + dt
    Camera.shaking = math.max(0, Camera.shaking - Camera.shaking * 6 * dt - 0.05 * dt)
    local pace = math.sqrt(car.vx * car.vx + car.vz * car.vz)
    local fast = clamp(pace / 40, 0, 1)
    local a = Camera.shaking
    if Game.settings.shake then a = a + fast * fast * 0.010 * (car.surface[1] == "gravel" and 1 or 1.7) end
    local sx, sy = Game.random(-a, a), Game.random(-a, a)
    local mode = Game.settings.camera
    if mode == 3 then
        -- On the hood: moves with the car, but softer.
        Camera.pitch = Camera.cut and car.pitch or maze.math.damp(Camera.pitch or 0, car.pitch, 14, dt)
        Camera.roll = Camera.cut and car.roll or maze.math.damp(Camera.roll or 0, car.roll, 10, dt)
        zoom(68 + 10 * fast, dt)
        local x, y, z = maze.math.rotate(0, 1.30, -0.95, Camera.pitch * 57.3, car.yaw, Camera.roll * 57.3)
        local e = Camera.entity
        e[Camera.cut and "teleport" or "set_position"](e, car.x + x, car.y + y + sy * 0.4, car.z + z)
        e:set_rotation(Camera.pitch * 57.3 * 0.8 - 2.5 + sy * 6, car.yaw + sx * 6, Camera.roll * 57.3 * 0.5)
        Camera.x, Camera.y, Camera.z = car.x + x, car.y + y, car.z + z
        Camera.heading = nil
        Camera.cut = false
        return
    end
    -- Behind: looks between where the car points and where it goes, so that one sees the slide.
    local fx, fz = Exact.forward(car.yaw)
    local want = car.yaw
    if pace > 4 and car.speed > 0 then want = car.yaw + clamp(Exact.difference(car.yaw, Exact.yaw(car.vx, car.vz)), -50, 50) * 0.55 end
    if Camera.cut or not Camera.heading then Camera.heading, Camera.height = want, car.y end
    Camera.heading = Camera.heading + Exact.difference(Camera.heading, want) * math.min(1, dt * 7.5)
    Camera.height = maze.math.damp(Camera.height, car.y, car.air > 0 and 5 or 13, dt)
    local far, up = mode == 1 and 6.6 or 5.0, mode == 1 and 2.35 or 1.75
    far = far + fast * 0.7
    zoom(57 + 13 * fast, dt)
    local cx, cz = Exact.forward(Camera.heading)
    local x, z = car.x - cx * far, car.z - cz * far
    local y = above_ground(x, Camera.height + up, z, 0.7)
    put(x + sx, y + sy, z, car.x + fx * 3.5 + sx * 2, Camera.height + 1.0 + sy * 2, car.z + fz * 3.5)
end

-- Shots of the driving car from beside the road, from the air and from close by.
function Camera.watch(car, dt)
    Camera.film_time = Camera.film_time - dt
    local film = Camera.film
    if film and film.kind == "road" and maze.math.length(car.x - film.x, car.z - film.z) > 60 then Camera.film_time = 0 end
    if not film or Camera.film_time <= 0 then
        local number = film and film.number % 4 + 1 or 1
        film = { number = number, kind = ({ "round", "road", "air", "road" })[number] }
        Camera.film_time = ({ 7, 6, 7, 6 })[number]
        Camera.cut = true
        if film.kind == "road" then
            local x, y, z, yaw = Track.at(math.min(car.s + 34 + car.speed * 0.7, Track.last * 2 - 10))
            local side = number == 2 and 5.6 or -5.6
            local rx, rz = Exact.forward(yaw - 90)
            film.x, film.z = x + rx * side, z + rz * side
            film.y = above_ground(film.x, y + 0.9, film.z, 0.9)
        end
        film.turn = Game.random(-150, 150)
        Camera.film = film
    end
    film.turn = film.turn + dt * 14
    if film.kind == "road" then
        zoom(maze.math.clamp(900 / math.max(10, maze.math.length(car.x - film.x, car.z - film.z)), 24, 60), dt)
        put(film.x, film.y, film.z, car.x, car.y + 0.7, car.z)
    elseif film.kind == "air" then
        zoom(50, dt)
        local x, z = Exact.forward(car.yaw + film.turn * 0.4)
        put(car.x + x * 17, above_ground(car.x + x * 17, car.y + 9, car.z + z * 17, 8), car.z + z * 17, car.x, car.y + 0.5, car.z)
    else
        zoom(46, dt)
        local x, z = Exact.forward(car.yaw + film.turn)
        put(car.x + x * 6.4, above_ground(car.x + x * 6.4, car.y + 1.3, car.z + z * 6.4, 0.8), car.z + z * 6.4, car.x, car.y + 0.7, car.z)
    end
end

-- Slowly around a standing car: the choice of the livery and the finish.
function Camera.around(car, dt, far, side)
    Camera.time = Camera.time + dt
    zoom(40, dt)
    local x, z = Exact.forward(car.yaw + 28 + Camera.time * 11)
    local px, pz = car.x + x * far, car.z + z * far
    -- `side` moves the car away from the middle of the picture, to leave room for the menu.
    put(px, above_ground(px, car.y + 1.5, pz, 0.8), pz, car.x + z * side, car.y + 0.6, car.z - x * side)
end

return Camera

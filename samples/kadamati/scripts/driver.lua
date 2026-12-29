-- Drives the car along the road by itself: behind the title, and in the tests.
local Exact = require("scripts/exact")
local Track = require("scripts/track")
local clamp = maze.math.clamp
local Driver = {}

local drive = { steer = 0, throttle = 0, brake = 0, handbrake = false }
-- `courage` 1 is quick and safe. `line` is how far to the right of the middle it wants to be.
function Driver.drive(car, courage, line)
    local ahead = 6 + car.speed * 0.5
    local x, _, z, yaw = Track.at(car.s + ahead)
    if line then
        local fx, fz = Exact.forward(yaw)
        x, z = x - fz * line, z + fx * line
    end
    local turn = Exact.difference(car.yaw, Exact.yaw(x - car.x, z - car.z))
    local pace = math.max(3, car.speed)
    local rate = 2 * Exact.sin(clamp(turn, -90, 90)) / math.max(4, maze.math.length(x - car.x, z - car.z)) * pace
    drive.steer = clamp(-rate / math.min(pace / 6.2, 2.25, 20 / pace) * 1.25, -1, 1)
    local safe = 60
    for k = 0, 70, 5 do
        local _, _, _, _, curve = Track.at(car.s + k)
        curve = math.abs(curve)
        if curve > 0.003 then
            local grip = Track.surface(car.s + k, 0, 100) == "mud" and 9.6 or 12.5
            safe = math.min(safe, math.sqrt(grip * courage / curve + 20 * math.max(0, k - 6)))
        end
    end
    drive.throttle = car.speed < safe and 1 or 0
    drive.brake = car.speed > safe + 1.5 and 1 or 0
    drive.handbrake = false
    return drive
end

return Driver

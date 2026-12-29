-- Put after scripts/controls.lua by record.py: the computer presses the keys, and each change goes to the log.
local Driver = require("scripts/driver")
local Game = require("scripts/game")
local plan = PLAN
local frame, keys, sums = -1, {}, { 0, 0 }
local names = { left = "a", right = "d", up = "w", down = "s", hand = "space", reset = "r" }

local function press(key, on)
    on = on and true or false
    if (keys[key] or false) ~= on then
        keys[key] = on
        print(string.format("KEY %d %s %d", frame, names[key], on and 1 or 0))
    end
end

local update = Controls.update
function Controls.update()
    frame = frame + 1
    update()
end

local pressed = Controls.pressed
function Controls.pressed(action)
    if action == "reset" then return keys.reset == "new" end
    return pressed(action)
end

function Controls.drive()
    local race = Game.race
    if race.count > 3 then return drive end -- the key that began the run is still down
    local now, stunt = race.steps, nil
    for _, p in ipairs(plan) do
        if now >= p[1] and now < p[2] then stunt = p[3] end
    end
    if keys.reset == "new" then keys.reset = true end
    if stunt then
        for _, key in ipairs({ "left", "right", "up", "down", "hand" }) do press(key, stunt:find(key, 1, true)) end
        local reset = stunt:find("reset", 1, true)
        if reset and not keys.reset then
            press("reset", true)
            keys.reset = "new"
        elseif not reset and keys.reset then
            press("reset", false)
        end
    elseif now % 3 == 0 then
        local want = Driver.drive(race.car, COURAGE, 0)
        press("reset", false)
        press("hand", false)
        -- A key is all or nothing: pressed so often that the mean is right.
        sums[1] = maze.math.clamp(sums[1] + want.steer, -1.5, 1.5)
        press("left", sums[1] < -0.5)
        press("right", sums[1] > 0.5)
        sums[1] = sums[1] - (sums[1] < -0.5 and -1 or sums[1] > 0.5 and 1 or 0)
        press("up", want.throttle > 0)
        press("down", want.brake > 0)
    end
    drive.steer = (keys.right and 1 or 0) - (keys.left and 1 or 0)
    drive.throttle, drive.brake, drive.handbrake = keys.up and 1 or 0, keys.down and 1 or 0, keys.hand or false
    return drive
end


-- The one place that asks for input, so that a test can drive by itself.
local Controls = { pad = false }

function Controls.pressed(action) return maze.input.pressed(action) end

-- The driving, new in each step. Keys turn the wheel fully; a stick turns it little by little.
local drive = { steer = 0, throttle = 0, brake = 0, handbrake = false }
function Controls.drive()
    local x = maze.input.axis("steer")
    drive.steer = x * (0.35 + 0.65 * math.abs(x)) -- fine around the middle
    drive.throttle = maze.math.clamp(maze.input.axis("throttle"), 0, 1)
    drive.brake = maze.math.clamp(maze.input.axis("brake"), 0, 1)
    drive.handbrake = maze.input.down("handbrake")
    return drive
end

-- In menus: right and down, each -1, 0 or 1. The larger movement of the stick counts, with a gap so that it does not flicker.
local stick_x, stick_y = 0, 0
local function step_of(value, other, before)
    local size = math.abs(value)
    if size < (before ~= 0 and 0.35 or 0.55) or size < math.abs(other) then return 0 end
    return value > 0 and 1 or -1
end
function Controls.menu_direction()
    local x, y = maze.input.axis("stick_x"), maze.input.axis("stick_z")
    stick_x, stick_y = step_of(x, y, stick_x), step_of(y, x, stick_y)
    local function key(action) return (maze.input.down(action) or maze.input.pressed(action)) and 1 or 0 end
    local kx, ky = key("menu_right") - key("menu_left"), key("menu_down") - key("menu_up")
    if ky ~= 0 then kx = 0 end
    if kx ~= 0 or ky ~= 0 then return kx, ky end
    return stick_y == 0 and stick_x or 0, stick_y
end

function Controls.update()
    if maze.input.pressed("any_key") then Controls.pad = false end
    if maze.input.pressed("any_button") or maze.input.axis("stick_x") ~= 0 then Controls.pad = true end
end

local names = { reset = { "R", "X" }, confirm = { "Enter", "A" }, camera = { "C", "Y" } }
function Controls.name(action) return names[action][Controls.pad and 2 or 1] end

return Controls

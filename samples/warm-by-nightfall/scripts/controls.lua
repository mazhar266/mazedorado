-- The one place that asks for input, so that a test can play the game by itself.
local Controls = { pad = false }

function Controls.pressed(action) return maze.input.pressed(action) end
function Controls.down(action) return maze.input.down(action) end
function Controls.move() return maze.input.axis("move_x"), maze.input.axis("move_z") end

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

-- How far the camera turns in this step, in degrees: to the right and up.
function Controls.look(settings, dt)
    local x, y = 0, 0
    if maze.input.mouse_captured() then
        local mx, my = maze.input.mouse_motion()
        x, y = mx * 0.022 * settings.look, -my * 0.022 * settings.look
        if mx ~= 0 or my ~= 0 then Controls.pad = false end
    end
    local sx, sy = maze.input.axis("look_x"), maze.input.axis("look_y")
    if sx ~= 0 or sy ~= 0 then Controls.pad = true end
    local speed = 34 * settings.look * dt
    -- A little is slow, all the way is fast.
    x = x + sx * math.abs(sx) * speed
    y = y - sy * math.abs(sy) * speed * 0.7
    if settings.invert then y = -y end
    return x, y
end

-- The names of keys or buttons, for hints.
local names = {
    use = { "E", "B" }, breath = { "F", "X" }, jump = { "Space", "A" }, pause = { "Esc", "Start" }, confirm = { "Enter", "A" },
}
function Controls.update()
    if maze.input.pressed("any_key") then Controls.pad = false end
    if maze.input.pressed("any_button") or maze.input.axis("stick_x") ~= 0 or maze.input.axis("stick_z") ~= 0 then Controls.pad = true end
end
function Controls.how_to_move()
    return Controls.pad and "Left stick: walk      Right stick: look\nA: jump" or "W A S D: walk      Mouse: look\nSpace: jump"
end
function Controls.name(action) return names[action][Controls.pad and 2 or 1] end

return Controls

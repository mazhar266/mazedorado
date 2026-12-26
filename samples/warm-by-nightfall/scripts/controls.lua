-- The one place that asks for input, so that a test can play the game by itself.
local Controls = { pad = false }

function Controls.pressed(action) return maze.input.pressed(action) end
function Controls.down(action) return maze.input.down(action) end
function Controls.move() return maze.input.axis("move_x"), maze.input.axis("move_z") end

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
function Controls.name(action) return names[action][Controls.pad and 2 or 1] end

return Controls

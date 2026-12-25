-- Small effects used by several scripts.
local effects = {}

function effects.burst(x, y, color, count, speed)
    for _ = 1, count do
        local dx, dy = maze.math.direction(math.random() * 360)
        local v = speed * (0.4 + math.random() * 0.8)
        maze.spawn("prefabs/particle", {
            x = x, y = y,
            properties = { velocity_x = dx * v, velocity_y = dy * v, lifetime = 0.25 + math.random() * 0.35 },
            components = { Shape = { color = color } },
        })
    end
end

function effects.shake(strength)
    maze.events.emit("shake", strength)
end

return effects

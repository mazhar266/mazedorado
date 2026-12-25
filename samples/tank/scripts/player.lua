-- The chopper of level 1 and the tank of level 2. An arrow key turns it, and it keeps going that way.
local Unit = require("scripts/unit")

local Player = {
    properties = { health = 100, speed = 50, shot_speed = 200, shot_lifetime = 10, shot_damage = 10 },
}

local directions = { up = { 0, -1 }, right = { 1, 0 }, down = { 0, 1 }, left = { -1, 0 } }

function Player:on_start()
    self.facing = directions.up
    Unit.start(self)
end

function Player:on_update()
    for name, direction in pairs(directions) do
        if maze.input.pressed(name) then
            self.facing = direction
            self.entity:set_velocity(direction[1] * self.properties.speed, direction[2] * self.properties.speed)
            self.entity:play(name)
        end
    end
    if maze.input.pressed("fire") then
        local speed = self.properties.shot_speed
        Unit.shoot(self, self.facing[1] * speed, self.facing[2] * speed, true)
        maze.audio.play("sounds/shot", { volume = 0.5 })
    end
end

function Player:on_late_update()
    local width, height = maze.tilemap.size(maze.find("map"))
    local x, y = self.entity:position()
    local inside_x = maze.math.clamp(x, 26, width - 34)
    local inside_y = maze.math.clamp(y, 26, height - 34)
    if x ~= inside_x or y ~= inside_y then self.entity:set_position(inside_x, inside_y) end
    Unit.follow(self)
end

function Player:repair()
    if self.health == self.properties.health then return end
    self.health = self.properties.health
    Unit.show_health(self)
    maze.audio.play("sounds/land")
end

function Player:take_damage(amount) Unit.take_damage(self, amount) end

function Player:on_destroy()
    Unit.stop(self)
    maze.events.emit("player_destroyed")
end

return Player

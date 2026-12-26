-- Moves by x, y, z and stays there: when a fire burns, or when all pressure plates are down.
local Game = require("scripts/game")
local Effects = require("scripts/effects")
local Door = { properties = { stage = 0, plates = false, x = 0, y = 0, z = 0, speed = 1.5 } }

function Door:on_start()
    local p = self.properties
    self.from = { self.entity:position() }
    self.way, self.length = 0, maze.math.length(p.x, p.y, p.z)
    if Game.stage >= p.stage and p.stage > 0 then
        self.entity:teleport(self.from[1] + p.x, self.from[2] + p.y, self.from[3] + p.z)
        self.way = self.length
        return
    end
    maze.events.on(p.plates and "plates" or "stage", function(now)
        if (p.plates or now == p.stage) and not self.opening and self.way == 0 then
            maze.timer.after(p.plates and 0.4 or 1.2, function()
                self.opening = true
                self.voice = Game.sound("machine", self.from[1], self.from[2] + 1, self.from[3], 1, 0.8)
            end, self.entity)
        end
    end, self.entity)
end

function Door:on_update(dt)
    if not self.opening then return end
    local p = self.properties
    self.way = self.way + p.speed * dt
    if self.way >= self.length then
        self.way, self.opening = self.length, false
        self.entity:set_velocity(0, 0, 0)
        self.entity:set_position(self.from[1] + p.x, self.from[2] + p.y, self.from[3] + p.z)
        maze.audio.stop(self.voice)
        Game.sound("gate", self.from[1], self.from[2] + 1, self.from[3])
        Effects.cloud(self.from[1], self.from[2] + 0.3, self.from[3], 5, 0.7, 1.5)
        return
    end
    local s = p.speed / self.length
    self.entity:set_velocity(p.x * s, p.y * s, p.z * s)
end

return Door

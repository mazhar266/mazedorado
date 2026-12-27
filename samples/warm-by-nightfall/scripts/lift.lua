-- Goes up when Fenn stands on it, and comes back when he is below. It needs the warmth of a fire.
local Game = require("scripts/game")
local Lift = { properties = { stage = 3, height = 10, speed = 2.5 } }

function Lift:on_start()
    self.x, self.low, self.z = self.entity:position()
    self.high = self.low + self.properties.height
    self.y, self.speed, self.wait = self.low, 0, 0
    self.ropes = { maze.find("rope_1"), maze.find("rope_2") }
    self:hang()
end

function Lift:hang()
    for _, rope in ipairs(self.ropes) do
        local x, _, z = rope:position()
        local top = self.low + 11.1
        rope:set_position(x, self.y + 1, z)
        rope:set_scale(1, math.max(0.1, top - self.y - 1), 1)
    end
end

function Lift:on_update(dt)
    local _, y = self.entity:position()
    self.y = y
    if Game.stage < self.properties.stage then return end
    local hero = Game.hero
    local on_it = math.abs(hero.x - self.x) < 1.5 and math.abs(hero.z - self.z) < 1.5 and math.abs(hero.y - y) < 0.5
    local goal
    if on_it then
        self.wait = self.wait + dt
        goal = self.wait > 0.5 and self.high or y
    else
        self.wait = 0
        goal = hero.y > self.low + 5 and self.high or self.low
        -- Not while he is under it.
        if goal == self.low and math.abs(hero.x - self.x) < 2 and math.abs(hero.z - self.z) < 2 then goal = y end
    end
    -- Starts and stops softly.
    local way = goal - y
    local wanted = math.max(-1, math.min(1, way * 1.4)) * self.properties.speed
    if math.abs(way) < 0.01 then wanted = 0 end
    self.speed = maze.math.approach(self.speed, wanted, 5 * dt)
    self.entity:set_velocity(0, self.speed, 0)
    local moves = math.abs(self.speed) > 0.3
    if moves and not self.voice then
        self.voice = Game.sound("machine", self.x, y + 1, self.z, 1, 1.15)
    elseif not moves and self.voice then
        maze.audio.stop(self.voice)
        self.voice = nil
        Game.sound("clank", self.x, y, self.z)
    end
    if self.speed ~= 0 then self:hang() end
end

return Lift

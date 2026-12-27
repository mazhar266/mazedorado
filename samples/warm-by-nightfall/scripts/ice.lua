-- A block of ice. Three warm breaths melt it, or the fire of a `stage`.
local Game = require("scripts/game")
local Effects = require("scripts/effects")
local Ice = { properties = { stage = 0 } }

function Ice:on_start()
    self.x, self.y, self.z = self.entity:position()
    self.full = self.entity:scale()
    self.size, self.goal = 1, 1
    local stage = self.properties.stage
    if stage > 0 then
        if Game.stage >= stage then self.entity:destroy() return end
        maze.events.on("stage", function(now) if now == stage then self.waiting = 1.3 end end, self.entity)
    end
end

function Ice:is_cold() return self.properties.stage == 0 and self.goal > 0 end

function Ice:warm()
    if self.properties.stage > 0 then
        Game.sound("steam", self.x, self.y + 1, self.z, 0.5)
        Game.hud:say("Too much ice for one breath. A real fire would do it.", 2.5)
        return
    end
    self.goal = self.goal - 1 / 3
    if self.goal < 0.1 then self.goal = 0 end
    Game.sound("ice_crack", self.x, self.y + 1, self.z, 0.9, Game.random(0.9, 1.1))
    Game.sound("steam", self.x, self.y + 1, self.z, 0.5)
    Effects.shards(self.x, self.y + 0.9, self.z, 4)
    Effects.cloud(self.x, self.y + 1, self.z, 4, 0.8, 1)
end

function Ice:on_update(dt)
    if self.waiting then
        self.waiting = self.waiting - dt
        if self.waiting <= 0 then self.waiting, self.goal = nil, 0 end
        return
    end
    if self.size == self.goal then return end
    self.size = maze.math.approach(self.size, self.goal, dt * 1.6)
    if self.size <= 0.12 then
        Game.sound("ice_break", self.x, self.y + 0.6, self.z, 0.75)
        Effects.shards(self.x, self.y + 0.6, self.z, 10)
        Effects.cloud(self.x, self.y + 0.4, self.z, 6, 1.0, 1.6)
        self.entity:destroy()
        return
    end
    local s = self.full * (0.35 + 0.65 * self.size)
    self.entity:set_scale(s, s * (0.5 + 0.5 * self.size), s)
end

return Ice

-- The big ice before the clock tower. Only the light of the fire, led over the mirrors, melts it.
local Game = require("scripts/game")
local Effects = require("scripts/effects")
local Wall = {}

function Wall:on_start()
    self.x, self.y, self.z = self.entity:position()
    self.heat = 0
end

-- Called in each step in which the light is on the ice.
function Wall:shine(dt)
    if self.heat >= 1 then return end
    if self.heat == 0 then Game.world:show_wall(self.x, self.y, self.z) end
    self.heat = math.min(1, self.heat + dt / 3.2)
    self.entity:set_scale(1, 1 - 0.95 * self.heat, 1)
    self.wait = (self.wait or 0) - dt
    if self.wait <= 0 then
        self.wait = 0.09
        local x = self.x + Game.random(-3.5, 3.5)
        Effects.add("puff", x, self.y + Game.random(0.4, 3.5), self.z + 0.8, Game.random(-0.6, 0.6), 1.6, Game.random(0.2, 1.4), Game.random(0.9, 1.8), 1.2, 0.8)
        self.count = (self.count or 0) + 1
        if self.count % 6 == 1 then
            Game.sound("ice_crack", x, self.y + 1, self.z, 1, Game.random(0.7, 1.0))
            Game.sound("steam", x, self.y + 1, self.z, 0.7)
            Effects.shards(x, self.y + 2, self.z + 0.6, 4)
        end
    end
    if self.heat >= 1 then
        Game.sound("ice_break", self.x, self.y, self.z, 1, 0.8)
        Effects.cloud(self.x, self.y + 0.6, self.z, 14, 2, 3)
        maze.log.info("the ice wall is gone")
        Game.world:wall_gone()
        self.entity:destroy()
    end
end

return Wall

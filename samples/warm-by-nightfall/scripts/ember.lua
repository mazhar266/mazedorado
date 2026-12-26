-- A glowing coal: gives one ember back.
local Game = require("scripts/game")
local Effects = require("scripts/effects")
local Ember = {}

function Ember:on_start()
    self.x, self.y, self.z = self.entity:position()
    self.time = self.x
end

function Ember:on_update(dt)
    self.time = self.time + dt
    self.entity:set_position(self.x, self.y + 0.08 * math.sin(self.time * 2.4), self.z)
    self.entity:set_rotation(0, self.time * 70, 12)
    local hero = Game.hero
    local dx, dy, dz = hero.x - self.x, hero.y + 0.6 - self.y, hero.z - self.z
    if dx * dx + dy * dy + dz * dz > 1.1 or hero.embers >= Game.embers then return end
    hero:warm_up(1)
    Game.sound_here("ignite", 0.6, 1.4)
    Effects.sparks(self.x, self.y, self.z, 12, 2.4)
    self.entity:destroy()
end

return Ember

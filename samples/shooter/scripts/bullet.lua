-- Shots of the player and of enemies. What they hit is decided by the collision layers in the prefab.
local effects = require("scripts/effects")

local Bullet = { properties = { damage = 1, lifetime = 1.5, color = { 255, 230, 120 } } }

function Bullet:on_start()
    maze.timer.after(self.properties.lifetime, function() self.entity:destroy() end, self.entity)
end

function Bullet:on_contact_begin(other)
    if not self.entity:valid() or not other:valid() then return end
    local x, y = self.entity:position()
    local vx, vy = self.entity:velocity()
    effects.burst(x, y, self.properties.color, 3, 80)
    other:call("take_damage", self.properties.damage, vx, vy)
    self.entity:destroy()
end

return Bullet

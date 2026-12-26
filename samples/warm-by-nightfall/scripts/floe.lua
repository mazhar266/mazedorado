-- Ice that drifts from side to side. The script sets the speed, so that it carries what stands on it.
local Exact = require("scripts/exact")
local Floe = { properties = { dx = 2, dz = 0, seconds = 5 } }

function Floe:on_start() self.angle = 0 end

function Floe:on_update(dt)
    self.angle = (self.angle + 360 / self.properties.seconds * dt) % 360
    local speed = Exact.cos(self.angle) * 6.283185307 / self.properties.seconds
    self.entity:set_velocity(self.properties.dx * speed, 0, self.properties.dz * speed)
end

return Floe

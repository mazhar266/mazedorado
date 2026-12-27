-- The brook flows: lines of foam drift along, and the rings around the stones breathe.
local Brook = { properties = { speed = 0.75, length = 12 } } -- the lines repeat after `length` metres

function Brook:on_start()
    self.x, self.y, self.z = self.entity:position()
    self.rings, self.time, self.shift = maze.find_all("foam"), 0, 0
end

function Brook:on_update(dt)
    self.time = self.time + dt
    local shift = self.time * self.properties.speed % self.properties.length
    if shift < self.shift then
        self.entity:teleport(self.x + shift, self.y, self.z)
    else
        self.entity:set_position(self.x + shift, self.y, self.z)
    end
    self.shift = shift
    for i, ring in ipairs(self.rings) do
        local s = 1 + 0.045 * math.sin(self.time * 1.7 + i * 2)
        ring:set_scale(s, 1, s)
    end
end

return Brook

local Particle = { properties = { velocity_x = 0, velocity_y = 0, lifetime = 0.5 } }

function Particle:on_start()
    self.age = 0
end

function Particle:on_update(dt)
    local p = self.properties
    self.age = self.age + dt
    if self.age >= p.lifetime then
        self.entity:destroy()
        return
    end
    local x, y = self.entity:position()
    local slow = 1 - self.age / p.lifetime
    self.entity:set_position(x + p.velocity_x * slow * dt, y + p.velocity_y * slow * dt)
    self.entity:set_scale(slow, slow)
end

return Particle

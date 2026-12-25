local Bullet = { properties = { damage = 10, lifetime = 2 } }

function Bullet:on_start()
    maze.timer.after(self.properties.lifetime, function() self.entity:destroy() end, self.entity)
end

function Bullet:on_contact_begin(other)
    -- Two targets can be touched in the same step; only the first one is hit.
    if not self.entity:valid() or not other:valid() then return end
    other:call("take_damage", self.properties.damage)
    self.entity:destroy()
end

return Bullet

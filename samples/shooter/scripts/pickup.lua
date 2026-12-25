local Pickup = { properties = { effect = "heal", lifetime = 10 } }   -- heal or power_up

function Pickup:on_start()
    self.age = 0
end

function Pickup:on_update(dt)
    self.age = self.age + dt
    local left = self.properties.lifetime - self.age
    if left <= 0 then
        self.entity:destroy()
        return
    end
    local size = 1 + 0.12 * math.sin(self.age * 6)
    self.entity:set_scale(size, size)
    self.entity:set("Sprite", { visible = left > 2.5 or math.floor(left * 8) % 2 == 0 })
end

function Pickup:on_contact_begin(other)
    if not self.entity:valid() or not other:has_tag("player") then return end
    other:call(self.properties.effect)
    maze.audio.play("sounds/pickup")
    self.entity:destroy()
end

return Pickup

-- A short text that rises and disappears.
local Message = {}

function Message:on_start()
    self.time = 0
end

function Message:on_update(dt)
    self.time = self.time + dt
    local x, y = self.entity:position()
    self.entity:set_position(x, y - 22 * dt)
    if self.time > 1.1 then self.entity:destroy() end
end

return Message

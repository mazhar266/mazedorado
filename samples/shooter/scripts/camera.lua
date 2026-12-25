-- Shakes the camera when a script emits "shake".
local Camera = {}

function Camera:on_start()
    self.strength = 0
    maze.events.on("shake", function(strength) self.strength = math.max(self.strength, strength) end)
end

function Camera:on_update(dt)
    if self.strength == 0 then return end
    self.strength = math.max(0, self.strength - 25 * dt)
    local s = self.strength
    self.entity:set("Camera", { offset = { (math.random() * 2 - 1) * s, (math.random() * 2 - 1) * s } })
end

return Camera

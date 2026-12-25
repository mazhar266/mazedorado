-- The skyline behind the railings moves slower than the street.
local City = { properties = { slowness = 0.5 } }

local width = 96

function City:on_start()
    self.parts = {}
    for i = 1, 6 do
        self.parts[i] = maze.create({ components = {
            Transform = {}, Sprite = { texture = "textures/city", pivot = { 0, 0 }, layer = -2 },
        } })
    end
    self:on_late_update()
end

function City:on_late_update()
    local left = maze.camera.bounds()
    local start = left - (left * (1 - self.properties.slowness)) % width
    for i, part in ipairs(self.parts) do part:set_position(start + (i - 1) * width, 0) end
end

return City

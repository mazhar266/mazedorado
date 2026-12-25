-- A background that scrolls slower than the world. The picture repeats every 480 units and is wide enough
-- to cover the view at every offset.
local Parallax = { properties = { factor = 0.3 } }

local PERIOD, MARGIN = 480, 24

function Parallax:on_late_update()
    local view_x, view_y = maze.camera.bounds()
    local shift = (view_x * self.properties.factor) % PERIOD
    local x = view_x - shift - MARGIN
    if self.shift and math.abs(shift - self.shift) < PERIOD / 2 then
        self.entity:set_position(x, view_y)
    else
        self.entity:teleport(x, view_y)     -- first step, or the picture wrapped around
    end
    self.shift = shift
end

return Parallax

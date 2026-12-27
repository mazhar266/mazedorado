-- A pressure plate. Fenn or anything that can be carried holds it down.
local Game = require("scripts/game")
local Plate = {}

function Plate:on_start()
    self.x, self.y, self.z = self.entity:position()
    self.plate = self.entity:find("plate")
    self.depth = 0
end

function Plate:on_update(dt)
    local down = false
    local function test(x, y, z)
        local dx, dz = x - self.x, z - self.z
        if dx * dx + dz * dz < 1.1 and y > self.y - 0.3 and y < self.y + 0.7 then down = true end
    end
    test(Game.hero.x, Game.hero.y, Game.hero.z)
    for _, thing in ipairs(Game.world.carryable) do
        if thing:valid() and thing ~= Game.hero.carried then test(thing:position()) end
    end
    if down ~= (self.down or false) then
        self.down = down
        Game.sound("plate", self.x, self.y, self.z, 1, down and 1 or 1.3)
        if down then Game.world:check_plates() end
    end
    local depth = maze.math.approach(self.depth, down and 0.09 or 0, dt * 0.6)
    if depth ~= self.depth then
        self.depth = depth
        self.plate:set_position(0, -depth, 0)
    end
end

return Plate

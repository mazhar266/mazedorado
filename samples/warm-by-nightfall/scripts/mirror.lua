-- Turns by 45 degrees each time.
local Exact = require("scripts/exact")
local Game = require("scripts/game")
local Mirror = { properties = { turns = 0 } }

function Mirror:on_start()
    self.x, self.y, self.z = self.entity:position()
    self.head = self.entity:find("head")
    self.turns = self.properties.turns
    self.angle = self.turns * 45
    self.head:set_rotation(0, self.angle, 0)
end

function Mirror:prompt(hero)
    if hero.carried then return "Needs both hands", "none" end
    return "Turn the mirror"
end

function Mirror:use(hero)
    if hero.carried or self.angle ~= self.turns * 45 then return true end
    self.turns = self.turns + 1
    Game.sound("mirror", self.x, self.y + 1, self.z, 0.7, 1.2)
    Game.sound("ratchet", self.x, self.y + 1, self.z, 0.8)
    return true
end

function Mirror:on_update(dt)
    local goal = self.turns * 45
    if self.angle == goal then return end
    self.angle = maze.math.approach(self.angle, goal, 170 * dt)
    self.head:set_rotation(0, self.angle, 0)
end

-- Where a ray with this direction goes from here, or nothing when it meets the back.
function Mirror:reflect(dx, dz)
    if self.angle ~= self.turns * 45 then return end
    local nx, nz = Exact.forward(self.turns * 45)
    local d = dx * nx + dz * nz
    if d > -0.1 then return end
    return math.floor(dx - 2 * d * nx + 0.5), math.floor(dz - 2 * d * nz + 0.5)
end

return Mirror

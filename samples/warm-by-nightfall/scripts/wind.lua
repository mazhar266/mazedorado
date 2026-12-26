-- Gusts on the ledge. First the snow flies and it howls, then it pushes. Rocks to the north give shelter.
local Game = require("scripts/game")
local Effects = require("scripts/effects")
local Wind = { properties = { x0 = 0, x1 = 10, y0 = 0, y1 = 10, z0 = -10, z1 = 0, quiet = 2.3, warning = 0.7, blow = 1.5, force = 21 } }

function Wind:on_start() self.time = 0 end

function Wind:on_update(dt)
    local hero, p = Game.hero, self.properties
    Game.gust = 0
    if hero.x < p.x0 or hero.x > p.x1 or hero.y < p.y0 or hero.y > p.y1 or hero.z < p.z0 or hero.z > p.z1 then
        self.time = 0
        return
    end
    if not Game.running() then return end
    local before = self.time
    self.time = self.time + dt
    if before < p.quiet and self.time >= p.quiet then Game.sound("gust", hero.x, hero.y + 2, hero.z - 5, 1, Game.random(0.9, 1.1)) end
    if self.time < p.quiet then return end
    local blows = self.time - p.quiet - p.warning
    Game.gust = math.min(1, (self.time - p.quiet) / p.warning)
    for _ = 1, 2 do
        local x = hero.x + Game.random(-9, 9)
        Effects.add("puff", x, hero.y + Game.random(0, 2.5), hero.z - Game.random(3, 6), Game.random(-0.5, 0.5), 0, Game.random(14, 20), Game.random(0.2, 0.4), 0.55, 0)
    end
    if blows > p.blow then
        self.time = 0
        return
    end
    if blows < 0 then return end
    local cover = maze.physics.raycast(hero.x, hero.y + 0.7, hero.z, hero.x, hero.y + 0.7, hero.z - 3.0, { ignore = hero.entity })
    if cover and cover.entity:has_tag("shelter") then return end
    hero.push_z = math.min(hero.push_z + p.force * dt, 4.6)
end

return Wind

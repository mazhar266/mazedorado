-- The great furnace: three baskets of coal and one breath.
local Game = require("scripts/game")
local Effects = require("scripts/effects")
local lit_materials = require("scripts/lit")
local Furnace = { properties = { baskets = 3 } }

function Furnace:on_start()
    self.x, self.y, self.z = self.entity:position()
    self.light = maze.find("furnace_light")
    self.coal, self.time, self.power = 0, 0, 0
end

function Furnace:prompt(hero)
    if self.lit then return end
    if self.coal >= self.properties.baskets then return "One brave breath", "breath" end
    if hero.carried and hero.carried:script().kind == "coal" then return "Feed the furnace" end
    if not hero.carried then return string.format("Coal: %d of %d", self.coal, self.properties.baskets), "none" end
end

function Furnace:use(hero)
    if self.lit or not hero.carried or hero.carried:script().kind ~= "coal" then return not hero.carried end
    local basket = hero.carried
    hero:let_go()
    basket:destroy()
    self.coal = self.coal + 1
    maze.log.info("coal", self.coal)
    Game.sound("put_down", self.x, self.y + 1, self.z)
    Game.sound("clank", self.x, self.y + 1, self.z)
    Effects.cloud(self.x, self.y + 1.4, self.z + 2.8, 6, 0.9, 1.4)
    Game.world:coal_added(self.coal, self.properties.baskets)
    return true
end

function Furnace:is_cold() return self.coal >= self.properties.baskets and not self.lit end

function Furnace:warm()
    if not self:is_cold() then return end
    self.lit = true
    self.entity:set("MeshRenderer", { materials = lit_materials.furnace })
    Game.sound("ignite", self.x, self.y + 1, self.z, 1, 0.7)
    Effects.sparks(self.x, self.y + 1.6, self.z + 2.6, 40, 5)
    Game.world:finale()
end

function Furnace:on_update(dt)
    if not self.lit then return end
    self.time = self.time + dt
    self.power = maze.math.approach(self.power, 1, dt * 0.6)
    self.light:set("PointLight", { intensity = 70 * self.power * (1 + 0.06 * math.sin(self.time * 13) + 0.05 * math.sin(self.time * 29)) })
    self.wait = (self.wait or 0) - dt
    if self.wait <= 0 then
        self.wait = 0.1
        Effects.add("puff", self.x, self.y + 7.2, self.z, Game.random(-0.3, 0.8), 3, Game.random(-0.3, 0.3), Game.random(1.6, 2.6), 2.6, 0.5)
        Effects.add("spark", self.x + Game.random(-0.4, 0.4), self.y + 7.2, self.z, Game.random(-1, 1), Game.random(2, 5), Game.random(-1, 1), 1.6, 2, -1)
    end
end

return Furnace

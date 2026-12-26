-- A fire bowl: put wood in, breathe on it, and this part of the village is warm again.
local Game = require("scripts/game")
local Effects = require("scripts/effects")
local Brazier = { properties = { stage = 1 } }

function Brazier:on_start()
    self.stage = self.properties.stage
    self.wood = self.entity:find("wood")
    self.light = self.entity:find("light")
    self.sound = self.entity:find("sound")
    self.flames = { self.entity:find("flame_1"), self.entity:find("flame_2"), self.entity:find("flame_3") }
    self.x, self.y, self.z = self.entity:position()
    self.size, self.clock = 0, self.stage * 1.7
    if Game.stage >= self.stage then self:burn() end
end

function Brazier:prompt(hero)
    if self.lit then return end
    if self.full then return "Breathe on the wood", "breath" end
    if hero.carried and hero.carried:script().kind == "wood" then return "Put the wood in" end
    if not hero.carried then return "Needs firewood", "none" end
end

function Brazier:use(hero)
    if self.lit or self.full then return false end
    if not hero.carried or hero.carried:script().kind ~= "wood" then return not hero.carried end
    local wood = hero.carried
    hero:let_go()
    wood:destroy()
    self.full = true
    self.wood:set("MeshRenderer", { visible = true })
    Game.sound("put_down", self.x, self.y + 1, self.z)
    return true
end

function Brazier:is_cold() return self.full and not self.lit end

function Brazier:warm()
    if not self:is_cold() then return end
    self:burn()
    Game.sound("ignite", self.x, self.y + 1, self.z)
    Effects.sparks(self.x, self.y + 1.2, self.z, 26, 3.5)
    Game.world:reach(self.stage)
end

function Brazier:burn()
    self.full, self.lit = true, true
    self.wood:set("MeshRenderer", { visible = true })
    for _, flame in ipairs(self.flames) do flame:set("MeshRenderer", { visible = true }) end
    self.sound:set("AudioSource", { volume = 0.9 })
end

function Brazier:on_update(dt)
    if not self.lit then return end
    self.clock = self.clock + dt
    self.size = maze.math.approach(self.size, 1, dt * 1.4)
    local t = self.clock
    for i, flame in ipairs(self.flames) do
        local wave = 1 + 0.16 * math.sin(t * (7 + i) + i * 2) + 0.1 * math.sin(t * (17 + 2 * i))
        local s = self.size * (i == 1 and 1.25 or 0.78)
        flame:set_scale(s * (1.1 - 0.12 * wave), s * wave, s * (1.1 - 0.12 * wave))
        flame:set_rotation(5 * math.sin(t * 3 + i), t * 40 * (i % 2 == 0 and 1 or -1), 5 * math.sin(t * 2.6 + i))
    end
    self.light:set("PointLight", { intensity = 26 * self.size * (1 + 0.07 * math.sin(t * 11) + 0.05 * math.sin(t * 27)) })
    -- Smoke and sparks only where somebody can see them.
    self.wait = (self.wait or 0) - dt
    if self.wait <= 0 and Game.world:near(self.x, self.z, 30) then
        self.wait = Game.random(0.16, 0.34)
        Effects.add("spark", self.x + Game.random(-0.3, 0.3), self.y + 1.4, self.z + Game.random(-0.3, 0.3), Game.random(-0.4, 0.4), Game.random(1.2, 2.4), Game.random(-0.4, 0.4), 0.7, 1.4, 0.3)
        self.count = (self.count or 0) + 1
        if self.count % 2 == 0 then
            Effects.add("smoke", self.x, self.y + 2.1, self.z, Game.random(0.1, 0.5), 1.2, Game.random(-0.2, 0.2), Game.random(0.6, 0.9), 2.0, 0.3)
        end
    end
end

return Brazier

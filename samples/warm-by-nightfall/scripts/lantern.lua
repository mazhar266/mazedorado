-- A small lantern beside the way. Nobody has to light it, but it is nice.
local Game = require("scripts/game")
local Effects = require("scripts/effects")
local lit_materials = require("scripts/lit")
local Lantern = {}

function Lantern:on_start()
    self.x, self.y, self.z = self.entity:position()
    self.light = self.entity:find("light")
    if Game.lit_lanterns[self.entity:name()] then self:shine() end
end

function Lantern:is_cold() return not self.lit end

function Lantern:shine()
    self.lit = true
    self.entity:set("MeshRenderer", { materials = lit_materials.lantern })
    self.light:set("PointLight", { intensity = 4 })
end

function Lantern:warm()
    if self.lit then return end
    self:shine()
    Game.lit_lanterns[self.entity:name()] = true
    Game.lanterns = Game.lanterns + 1
    maze.log.info("lantern", Game.lanterns, "of", Game.world.all_lanterns)
    Game.sound("chime_small", self.x, self.y + 1, self.z, 0.8)
    Effects.sparks(self.x, self.y + 0.9, self.z, 10, 2)
    Game.hud:show_lanterns()
end

return Lantern

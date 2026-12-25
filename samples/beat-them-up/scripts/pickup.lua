local combat = require("scripts/combat")

local Pickup = { properties = { kind = "food", heal = 40, score = 500 } }

function Pickup:on_start()
    self.entity:set("Sprite", { texture = self.properties.kind == "food" and "textures/eggs-fried" or "textures/eggs" })
    self.x, self.y = self.entity:position()
    self.entity:set("Transform", { position = { self.x, self.y, self.y - 1 } })
end

function Pickup:on_update()
    local bob = math.floor(maze.time.now() * 3) % 2
    self.entity:set("Sprite", { pivot = { 0.5, 0.85 + bob / 32 } })
    local hero = combat.stage:target()
    if not hero or hero.z > 8 or math.abs(hero.x - self.x) > 18 or math.abs(hero.y - self.y) > 14 then return end
    combat.sound("pickup", 1)
    if self.properties.kind == "food" then
        hero:heal(self.properties.heal)
        combat.stage:message("+" .. self.properties.heal .. " HEALTH", self.x, self.y - 40)
    else
        combat.stage:add_score(self.properties.score)
        combat.stage:message("EGGS SAVED +" .. self.properties.score, self.x, self.y - 40)
    end
    self.entity:destroy()
end

return Pickup

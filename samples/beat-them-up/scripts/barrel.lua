-- Two blows break it. Some hide something.
local combat = require("scripts/combat")
local Fighter = require("scripts/fighter")

local Barrel = Fighter.extend({ properties = { hp = 12, drop = "" } })

function Barrel:on_start()
    self:setup({ team = "prop", hp = self.properties.hp, height = 38, front = 12, back = 12, looks = 1, feet = { 0.5, 43 / 48 },
        frame_height = 48, shadow_size = 1.4 })
    self.entered = true
end

function Barrel:on_update(dt)
    if self:tick(dt) and self.dead then
        self:move(dt)
        if self.time > 0.7 then self.entity:destroy() end
    end
    if self.entity:valid() then self:draw() end
end

function Barrel:take_hit(attacker, spec)
    self:hurt(spec)
    if self.hp == 0 then
        self.dead, self.safe = true, 0.7
        self.vx, self.vz = attacker.face * 60, 120
        self:change("broken", "broken")
        combat.sound("smash", 0.5)
        if self.properties.drop ~= "" then
            maze.spawn("prefabs/pickup", { x = self.x, y = self.y, properties = { kind = self.properties.drop } })
        end
    end
    return true
end

return Barrel

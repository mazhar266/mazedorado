-- Tanks, trucks and soldiers. The ones that drive turn around at obstacles.
local Unit = require("scripts/unit")

local Enemy = {
    properties = {
        health = 100,           -- 0: cannot be hit and has no health bar
        shot_velocity = { 0, 0 },
        shot_interval = 0,      -- seconds; 0: does not shoot
        shot_lifetime = 2,
        shot_damage = 10,
    },
}

function Enemy:on_start()
    Unit.start(self)
    Unit.start_gun(self)
end

function Enemy:on_late_update()
    Unit.follow(self)
end

function Enemy:on_contact_begin(other)
    if not other:has_tag("obstacle") or not self.entity:has("RigidBody") then return end
    local vx, vy = self.entity:velocity()
    -- Only when driving towards it. Two obstacles touched at once would turn the enemy twice.
    local x, y = self.entity:position()
    local other_x, other_y = other:position()
    if (other_x - x) * vx + (other_y - y) * vy <= 0 then return end

    local sprite = self.entity:get("Sprite")
    self.entity:set("Sprite", {
        flip_x = sprite.flip_x ~= (vx ~= 0),
        flip_y = sprite.flip_y ~= (vy ~= 0),
    })
    self.entity:set_velocity(-vx, -vy)
end

function Enemy:take_damage(amount) Unit.take_damage(self, amount) end
function Enemy:on_destroy() Unit.stop(self) end

return Enemy

-- Something Fenn can carry: wood, a crate or a basket of coal.
local Game = require("scripts/game")
local Carry = { properties = { kind = "crate" } }

local names = { wood = "Take the wood", crate = "Lift the crate", coal = "Take the coal" }

function Carry:on_start()
    self.kind = self.properties.kind
    self.home = { self.entity:position() }
    self.lowest = self.home[2] - 4
end

function Carry:prompt(hero)
    if not hero.carried then return names[self.kind] end
end

function Carry:use(hero)
    if hero.carried then return false end
    self.physics = { body = self.entity:get("RigidBody3D"), form = self.entity:get("Collider3D") }
    self.physics.body.velocity = { 0, 0, 0 }
    self.entity:remove("RigidBody3D")
    self.entity:remove("Collider3D")
    hero:pick_up(self.entity)
    return true
end

function Carry:put_down(x, y, z, yaw)
    self.entity:set_parent(nil, false)
    self.entity:teleport(x, y, z)
    self.entity:set_rotation(0, yaw + 90, 0)
    self.entity:add("Collider3D", self.physics.form)
    self.entity:add("RigidBody3D", self.physics.body)
    self.physics = nil
end

function Carry:on_update(dt)
    if self.physics then return end
    self.wait = (self.wait or 0) + dt
    if self.wait < 0.5 then return end
    self.wait = 0
    local x, y, z = self.entity:position()
    -- What fell into the brook or from the ledge, or lies beside the way, comes back.
    if y > self.lowest and Game.off_the_way(x, y, z) < 0.9 and not (z > -41 and z < -27 and y < -0.8) then return end
    self.entity:set_velocity(0, 0, 0)
    self.entity:teleport(self.home[1], self.home[2] + 0.2, self.home[3])
    Game.hud:say("It is back where you found it.", 2)
end

return Carry

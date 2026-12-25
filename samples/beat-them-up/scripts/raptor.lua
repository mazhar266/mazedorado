-- Hops to the nearest prey, crouches, and leaps with open claws. It does not care who it bites.
local combat = require("scripts/combat")
local Fighter = require("scripts/fighter")

local Raptor = Fighter.extend({ properties = { title = "RAPTOR", hp = 24, speed = 85, damage = 9, score = 150 } })

function Raptor:on_start()
    local p = self.properties
    self:setup({ team = "dino", hp = p.hp, height = 28, front = 12, back = 12, looks = 1, feet = { 0.5, 1 },
        frame_height = 32, light = true, title = p.title, score = p.score })
    self.rest = 0.4 + math.random() * 0.6
    self.already = {}
end

function Raptor:on_update(dt)
    if self:tick(dt) then self[self.state](self, dt) end
    if self.entity:valid() then self:draw() end
end

function Raptor:prey()
    local best, distance
    for _, other in ipairs(combat.fighters()) do
        if other.team == "gang" or (other.team == "hero" and combat.stage:target()) then
            local d = maze.math.distance(self.x, self.y, other.x, other.y)
            if other.team == "gang" then d = d + 40 end   -- the hero smells better
            if not distance or d < distance then best, distance = other, d end
        end
    end
    return best
end

function Raptor:idle(dt)
    self.tilt = 0
    self.rest = self.rest - dt
    local prey = self:prey()
    if not prey then
        self.entity:play("idle")
        return
    end
    self:face_to(prey.x)
    local gap, dy = math.abs(prey.x - self.x), prey.y - self.y
    if self.rest <= 0 and gap > 30 and gap < 85 and math.abs(dy) < 8 then
        self.already = {}
        combat.sound("raptor", 0.35)
        self:change("windup", "idle")
        return
    end
    local want = prey.x + (self.x < prey.x and -60 or 60)
    local dx = want - self.x
    self.vx = math.abs(dx) > 6 and (dx > 0 and 1 or -1) * self.properties.speed or 0
    self.vy = math.abs(dy) > 4 and (dy > 0 and 1 or -1) * self.properties.speed * 0.6 or 0
    if self.z == 0 and (self.vx ~= 0 or self.vy ~= 0) then self.vz = 70 end
    self.entity:play((self.vx ~= 0 or self.vy ~= 0) and "run" or "idle")
    self:move(dt)
end

function Raptor:windup()
    self.z = 0
    self.tilt = -18 * math.min(1, self.time / 0.3)
    self.flash = self.time > 0.28 and 0.05 or 0
    if self.time > 0.42 then
        self.tilt, self.vx, self.vy, self.vz = 0, self.face * 210, 0, 150
        self:change("leap", "bite")
    end
end

function Raptor:leap(dt)
    if combat.strike(self, { from = 0, to = 18, depth = 11, high = 30, damage = self.properties.damage, push = 70 },
        self.already) > 0 then
        combat.sound("jab", 0.5)
        self.vx = self.vx * 0.3
    end
    if self:move(dt) then
        self.rest = 0.9 + math.random() * 0.7
        self:change("idle", "idle")
    end
end

function Raptor:take_hit(attacker, spec)
    if not self:can_be_hit() then return false end
    self:hurt(spec)
    self.tilt = 0
    combat.stage:show_enemy(self)
    if attacker.team == "hero" then self.by_hero = true end
    self.thrown, self.already = spec.thrown, { [self] = true }
    self:launch(attacker, { push = spec.push, lift = spec.lift or 80, forward = spec.forward }, "idle")
    return true
end

function Raptor:flying(dt)
    self.tilt = self.tilt - 500 * dt * (self.vz ~= 0 and self.max_hp > self.hp and self.time > 0.1 and 1 or 0)
    if self.thrown and combat.strike(self, { team = "thrown", from = -12, to = 12, depth = 16, low = -10, damage = 12,
        push = 120, lift = 170 }, self.already) > 0 then
        combat.sound("slam", 0.5)
    end
    if self:move(dt) then
        self.tilt, self.thrown = 0, nil
        self:change("down", self.hp == 0 and "dead" or "idle")
        if self.hp == 0 then
            self.dead, self.safe = true, 0.9
            maze.events.emit("enemy_defeated", self)
        end
    end
end

function Raptor:down()
    if self.dead then
        if self.time > 0.9 then self.entity:destroy() end
    elseif self.time > 0.2 then
        self.rest = 0.4
        self:change("idle", "idle")
    end
end

return Raptor

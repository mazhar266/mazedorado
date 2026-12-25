-- A member of the gang. At most two at a time come close; the others wait at a distance.
local combat = require("scripts/combat")
local Fighter = require("scripts/fighter")

local Gang = Fighter.extend({ properties = {
    title = "PUNK", hp = 38, speed = 58, damage = 7, windup = 0.42, rest = 1.1, heavy = false, score = 100,
} })

function Gang:on_start()
    local p = self.properties
    self:setup({ team = "gang", hp = p.hp, height = 44, front = 9, back = 9, looks = -1, feet = { 44 / 96, 1 },
        frame_height = 63, light = true, title = p.title, score = p.score, face = -1 })
    self.rest = 0.3 + math.random() * 0.8
    self.side = math.random(2) == 1 and 1 or -1
    self.distance = 70 + math.random() * 40
    self.lane = math.random(-36, 36)
    self.already = {}
end

function Gang:on_update(dt)
    if self:tick(dt) then self[self.state](self, dt) end
    if self.entity:valid() then self:draw() end
end

function Gang:idle(dt)
    local hero = combat.stage:target()
    self.rest = self.rest - dt
    if not hero then
        self.vx, self.vy = 0, 0
        self.entity:play("idle")
        return
    end
    self:face_to(hero.x)
    local close = self.rest <= 0 and combat.stage:claim(self)
    local side = self.x < hero.x and -1 or 1
    local goal_x = hero.x + (close and side * 30 or self.side * self.distance)
    local goal_y = close and hero.y or maze.math.clamp(hero.y + self.lane, combat.top + 4, combat.bottom - 4)
    local dx, dy = goal_x - self.x, goal_y - self.y
    if close and math.abs(hero.x - self.x) < 36 and math.abs(dy) < 6 then
        self.vx, self.vy, self.already = 0, 0, {}
        self:change("windup", "ready")
        return
    end
    self.vx, self.vy = 0, 0
    if maze.math.length(dx, dy) > 5 then
        local nx, ny = maze.math.normalize(dx, dy)
        self.vx, self.vy = nx * self.properties.speed, ny * self.properties.speed * 0.8
    end
    self.entity:play((self.vx ~= 0 or self.vy ~= 0) and "walk" or "idle")
    self:move(dt)
end

function Gang:windup()
    if self.time < self.properties.windup then return end
    combat.sound("swing", 0.25)
    self:change("attack", "punch")
end

function Gang:attack()
    if self.time < 0.14 then
        local p = self.properties
        combat.strike(self, { from = 6, to = 38, depth = 10, low = 20, damage = p.damage, push = p.heavy and 150 or 60,
            lift = p.heavy and 170 or nil }, self.already)
    elseif self.time > 0.35 then
        self:relax()
    end
end

function Gang:relax()
    combat.stage:release(self)
    self.rest = self.properties.rest * (0.7 + math.random() * 0.6)
    self.side = -self.side
    self:change("idle", "idle")
end

function Gang:take_hit(attacker, spec)
    if not self:can_be_hit() then return false end
    self:hurt(spec)
    combat.stage:release(self)
    combat.stage:show_enemy(self)
    if attacker.team == "hero" then self.by_hero = true end
    if spec.lift or self.hp == 0 or self.z > 0 then
        self.thrown, self.already = spec.thrown, { [self] = true }
        self:launch(attacker, { push = spec.push, lift = spec.lift or 160, forward = spec.forward }, "fly")
    else
        self:face_to(attacker.x)
        self.vx = -self.face * spec.push
        self:change("stagger", "hurt")
    end
    return true
end

function Gang:stagger(dt)
    self.vx, self.vy = self.vx * 0.88, 0
    self:move(dt)
    if self.time > 0.32 then
        self.rest = 0.2
        self:change("idle", "idle")
    end
end

function Gang:flying(dt)
    if self.thrown and combat.strike(self, { team = "thrown", from = -14, to = 14, depth = 16, low = -10, damage = 12,
        push = 120, lift = 170 }, self.already) > 0 then
        combat.sound("slam", 0.5)
    end
    if self:move(dt) then
        self.thrown = nil
        combat.sound("slam", 0.3)
        combat.spark(self.x, self.y, 2, 4, { 120, 150, 170 })
        self:change("down", "down")
        if self.hp == 0 then self:die() end
    end
end

function Gang:down()
    if self.dead then
        if self.time > 0.9 then self.entity:destroy() end
    elseif self.time > 0.8 then
        self.safe, self.rest = 0.4, 0.4
        self:change("idle", "idle")
    end
end

function Gang:die()
    self.dead, self.safe = true, 0.9
    maze.events.emit("enemy_defeated", self)
end

return Gang

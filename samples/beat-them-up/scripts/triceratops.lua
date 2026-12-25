-- Scrapes the ground and charges through the whole street. Light blows do not stop it; after a charge it is dizzy.
local combat = require("scripts/combat")
local Fighter = require("scripts/fighter")

local Triceratops = Fighter.extend({ properties = { title = "TRICERATOPS", hp = 110, speed = 45, damage = 16, score = 500 } })

function Triceratops:on_start()
    local p = self.properties
    self:setup({ team = "dino", hp = p.hp, height = 40, front = 34, back = 26, looks = 1, feet = { 0.5, 62 / 64 },
        frame_height = 64, title = p.title, score = p.score, shadow_size = 3, face = -1, big = true, margin = 48,
        behind = 15 })
    self:change("arrive")
    self.already = {}
end

function Triceratops:on_update(dt)
    if self:tick(dt) then self[self.state](self, dt) end
    if self.entity:valid() then self:draw() end
end

function Triceratops:idle(dt)
    local hero = combat.stage:target()
    if not hero then return self.entity:play("idle") end
    self:face_to(hero.x)
    local dy = hero.y - self.y
    self.vx = math.abs(hero.x - self.x) > 170 and self.face * self.properties.speed or 0
    self.vy = math.abs(dy) > 4 and (dy > 0 and 1 or -1) * self.properties.speed or 0
    self.entity:play((self.vx ~= 0 or self.vy ~= 0) and "walk" or "idle")
    self:move(dt)
    if self.time > 0.7 and math.abs(dy) < 8 and self.vx == 0 then
        combat.sound("snort", 0.7)
        self:change("scrape", "walk")
    end
end

function Triceratops:scrape()
    self.tilt = 5
    if self.time * 10 % 2 < 0.2 then combat.spark(self.x - self.face * 24, self.y, 2, 2, { 120, 150, 170 }) end
    if self.time > 0.75 then
        self.tilt, self.already = 3, {}
        self:change("charge", "run")
    end
end

function Triceratops:charge(dt)
    self.vx, self.vy = self.face * 270, 0
    if combat.strike(self, { from = 10, to = 40, depth = 14, damage = self.properties.damage, push = 200, lift = 210 },
        self.already) > 0 then
        combat.sound("slam", 0.6)
        maze.events.emit("shake", 4)
    end
    self:move(dt)
    local stage = combat.stage
    if (self.face > 0 and self.x >= stage.right - self.margin) or (self.face < 0 and self.x <= stage.left + self.margin) or self.time > 2 then
        maze.events.emit("shake", 5)
        combat.sound("smash", 0.5)
        self:change("dizzy", "idle")
    end
end

function Triceratops:dizzy()
    self.tilt = math.floor(self.time * 8) % 2 == 0 and 2 or -2
    if self.time > 2.4 then
        self.tilt = 0
        self:change("idle", "idle")
    end
end

function Triceratops:take_hit(attacker, spec)
    if self.state == "dying" or self.state == "arrive" then return false end
    self:hurt(spec)
    combat.stage:show_enemy(self)
    if attacker.team == "hero" then self.by_hero = true end
    if self.hp == 0 then
        self.dead, self.tilt = true, 0
        self:change("dying", "dead")
        combat.sound("snort", 0.8)
        maze.events.emit("enemy_defeated", self)
    end
    return true
end

function Triceratops:dying()
    if self.time > 0.6 then self.safe = 1 end
    if self.time > 1.4 then self.entity:destroy() end
end

return Triceratops

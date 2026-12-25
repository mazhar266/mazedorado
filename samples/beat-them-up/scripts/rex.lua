-- The boss. It bites in front, stamps so that the street shakes (jump!), and charges with its mouth open.
local combat = require("scripts/combat")
local Fighter = require("scripts/fighter")

local Rex = Fighter.extend({ properties = { title = "TYRANNOSAURUS", hp = 300, speed = 42, score = 5000 } })

function Rex:on_start()
    local p = self.properties
    self:setup({ team = "dino", hp = p.hp, height = 95, front = 62, back = 40, looks = 1, feet = { 84 / 192, 124 / 128 },
        frame_height = 128, title = p.title, score = p.score, shadow_size = 4.5, face = -1, big = true, margin = 95,
        behind = 60 })
    self:change("arrive")
    self.y = 170
    self.rest, self.moves, self.already = 0.5, 0, {}
end

function Rex:on_update(dt)
    if self:tick(dt) then self[self.state](self, dt) end
    if self.entity:valid() then self:draw() end
end

function Rex:idle(dt)
    local hero = combat.stage:target()
    self.rest = self.rest - dt
    self.tilt = 0
    if not hero then return self.entity:play("idle") end
    local gap = math.abs(hero.x - self.x)
    if gap > 30 then self:face_to(hero.x) end
    local dy = hero.y - self.y
    self.vx = gap > 75 and self.face * self.properties.speed * (self.angry and 1.5 or 1) or 0
    self.vy = math.abs(dy) > 5 and (dy > 0 and 1 or -1) * self.properties.speed * 0.8 or 0
    local walks = self.vx ~= 0 or self.vy ~= 0
    self.entity:play(walks and "walk" or "idle")
    if walks and self.time % 0.5 < dt then maze.events.emit("shake", 1) end
    self:move(dt)
    self.y = math.max(self.y, 132)
    if self.rest > 0 then return end
    if self.angry and not self.called then
        self.called = true
        combat.stage:spawn("raptor", -1)
        combat.stage:spawn("raptor", 1)
        return self:roar_then("charge")
    end
    if gap < 100 then
        self.moves = self.moves + 1
        self.already = {}
        if self.moves % 3 == 0 then
            self:change("raise", "idle")
        elseif math.abs(dy) < 14 then
            self:change("aim", "idle")
        end
    elseif gap > 130 and math.abs(dy) < 12 then
        self:roar_then("charge")
    end
end

function Rex:roar_then(next_state)
    self.next_state, self.already = next_state, {}
    self:change("roar", "bite")
    combat.sound("roar", 0.8)
    maze.events.emit("shake", 5)
end

function Rex:roar()
    self.tilt = -6
    if self.time > 0.9 then
        self.tilt = 4
        self:change(self.next_state, "charge")
    end
end

function Rex:charge(dt)
    self.vx, self.vy = self.face * (self.angry and 230 or 190), 0
    self:move(dt)
    if combat.strike(self, { from = 20, to = 84, depth = 18, damage = 18, push = 190, lift = 210 }, self.already) > 0 then
        combat.sound("slam", 0.6)
    end
    local stage = combat.stage
    if self.time > 1.6 or (self.face > 0 and self.x >= stage.right - self.margin) or (self.face < 0 and self.x <= stage.left + self.margin) then
        maze.events.emit("shake", 6)
        combat.sound("smash", 0.5)
        self:pause(1.6)
    end
end

function Rex:aim()
    self.tilt = -9 * math.min(1, self.time / 0.3)
    self.flash = self.time > 0.35 and 0.05 or 0
    if self.time > (self.angry and 0.45 or 0.6) then
        self:change("bite", "bite")
        combat.sound("snort", 0.8)
    end
end

function Rex:bite()
    self.tilt = 12
    if self.time < 0.18 then
        combat.strike(self, { from = 25, to = 96, depth = 15, damage = 16, push = 170, lift = 180 }, self.already)
    elseif self.time > 0.45 then
        self:pause(1.1)
    end
end

function Rex:raise()
    self.tilt = -7
    self.flash = self.time > 0.4 and 0.05 or 0
    if self.time < 0.65 then return end
    self.tilt = 3
    self:change("stamp", "bite")
    combat.sound("smash", 0.8)
    maze.events.emit("shake", 8)
    for i = -3, 3 do combat.spark(self.x + i * 28, self.y, 2, 3, { 160, 180, 190 }) end
end

function Rex:stamp()
    -- Only who stands on the ground is hit.
    if self.time < 0.12 then
        combat.strike(self, { from = -110, to = 110, depth = 46, low = 0, high = 8, damage = 14, push = 110, lift = 200 },
            self.already)
    elseif self.time > 0.5 then
        self:pause(1.3)
    end
end

function Rex:pause(seconds)
    self.tilt = 0
    self.rest = self.angry and seconds * 0.7 or seconds
    self:change("idle", "idle")
end

function Rex:take_hit(attacker, spec)
    if self.state == "dying" or self.state == "arrive" then return false end
    self:hurt(spec)
    combat.stage:show_enemy(self)
    if self.hp <= self.max_hp / 2 then self.angry = true end
    if self.hp == 0 then
        self.dead, self.by_hero, self.tilt = true, true, 0
        self:change("dying", "dead")
        combat.sound("roar", 0.8)
        maze.events.emit("shake", 9)
        maze.events.emit("enemy_defeated", self)
    end
    return true
end

function Rex:dying() end   -- stays where it fell

return Rex

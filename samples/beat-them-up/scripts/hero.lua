local combat = require("scripts/combat")
local Fighter = require("scripts/fighter")

local Hero = Fighter.extend({ properties = { speed = 105, depth_speed = 72, hp = 100, lives = 3 } })

-- The chain of blows. `hit` is the time in which it can hit, `length` the time until the next blow.
local chain = {
    { clip = "jab", hit = { 0.05, 0.13 }, length = 0.2, sound = "jab", from = 8, to = 34, low = 20, damage = 6, push = 30 },
    { clip = "jab", hit = { 0.05, 0.13 }, length = 0.2, sound = "jab", from = 8, to = 34, low = 20, damage = 6, push = 30 },
    { clip = "punch", hit = { 0.07, 0.17 }, length = 0.27, sound = "punch", from = 8, to = 40, low = 20, damage = 9, push = 50 },
    { clip = "kick", hit = { 0.15, 0.27 }, length = 0.42, sound = "kick", from = 8, to = 44, low = 15, damage = 15, push = 190, lift = 190 },
}
local air = {
    up = { clip = "jump_kick", sound = "kick", from = -4, to = 32, low = 5, high = 70, depth = 14, damage = 12, push = 90, lift = 230 },
    dive = { clip = "dive_kick", sound = "kick", from = 4, to = 42, low = -12, high = 45, depth = 14, damage = 14, push = 210, lift = 170 },
}

function Hero:on_start()
    self:setup({ team = "hero", hp = self.properties.hp, height = 44, front = 8, back = 8, looks = 1,
        feet = { 44 / 96, 1 }, frame_height = 63 })
    self.lives = self.properties.lives
    self.blow, self.queued, self.already = 0, 0, {}
    maze.events.emit("hero_changed", self)
end

function Hero:on_update(dt)
    if self:tick(dt) then
        self.queued = math.max(0, self.queued - dt)
        if maze.input.pressed("attack") then self.queued = 0.25 end
        self[self.state](self, dt)
    elseif maze.input.pressed("attack") then
        self.queued = 0.25
    end
    self:draw()
end

function Hero:steer()
    if not combat.stage.playing then return 0, 0 end
    local mx, my = maze.input.axis("move_x"), maze.input.axis("move_y")
    if maze.math.length(mx, my) > 1 then mx, my = maze.math.normalize(mx, my) end
    return mx, my
end

function Hero:idle(dt)
    local mx, my = self:steer()
    if mx ~= 0 then self.face = mx > 0 and 1 or -1 end
    self.vx, self.vy = mx * self.properties.speed, my * self.properties.depth_speed
    self.entity:play((mx ~= 0 or my ~= 0) and "walk" or "idle")
    self:move(dt)
    if not combat.stage.playing then return end
    if maze.input.pressed("jump") then
        self.vz, self.vy = 265, self.vy * 0.5
        self.kick = nil
        combat.sound("swing", 0.3)
        self:change("jump", "jump")
    elseif maze.input.pressed("throw") then
        self:grab()
    elseif self.queued > 0 then
        self:strike_next()
    end
end

function Hero:strike_next()
    -- The next blow of the chain if the last one hit and was not long ago.
    local now = maze.time.now()
    self.blow = (self.landed and now - (self.blow_end or 0) < 0.35) and self.blow % #chain + 1 or 1
    self.queued, self.landed, self.already = 0, false, {}
    local mx = self:steer()
    if mx ~= 0 then self.face = mx > 0 and 1 or -1 end
    combat.sound(self.blow == 4 and "heavy-swing" or "swing", 0.25)
    self:change("attack", chain[self.blow].clip)
end

function Hero:attack(dt)
    local blow = chain[self.blow]
    if self.time >= blow.hit[1] and self.time <= blow.hit[2] then self:try(blow) end
    if self.time >= blow.length then
        self.blow_end = maze.time.now()
        self:change("idle")
        if self.queued > 0 then self:strike_next() end
    end
end

function Hero:try(spec)
    local count = combat.strike(self, spec, self.already)
    if count == 0 then return end
    self.landed = true
    self.freeze = spec.lift and 0.08 or 0.04
    combat.sound(spec.sound, 0.55)
    if spec.lift then maze.events.emit("shake", 2.5) end
    maze.events.emit("combo", count)
end

function Hero:jump(dt)
    if not self.kick and self.queued > 0 then
        self.queued, self.already = 0, {}
        self.kick = math.abs(self.vx) > 20 and air.dive or air.up
        self.entity:play(self.kick.clip, true)
        combat.sound("heavy-swing", 0.25)
    end
    if self.kick then self:try(self.kick) end
    if self:move(dt) then
        self.queued = 0
        self:change("idle")
    end
end

-- Throws the nearest enemy in front. It hits everybody on its way.
function Hero:grab()
    local best, distance
    for _, other in ipairs(combat.fighters()) do
        local ahead = (other.x - self.x) * self.face
        if other.light and other.z == 0 and other.safe <= 0 and ahead > -6 and ahead < 38 and math.abs(other.y - self.y) <= 14
            and (not distance or ahead < distance) and other.state ~= "down" then
            best, distance = other, ahead
        end
    end
    self.already = {}
    self:change("throwing", "punch")
    combat.sound("heavy-swing", 0.3)
    if best then
        best:take_hit(self, { damage = 10, push = 260, lift = 190, forward = true, thrown = true })
        combat.sound("slam", 0.5)
        maze.events.emit("combo", 1)
        maze.events.emit("shake", 2)
    end
end

function Hero:throwing()
    if self.time > 0.35 then self:change("idle") end
end

function Hero:take_hit(attacker, spec)
    if self.safe > 0 or self.state == "flying" or self.state == "down" or not combat.stage.playing then return false end
    self:hurt(spec)
    self.landed = false
    combat.sound(spec.lift and "slam" or "punch", 0.5)
    maze.events.emit("hero_changed", self)
    if spec.lift or self.hp == 0 or self.z > 0 then
        self:launch(attacker, { push = math.max(spec.push, 90), lift = spec.lift or 170 }, "hurt")
        maze.events.emit("shake", 4)
    else
        self.vx = attacker.x < self.x and spec.push or -spec.push
        self:change("stagger", "hurt")
    end
    return true
end

function Hero:stagger(dt)
    self.vx, self.vy = self.vx * 0.85, 0
    self:move(dt)
    if self.time > 0.28 then self:change("idle") end
end

function Hero:flying(dt)
    self.tilt = -math.min(80, self.time * 260)
    if self:move(dt) then
        combat.sound("slam", 0.4)
        self:change("down")
    end
end

function Hero:down()
    self.tilt = -80
    if self.time < 0.7 then return end
    if self.hp > 0 or combat.stage.won then return self:stand(1.2) end
    if self.lives > 1 then
        self.lives = self.lives - 1
        return self:revive()
    end
    if not self.dead then
        self.dead, self.lives = true, 0
        maze.log.info("hero defeated")
        maze.events.emit("hero_changed", self)
        maze.events.emit("hero_defeated")
    end
end

function Hero:stand(safe)
    self.tilt, self.safe = 0, safe
    self:change("idle")
end

-- Back on the feet with full health. The shock throws everybody near to the ground.
function Hero:revive()
    self.dead, self.hp = false, self.max_hp
    self:stand(2.5)
    self.entity:play("jump_kick", true)
    combat.strike(self, { from = -90, to = 90, depth = 60, damage = 5, push = 160, lift = 200 }, {})
    combat.sound("smash", 0.6)
    maze.events.emit("shake", 6)
    maze.events.emit("hero_changed", self)
end

function Hero:heal(amount)
    self.hp = math.min(self.max_hp, self.hp + amount)
    maze.events.emit("hero_changed", self)
end

return Hero

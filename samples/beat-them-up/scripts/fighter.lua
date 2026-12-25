-- What the hero, the gang and the dinosaurs have in common. Their scripts copy these functions with `extend`.
local combat = require("scripts/combat")

local Fighter = {}

function Fighter.extend(script)
    for name, value in pairs(Fighter) do
        if name ~= "extend" and script[name] == nil then script[name] = value end
    end
    return script
end

-- `t` needs: team, hp, height, front, back, feet (pivot: x of the body and y of the feet, 0 to 1), looks (the side
-- the picture looks to: 1 or -1).
function Fighter:setup(t)
    for key, value in pairs(t) do self[key] = value end
    self.x, self.y = self.entity:position()
    self.z, self.vx, self.vy, self.vz = 0, 0, 0, 0
    self.face = self.face or 1
    self.margin = self.margin or 12   -- distance to the edges of the arena
    self.max_hp = self.hp
    self.state, self.time = "idle", 0
    self.freeze, self.flash, self.safe, self.tilt = 0, 0, 0, 0
    self.shadow = maze.spawn("prefabs/shadow", { x = self.x, y = self.y })
    self.shadow:set("Transform", { scale = { self.shadow_size or 1, self.shadow_size or 1 } })
    self.ready = true
    self:draw()
end

function Fighter:on_destroy()
    if self.shadow and self.shadow:valid() then self.shadow:destroy() end
end

function Fighter:change(state, clip)
    self.state, self.time = state, 0
    if clip then self.entity:play(clip, true) end
end

-- Counts the timers. False while the fighter is frozen for an instant by a hit.
function Fighter:tick(dt)
    self.flash = math.max(0, self.flash - dt)
    if self.freeze > 0 then
        self.freeze = self.freeze - dt
        self.entity:set("SpriteAnimation", { playing = self.freeze <= 0 })
        return false
    end
    self.safe = math.max(0, self.safe - dt)
    self.time = self.time + dt
    return true
end

-- Moves by the velocity. Returns true in the step in which the fighter lands.
function Fighter:move(dt)
    self.x = self.x + self.vx * dt
    self.y = maze.math.clamp(self.y + self.vy * dt, combat.top, combat.bottom)
    local stage = combat.stage
    if stage then
        local low, high = stage.left + self.margin, stage.right - self.margin
        self.entered = self.entered or (self.x >= low and self.x <= high)
        if self.entered then self.x = maze.math.clamp(self.x, low, high) end
    end
    if self.z > 0 or self.vz > 0 then
        self.vz = self.vz - combat.gravity * dt
        self.z = self.z + self.vz * dt
        if self.z <= 0 then
            self.z, self.vz = 0, 0
            return true
        end
    end
    return false
end

function Fighter:draw()
    local e = self.entity
    e:set_position(self.x, self.y)
    -- Nearer fighters are drawn in front. A big one is drawn further back, so that it does not hide the hero.
    e:set("Transform", { position = { self.x, self.y, self.y - (self.behind or 0) }, rotation = self.tilt * self.face })
    local turned = self.face ~= self.looks
    local px, py = self.feet[1], self.feet[2]
    local _, h = e:scale()
    e:set("Sprite", {
        flip_x = turned,
        pivot = { turned and 1 - px or px, py + self.z / (self.frame_height * h) },
        color = self.flash > 0 and { 255, 120, 110 } or self.color or { 255, 255, 255 },
        visible = self.safe <= 0 or math.floor(self.safe * 16) % 2 == 0,
    })
    self.shadow:set_position(self.x, self.y - 2 * (self.shadow_size or 1) + 2)
end

-- The part of a hit that is the same for all.
function Fighter:hurt(spec)
    self.hp = math.max(0, self.hp - spec.damage)
    self.flash = 0.12
    if not self.big then self.freeze = spec.lift and 0.09 or 0.05 end
end

-- A fighter in the air can be hit twice more, and not at all once it is beaten.
function Fighter:can_be_hit()
    if self.dead or self.hp == 0 or self.state == "down" or self.safe > 0 then return false end
    if self.state ~= "flying" then
        self.juggled = 0
        return true
    end
    if self.time < 0.15 or self.juggled >= 2 then return false end
    self.juggled = self.juggled + 1
    return true
end

-- Off the feet and away from the attacker.
function Fighter:launch(attacker, spec, clip)
    local dir = attacker.x <= self.x and 1 or -1
    if spec.forward then dir = attacker.face end
    self.face = -dir
    self.vx, self.vy, self.vz = dir * spec.push, 0, spec.lift
    self:change("flying", clip)
end

-- A big animal walks into view before it fights, and nothing hurts it until then.
function Fighter:arrive(dt)
    self:face_to((combat.stage.left + combat.stage.right) / 2)
    self.vx, self.vy = self.face * 80, 0
    self.entity:play("walk")
    self:move(dt)
    if self.entered then self:change("idle", "idle") end
end

function Fighter:face_to(x)
    if x ~= self.x then self.face = x > self.x and 1 or -1 end
end

return Fighter

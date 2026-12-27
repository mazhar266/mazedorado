-- Fenn: walks, jumps, carries things and breathes warm air.
local Exact = require("scripts/exact")
local Controls = require("scripts/controls")
local Game = require("scripts/game")
local Effects = require("scripts/effects")

local Hero = {
    properties = {
        speed = 5.4, carry_speed = 4.2, jump = 7.7, carry_jump = 5.2,
        ground = 46, air = 20,         -- metres per second squared
        coyote = 0.12, buffer = 0.14,  -- seconds
        reach = 1.75, breath_length = 3.3, breath_pause = 0.42,
    },
}

function Hero:on_start()
    Game.hero = self
    self.body = self.entity:find("body")
    self.hold = self.entity:find("hold")
    self.glow = self.entity:find("glow")
    self.embers = Game.embers
    self.vx, self.vz = 0, 0            -- how it wants to move
    self.push_x, self.push_z = 0, 0    -- wind and knocks
    self.yaw = 0
    self.since_ground, self.since_jump = 0, 1
    self.breath, self.safe, self.hurt_time, self.pose = 0, 0, 0, 0
    self.pace, self.fall = 0, 0
    self.on_ground = true
    local x, y, z = self.entity:position()
    self.safe_x, self.safe_y, self.safe_z = x, y, z
    self.x, self.y, self.z = x, y, z
end

function Hero:place(x, y, z, yaw)
    self.entity:teleport(x, y, z)
    self.entity:set_velocity(0, 0, 0)
    self.vx, self.vz, self.push_x, self.push_z = 0, 0, 0, 0
    self.x, self.y, self.z = x, y, z
    self.safe_x, self.safe_y, self.safe_z = x, y, z
    self.yaw = yaw or self.yaw
    self.body:set_rotation(0, self.yaw, 0)
    self.fall, self.since_ground = 0, 0
end

function Hero:animate(name, seconds, options)
    self.body:play(name, options or { loop = false, fade = 0.08, restart = true })
    self.pose = seconds
end

-- --- Every step ----------------------------------------------------------------

function Hero:on_update(dt)
    self.x, self.y, self.z = self.entity:position()
    self.breath = math.max(0, self.breath - dt)
    self.hurt_time = math.max(0, self.hurt_time - dt)
    self.pose = math.max(0, self.pose - dt)
    self.on_ground = self.entity:on_ground()
    if not Game.running() then
        self.vx, self.vz = 0, 0
        local _, vy = self.entity:velocity()
        self.entity:set_velocity(0, vy, 0)
        self:move_body(0, dt)
        Game.hud:prompt()
        return
    end

    self:walk(dt)
    self:remember_safe_place(dt)
    self:check_fall()
    if self.carried and not self.carried:valid() then self.carried = nil end
    self:choose_target()
    if Controls.pressed("use") then self:use() end
    if Controls.pressed("breath") then self:breathe() end
    if self.turning then self:turn_wheel(dt) end
end

function Hero:walk(dt)
    local p = self.properties
    local mx, mz = Controls.move()
    local size = Exact.length(mx, mz)
    if size > 1 then mx, mz = mx / size, mz / size end
    if self.turning then mx, mz, size = 0, 0, 0 end
    local s, c = Exact.sin(Game.camera.yaw), Exact.cos(Game.camera.yaw)
    -- mz is negative for forward.
    local wx, wz = mx * c + mz * s, -mx * s + mz * c
    local speed = self.carried and p.carry_speed or p.speed
    local _, vy = self.entity:velocity()

    if self.on_ground then
        if self.fall > 7 then self:land(self.fall) end
        self.since_ground, self.fall = 0, 0
        self.jumping = false
    else
        self.since_ground = self.since_ground + dt
        self.fall = math.max(self.fall, -vy)
    end
    self.since_jump = Controls.pressed("jump") and 0 or self.since_jump + dt

    local step = (self.on_ground and p.ground or p.air) * dt
    local dx, dz = wx * speed - self.vx, wz * speed - self.vz
    local d = Exact.length(dx, dz)
    if d > step then dx, dz = dx / d * step, dz / d * step end
    self.vx, self.vz = self.vx + dx, self.vz + dz

    if self.since_jump <= p.buffer and self.since_ground <= p.coyote and not self.jumping and not self.turning then
        vy = self.carried and p.carry_jump or p.jump
        self.jumping, self.since_jump = true, 1
        Game.sound_here("jump", 0.7, Game.random(0.95, 1.08))
        self.body:play("jump", { loop = false, fade = 0.05, restart = true })
        self.pose = 0.3
        Effects.cloud(self.x, self.y + 0.1, self.z, 3, 0.35, 0.8)
    elseif self.jumping and vy > 2.5 and not Controls.down("jump") then
        vy = vy - 34 * dt -- a short press is a low jump
    end

    self.entity:set_velocity(self.vx + self.push_x, vy, self.vz + self.push_z)
    local fade = self.on_ground and 9 or 3
    self.push_x = self.push_x - self.push_x * math.min(1, fade * dt)
    self.push_z = self.push_z - self.push_z * math.min(1, fade * dt)

    if size > 0.05 then
        local turn = self.breath > p.breath_pause - 0.16 and 0 or 800
        self.yaw = Exact.approach_yaw(self.yaw, Exact.yaw(wx, wz), turn * dt)
    end
    self:move_body(Exact.length(self.vx, self.vz), dt)
end

function Hero:move_body(speed, dt)
    self.body:set_rotation(0, self.yaw, 0)
    -- 1 is walking, 2 is running.
    local pace = speed < 2.6 and speed / 2.6 or 1 + (speed - 2.6) / 2.4
    self.pace = maze.math.approach(self.pace, math.min(pace, 2), 9 * dt)
    if self.pose <= 0 then
        if self.on_ground or self.since_ground < 0.12 then
            self.body:play("idle", { blend_with = { "walk", "run" }, fade = 0.12 })
            self.body:set_blend(self.pace)
        else
            self.body:play("fall", { fade = 0.2 })
        end
    end
    -- Blinks when it was hurt; the fire flickers and gets smaller with each lost ember.
    local visible = self.hurt_time <= 0 or math.floor(self.hurt_time * 12) % 2 == 0
    if visible ~= self.visible then
        self.visible = visible
        self.body:set("MeshRenderer", { visible = visible })
    end
    self.flicker = (self.flicker or 0) + dt
    local flame = 1 + 0.12 * math.sin(self.flicker * 9) + 0.08 * math.sin(self.flicker * 23)
    self.glow:set("PointLight", { intensity = self.embers == 0 and 0.15 or (0.8 + 0.75 * self.embers) * flame + (self.breath > 0.2 and 5 or 0) })
end

function Hero:land(speed)
    Game.sound_here("land", math.min(1, speed / 16), Game.random(0.9, 1.05))
    Effects.cloud(self.x, self.y + 0.1, self.z, 5, 0.45, 1.6)
    Game.camera:shake(math.min(0.12, speed * 0.008))
end

function Hero:step()
    if not self.on_ground or self.pace < 0.2 then return end
    local hit = maze.physics.raycast(self.x, self.y + 0.3, self.z, self.x, self.y - 0.4, self.z, { ignore = self.entity })
    local volume = 0.32 + 0.24 * self.pace
    if hit and hit.entity:has_tag("wood") then
        Game.sound_here("wood_step", volume * 1.2, Game.random(0.9, 1.1))
    else
        self.foot = (self.foot or 0) % 4 + 1
        Game.sound_here("step_" .. self.foot, volume, Game.random(0.92, 1.08))
        if self.pace > 1.5 then
            Effects.steam(self.x, self.y + 0.08, self.z, 2, 0.24, 0, 1, 0, 0.7, 0.45, 60)
        end
    end
end

-- --- Falling ---------------------------------------------------------------------

function Hero:remember_safe_place(dt)
    self.safe = self.safe + dt
    if not self.on_ground or self.safe < 0.35 then return end
    self.safe = 0
    -- Nobody gets lost in the mountains.
    local off = Game.off_the_way(self.x, self.y, self.z)
    self.lost = off > 2.2 and (self.lost or 0) + 1 or 0
    if self.lost >= 4 then
        self.lost = 0
        Game.world:rescue(true)
        Game.hud:say("The snow is too deep there. Back to the path.", 2.5)
    end
    if off > 0.4 then return end
    if self.push_x * self.push_x + self.push_z * self.push_z > 0.2 then return end
    for _, o in ipairs({ { 0.75, 0 }, { -0.75, 0 }, { 0, 0.75 }, { 0, -0.75 } }) do
        local x, z = self.x + o[1], self.z + o[2]
        local hit = maze.physics.raycast(x, self.y + 0.6, z, x, self.y - 0.5, z, { ignore = self.entity })
        if not hit or hit.entity:has_tag("moving") or hit.entity:has_tag("carry") then return end
    end
    self.safe_x, self.safe_y, self.safe_z = self.x, self.y, self.z
end

function Hero:check_fall()
    local water = self.y < -1.75 and self.z < -24 and self.z > -44
    if water then
        Game.sound_here("splash", 0.9)
        Game.sound_here("steam", 0.8)
        Effects.cloud(self.x, -1.4, self.z, 14, 1.1, 2.2)
    end
    if water or self.y < self.safe_y - 5.5 then
        Game.world:rescue()
    elseif self.since_ground > 4 then
        Game.world:rescue(true) -- stuck on a steep slope
    end
end

-- --- Embers ----------------------------------------------------------------------

function Hero:lose_ember()
    self.embers = self.embers - 1
    self.hurt_time = 1.6
    Game.hud:show_embers(self.embers, true)
    if self.embers <= 0 then
        Game.world:go_cold()
        return false
    end
    return true
end

function Hero:hurt(from_x, from_z, force)
    if self.hurt_time > 0 or not Game.running() then return false end
    local dx, dz = self.x - from_x, self.z - from_z
    local d = math.max(0.01, Exact.length(dx, dz))
    self.push_x, self.push_z = dx / d * force, dz / d * force
    self.vx, self.vz, self.turning = 0, 0, nil
    self.entity:set_velocity(self.push_x, 4.2, self.push_z)
    self.jumping = true
    Game.sound_here("hurt", 0.9)
    Effects.sparks(self.x, self.y + 0.7, self.z, 12, 3)
    Game.camera:shake(0.3)
    if self.carried then self:drop(true) end
    if self:lose_ember() then
        self:animate("hurt", 0.5)
        Game.world:pause_moment(0.07)
    end
    return true
end

function Hero:warm_up(count)
    local before = self.embers
    self.embers = math.min(Game.embers, self.embers + count)
    Game.hud:show_embers(self.embers, false)
    return self.embers > before
end

-- --- Using things ------------------------------------------------------------------

-- The nearest thing in front that says what can be done with it.
function Hero:choose_target()
    if self.turning then return end
    local fx, fz = Exact.forward(self.yaw)
    local best, best_score, best_text, best_action
    local function look_at(entity, reach)
        local x, y, z = entity:position()
        local dx, dz = x - self.x, z - self.z
        local d = Exact.length(dx, dz)
        if d > reach or math.abs(y - self.y) > 1.6 then return end
        local score = d - (d > 0.01 and (dx * fx + dz * fz) / d or 0) * 0.8
        if best and score >= best_score then return end
        local text, action = entity:call("prompt", self)
        if text then best, best_score, best_text, best_action = entity, score, text, action end
    end
    for _, entity in ipairs(Game.world.usable) do
        if entity:valid() then look_at(entity, entity:has_tag("furnace") and 4.6 or entity:has_tag("sign") and 2.4 or 2.1) end
    end
    if not self.carried then
        for _, entity in ipairs(Game.world.carryable) do
            if entity:valid() then look_at(entity, self.properties.reach) end
        end
    elseif not best then
        best_text, best_action = "Put down", "use"
    end
    if not best_text then
        -- Cold things in front of him show the key for the warm breath.
        for _, entity in ipairs(Game.world.warmable) do
            if entity:valid() and entity:call("is_cold", self) then
                local x, y, z = entity:position()
                local dx, dz = x - self.x, z - self.z
                if dx * dx + dz * dz < 7 and dx * fx + dz * fz > 0 and math.abs(y - self.y) < 1.6 then
                    best_text, best_action = entity:has_tag("lantern") and "Light the lantern" or "Warm it up", "breath"
                    break
                end
            end
        end
    end
    self.target = best
    Game.hud:prompt(best_text, best_action or "use")
end

function Hero:use()
    if self.pose > 0.2 and not self.turning then return end
    if self.target and self.target:valid() then
        if self.target:call("use", self) then return end
    end
    if self.carried then self:drop(false) end
end

function Hero:pick_up(entity)
    self.carried = entity
    entity:set_parent(self.body, false)
    entity:set_position(0, 0.42, -0.72)
    entity:set_rotation(0, 90, 0)
    self.body:play_overlay("carry", { loop = true, fade = 0.12 })
    Game.sound_here("pick_up", 0.8)
end

function Hero:let_go()
    self.carried = nil
    self.body:stop_overlay()
end

function Hero:drop(thrown)
    local entity = self.carried
    local fx, fz = Exact.forward(self.yaw)
    local ignore = { ignore = self.entity, layers = { "default", "prop", "machine", "thin" } }
    -- In front, on something in front, or, when it was thrown out of the hands, just here.
    for _, try in ipairs({ { 1.08, 0.1 }, { 1.08, 0.55 }, { 1.08, 1.05 } }) do
        local x, y, z = self.x + fx * try[1], self.y + try[2], self.z + fz * try[1]
        local wall = maze.physics.raycast(self.x, self.y + 0.7, self.z, x, self.y + 0.7, z, { ignore = self.entity, layers = { "default" } })
        if not wall and #maze.physics.overlap_box(x, y + 0.47, z, 0.9, 0.8, 0.9, ignore) == 0 then
            self:let_go()
            entity:call("put_down", x, y, z, self.yaw)
            Game.sound_here("put_down", 0.7)
            return true
        end
    end
    if thrown then
        self:let_go()
        entity:call("put_down", self.x, self.y + 1.3, self.z, self.yaw)
        return true
    end
    Game.hud:say("No room here.", 1.2)
    return false
end

-- Holding the key turns a wheel.
function Hero:start_turning(wheel)
    self.turning = wheel
    local x, _, z = wheel:position()
    self.yaw = Exact.yaw(x - self.x, z - self.z)
    self.body:play("turn", { fade = 0.12 })
end

function Hero:turn_wheel(dt)
    local done = self.turning:call("turn", dt)
    self.pose = 0.1
    if done or not Controls.down("use") then
        self.turning = nil
        self.pose = 0
    end
end

-- --- The warm breath -----------------------------------------------------------------

function Hero:breathe()
    if self.breath > 0 or self.turning then return end
    local p = self.properties
    -- Helps to aim: turns to the nearest cold thing that is more or less in front.
    local best, best_distance
    for _, entity in ipairs(Game.world.warmable) do
        if entity:valid() and entity:call("is_cold", self) then
            local x, y, z = entity:position()
            local dx, dz = x - self.x, z - self.z
            local d = Exact.length(dx, dz)
            local turn = math.abs(Exact.difference(self.yaw, Exact.yaw(dx, dz)))
            local reach = p.breath_length + (entity:has_tag("furnace") and 1.6 or 0.6)
            if d < reach and math.abs(y - self.y) < 2 and (turn < 100 or d < 1.4) and (not best or d + turn * 0.01 < best_distance) then
                best, best_distance = entity, d + turn * 0.01
                self.aim = Exact.yaw(dx, dz)
            end
        end
    end
    if best then self.yaw = self.aim end
    self.breath = p.breath_pause
    if not self.carried then self.body:play_overlay("breath", { fade = 0.05, restart = true }) end
    Game.sound_here("breath", 0.8, Game.random(0.93, 1.07))
    local fx, fz = Exact.forward(self.yaw)
    local bx, by, bz = self.x + fx * 0.5, self.y + 0.55, self.z + fz * 0.5
    Effects.steam(bx, by, bz, 24, 0.5, fx, 0.05, fz, 11, 0.65, 13)
    Effects.sparks(bx, by, bz, 9, 6, fx, 0.12, fz, 14)
    for _, entity in ipairs(Game.world.warmable) do
        if entity:valid() then
            local x, y, z = entity:position()
            local dx, dz = x - self.x, z - self.z
            local d = Exact.length(dx, dz)
            local reach = p.breath_length + (entity:has_tag("furnace") and 1.4 or 0)
            if d < reach and math.abs(y - self.y) < 2 and (d < 0.9 or math.abs(Exact.difference(self.yaw, Exact.yaw(dx, dz))) < 48) then
                entity:call("warm", self)
            end
        end
    end
end

return Hero

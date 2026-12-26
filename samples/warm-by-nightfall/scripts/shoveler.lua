-- A small snow plough. When it is cold, it is in a bad mood and runs at Fenn. Three warm breaths, and it purrs.
local Exact = require("scripts/exact")
local Game = require("scripts/game")
local Effects = require("scripts/effects")
local lit_materials = require("scripts/lit")

local Shoveler = {
    properties = { points = {}, sight = 7.5, walk = 1.5, charge = 7.2, needs = 3 },
}

function Shoveler:on_start()
    self.x, self.y, self.z = self.entity:position()
    self.home = { self.x, self.y, self.z }
    self.body, self.lamp, self.sound = self.entity:find("body"), self.entity:find("lamp"), self.entity:find("sound")
    self.yaw, self.warmth, self.point, self.time = 0, 0, 1, 0
    self.state = "patrol"
    maze.events.on("again", function() self:calm_down() end, self.entity)
end

function Shoveler:change(state, animation)
    self.state, self.time = state, 0
    self.body:play(animation, { fade = 0.1 })
end

function Shoveler:calm_down()
    if self.state == "happy" then return end
    self.entity:teleport(self.home[1], self.home[2], self.home[3])
    self.x, self.y, self.z = self.home[1], self.home[2], self.home[3]
    self:light(false)
    self:change("patrol", "drive")
end

function Shoveler:light(alert)
    if alert == self.alert then return end
    self.alert = alert
    self.body:set("MeshRenderer", { materials = alert and lit_materials.shoveler_alert or {} })
    self.lamp:set("PointLight", { color = alert and { 255, 80, 60 } or { 150, 200, 255 }, intensity = alert and 4 or 1.6 })
end

function Shoveler:is_cold() return self.state ~= "happy" end

function Shoveler:warm(hero)
    if self.state == "happy" then return end
    self.warmth = self.warmth + 1
    Effects.cloud(self.x, self.y + 0.9, self.z, 4, 0.6, 1)
    Game.sound("steam", self.x, self.y + 1, self.z, 0.5, 1.2)
    if self.warmth >= self.properties.needs then
        self:change("happy", "happy")
        self.alert = nil
        self.body:set("MeshRenderer", { materials = lit_materials.shoveler_warm })
        self.lamp:set("PointLight", { color = { 255, 180, 90 }, intensity = 4 })
        self.sound:set("AudioSource", { volume = 0.25 })
        Game.sound("purr", self.x, self.y + 1, self.z, 1)
        Effects.sparks(self.x, self.y + 1, self.z, 14, 2.5)
        maze.log.info("a shoveler purrs")
        Game.hud:say("Prrrrrr. It is warm now, and clears the snow for you.", 2.5)
        return
    end
    -- A breath stops it and pushes it back.
    local dx, dz = self.x - hero.x, self.z - hero.z
    local d = math.max(0.01, Exact.length(dx, dz))
    self.back_x, self.back_z = dx / d * 3.4, dz / d * 3.4
    self:light(false)
    self:change("tired", "tired")
    self.rest = 1.1
end

-- At the end of the story all of them are warm.
function Shoveler:wake_happy()
    if self.state == "happy" then return end
    self:change("happy", "happy")
    self.body:set("MeshRenderer", { materials = lit_materials.shoveler_warm })
    self.lamp:set("PointLight", { color = { 255, 180, 90 }, intensity = 4 })
end

-- Drives towards a yaw or a place. Returns the distance.
function Shoveler:drive_to(x, z, speed, turn, dt)
    local dx, dz = x - self.x, z - self.z
    self.yaw = Exact.approach_yaw(self.yaw, Exact.yaw(dx, dz), turn * dt)
    local fx, fz = Exact.forward(self.yaw)
    self:move(fx * speed, fz * speed)
    return Exact.length(dx, dz)
end

function Shoveler:move(vx, vz)
    local _, vy = self.entity:velocity()
    self.entity:set_velocity(vx, vy, vz)
end

function Shoveler:sees(hero)
    if hero.hurt_time > 0 then return false end
    local dx, dz = hero.x - self.x, hero.z - self.z
    local d = Exact.length(dx, dz)
    if d > self.properties.sight or math.abs(hero.y - self.y) > 1.2 then return false end
    if d > 3 and math.abs(Exact.difference(self.yaw, Exact.yaw(dx, dz))) > 75 then return false end
    local hit = maze.physics.raycast(self.x, self.y + 0.7, self.z, hero.x, hero.y + 0.7, hero.z, { ignore = self.entity })
    return hit == nil or hit.entity == hero.entity
end

function Shoveler:on_update(dt)
    local hero, p = Game.hero, self.properties
    self.x, self.y, self.z = self.entity:position()
    if not Game.running() then
        self:move(0, 0)
        return
    end
    self.time = self.time + dt
    local state = self.state

    if state == "patrol" or state == "happy" then
        local goal = p.points[self.point]
        if not goal then
            self:move(0, 0)
        elseif self:drive_to(goal[1], goal[2], p.walk, 130, dt) < 0.9 or self.time > 9 then
            self.point, self.time = self.point % #p.points + 1, 0
        end
        self.wait = (self.wait or 0) - dt
        if state == "happy" and self.wait <= 0 then
            self.wait = 0.5
            Effects.add("puff", self.x, self.y + 1.3, self.z, 0, 1, 0, 0.35, 1.0, 0.5)
        end
        if state == "patrol" and self:sees(hero) then
            self:light(true)
            self:change("ready", "ready")
            Game.sound("alert", self.x, self.y + 1, self.z, 1)
        end
    elseif state == "ready" then
        self:move(0, 0)
        self.yaw = Exact.approach_yaw(self.yaw, Exact.yaw(hero.x - self.x, hero.z - self.z), 260 * dt)
        if self.time > 0.75 then
            self:change("charge", "charge")
            Game.sound("machine", self.x, self.y + 1, self.z, 1, 1.8)
        end
    elseif state == "charge" then
        -- Bends its way only a little, so a step aside is enough.
        self.yaw = Exact.approach_yaw(self.yaw, Exact.yaw(hero.x - self.x, hero.z - self.z), 28 * dt)
        local fx, fz = Exact.forward(self.yaw)
        local vx, _, vz = self.entity:velocity()
        local blocked = self.time > 0.2 and Exact.length(vx, vz) < 2
        self:move(fx * p.charge, fz * p.charge)
        self.wait = (self.wait or 0) - dt
        if self.wait <= 0 then
            self.wait = 0.05
            Effects.add("puff", self.x + fx * 0.7, self.y + 0.2, self.z + fz * 0.7, -fz * Game.random(-2.5, 2.5), 1.6, fx * Game.random(-2.5, 2.5), 0.5, 0.5, -2)
        end
        if blocked then
            Game.sound("bump", self.x, self.y + 0.5, self.z)
            Effects.cloud(self.x + fx, self.y + 0.4, self.z + fz, 5, 0.6, 1.6)
        end
        if blocked or self.time > 1.25 then
            self:light(false)
            self:change("tired", "tired")
            self.rest, self.back_x, self.back_z = 1.7, 0, 0
        end
    elseif state == "tired" then
        self.back_x, self.back_z = self.back_x * (1 - 5 * dt), self.back_z * (1 - 5 * dt)
        self:move(self.back_x, self.back_z)
        if self.time > self.rest then self:change("patrol", "drive") end
    end
    self.body:set_rotation(0, self.yaw, 0)

    if state == "charge" then
        local dx, dz = hero.x - self.x, hero.z - self.z
        if dx * dx + dz * dz < 1.5 and math.abs(hero.y - self.y) < 0.9 and hero:hurt(self.x, self.z, 7.5) then
            Game.sound("bump", self.x, self.y + 0.5, self.z)
            self:light(false)
            self:change("tired", "tired")
            self.rest, self.back_x, self.back_z = 2.0, 0, 0
        end
    end
end

return Shoveler

local Hud = require("scripts/hud")
local Stage = { runs_when_paused = true }

local function placed(tag)
    local objects = {}
    for _, entity in ipairs(maze.find_all(tag)) do
        local x, y, z = entity:position()
        table.insert(objects, { entity = entity, x = x, y = y, z = z })
    end
    return objects
end

function Stage:on_start()
    self.pilot = maze.find("pilot")
    self.camera = maze.find("camera")
    self.coins, self.bugs, self.balloons = placed("coin"), placed("bug"), placed("balloon")
    self.sails, self.flag, self.bell = maze.find("sails"), maze.find("flag"), maze.find("bell")
    self.post = maze.find("post")
    self.scenery = maze.find_all("canopy")
    table.insert(self.scenery, maze.find("mill"))
    table.insert(self.scenery, self.sails)
    self.opacity = {}
    self.drift = maze.find("drift")
    self.drift_x = self.drift:position()
    self.spawn = { self.pilot:position() }
    self.lives, self.score, self.total = 3, 0, #self.coins
    self.clock, self.view, self.immune = 0, 0, 0
    self.hud = Hud.new(self)
    maze.audio.set_master_volume(maze.state.quiet and 0 or 1)
    maze.audio.play("sounds/birds", { volume = .16, loop = true })
    maze.events.on("window:focus_lost", function()
        if not self.hud.menu then self.hud:open("pause") end
    end)
end

function Stage:burst(target, height, count, color)
    local x, y, z = target:position()
    local particles = maze.create({ components = {
        Transform = { position = { x, y + height, z } },
        ParticleEmitter3D = {
            texture = "images/spark", burst = count, rate = 0, spread = 124,
            speed = 3.8, speed_random = .53, gravity = 5, lifetime = .47, size_start = .23,
            size_end = .02, color_start = color, color_end = { 255, 255, 255, 0 }, intensity = 1.6
        }
    } })
    maze.timer.after(.55, function() particles:destroy() end, particles)
end

function Stage:on_update(dt)
    if self.hud:input() or maze.scene.paused() then return end
    self.clock = self.clock + dt
    self.immune = math.max(0, self.immune - dt)
    if maze.input.axis("move_x") ~= 0 or maze.input.axis("move_z") ~= 0 or maze.input.pressed("jump") then
        self.moving = true
    end
    if self.moving then self.view = math.min(1, self.view + dt*1.6) end
    self.hud:guide(self.view)
    local t = self.clock
    self.sails:set_rotation(0, 0, 31 - t*33)
    self.flag:set_rotation(0, math.sin(t*3)*11, 0)
    for i, airship in ipairs(self.balloons) do
        airship.entity:set_position(airship.x + .94*math.sin(t*.47+i), airship.y + .48*math.sin(t+i), airship.z)
    end
    -- Give the island a velocity so its rider travels along with it.
    local next_x = self.drift_x + 1.35*math.sin(t*1.27)
    self.drift:set_velocity((next_x - self.drift:position()) / dt, 0, 0)
    if self.ringing then
        self.ringing = self.ringing + dt
        self.bell:set_rotation(0, 0, math.sin(self.ringing*10)*33)
        if self.ringing >= 1.24 then self.hud:open("won") end
    end
end

function Stage:collect(x, y, z)
    for i = #self.coins, 1, -1 do
        local coin = self.coins[i]
        local t = self.clock + coin.z
        coin.entity:set_rotation(0, t*101, 0)
        coin.entity:set_position(coin.x, coin.y + .085*math.sin(t*3), coin.z)
        -- Collect across the pilot's height, with a little room above the arc of the coin trail.
        if (x-coin.x)^2 + (z-coin.z)^2 < 1.04 and y < coin.y+1.05 and y > coin.y-1.96 then
            self:burst(coin.entity, 0, 13, { 255, 204, 40 })
            coin.entity:destroy()
            table.remove(self.coins, i)
            self.score = self.score + 1
            self.hud:score()
            maze.audio.play("sounds/coin", { volume = .29, pitch = 1 + .045*(self.score%4) })
        end
    end
end

function Stage:hurt()
    self.lives = self.lives - 1
    maze.audio.play("sounds/fall", { volume = .45 })
    self.hud:score()
    if self.lives == 0 then
        maze.log.info("out of hearts")
        self.hud:open("lost")
        return
    end
    self.pilot:call("reset", table.unpack(self.spawn))
    self.immune = 1.2
    self:follow(0, true)
    self:burst(self.pilot, .7, 23, { 255, 176, 107 })
    maze.log.info(self.checkpoint and "back at the flag" or "back at the orchard")
end

function Stage:beetles(x, y, z)
    local _, vy = self.pilot:velocity()
    for i = #self.bugs, 1, -1 do
        local bug = self.bugs[i]
        local phase = self.clock*1.85 + bug.z
        local bx = bug.x + math.sin(phase)*1.44
        bug.entity:set_position(bx, bug.y + .054*math.abs(math.sin(phase*5)), bug.z)
        bug.entity:set_rotation(0, math.cos(phase)*61, 0)
        local dy = y - bug.y
        if (x-bx)^2 + (z-bug.z)^2 < .72 and dy < .91 and dy > -.24 and self.immune == 0 then
            if dy > .35 and vy < 0 then
                self:burst(bug.entity, .5, 25, { 235, 138, 255 })
                bug.entity:destroy()
                table.remove(self.bugs, i)
                self.pilot:call("bounce")
                maze.audio.play("sounds/hop", { pitch = .69, volume = .51 })
                maze.log.info("beetle bounce")
            else
                self:hurt()
                return true
            end
        end
    end
end

function Stage:follow(dt, snap)
    local x, y, z = self.pilot:position()
    local floor = self.pilot:script().floor
    local h = floor + math.max(0, y-floor)*.43
    local v = self.view
    local cx, cy = self.camera:position()
    local height = h + 3.29 + 2.13*v
    if snap then
        self.camera:teleport(x, height, z + 6.1 + .71*v)
    else
        self.camera:set_position(maze.math.damp(cx, x, 12, dt), maze.math.damp(cy, height, 9, dt), z + 6.1 + .71*v)
    end
    self.camera:set_rotation(-11.5 - v*12.1, 0, 0)

    -- Fade the trees and mill as they pass between the pilot and camera.
    for _, object in ipairs(self.scenery) do
        local ox, _, oz = object:world_position()
        local behind = maze.math.clamp((oz-z)*1.5, 0, 1)
        local across = maze.math.clamp(2.42 - math.abs(ox-x), 0, 1)
        local depth = maze.math.clamp(9 - (oz-z), 0, 1)
        local alpha = 255 - math.floor(216 * behind * across * depth)
        if alpha ~= (self.opacity[object] or 255) then
            object:set("MeshRenderer", { color = { 255, 255, 255, alpha } })
            self.opacity[object] = alpha
        end
    end
end

function Stage:on_late_update(dt)
    if maze.scene.paused() or self.ringing then return end
    local x, y, z = self.pilot:position()
    self:follow(dt)
    if y < self.pilot:script().floor - 4.65 then
        self:hurt()
        return
    end
    self:collect(x, y, z)
    if self:beetles(x, y, z) then return end
    if not self.checkpoint and self.pilot:on_ground() then
        local px, py, pz = self.post:position()
        if math.abs(z-pz) < 5 and math.abs(x-px) < 5 then
            self.checkpoint = true
            self.spawn = { px, py+.05, pz }
            local fx, _, fz = self.flag:position()
            self.flag:set_position(fx, py+2.55, fz)
            self:burst(self.flag, 0, 38, { 255, 196, 48 })
            self.hud:notice("Checkpoint!")
            maze.audio.play("sounds/bell", { volume = .47, pitch = 1.74 })
            maze.log.info("checkpoint raised")
        end
    end
    local bx, by, bz = self.bell:position()
    if (x-bx)^2 + (z-bz)^2 < 2.2 and y > by-4 then
        self.ringing = 0
        self.pilot:script().finished = true
        self.pilot:set_velocity(0, 0, 0)
        self:burst(self.bell, -1.7, 95, { 255, 209, 54 })
        maze.timer.after(.36, function() self:burst(self.pilot, 1, 54, { 90, 245, 220 }) end)
        maze.timer.after(.74, function() self:burst(self.bell, -1.7, 75, { 255, 147, 90 }) end)
        maze.audio.play("sounds/bell", { volume = .8 })
        maze.log.info("bell rung with", self.score, "coins")
    end
end

return Stage

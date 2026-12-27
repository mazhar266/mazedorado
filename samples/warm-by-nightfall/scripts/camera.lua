-- Follows Fenn, does not go through walls, and shows places when the world asks for it.
local Exact = require("scripts/exact")
local Controls = require("scripts/controls")
local Game = require("scripts/game")

local Camera = { properties = { height = 1.25, distance = 5.2 }, runs_when_paused = true }

function Camera:on_start()
    Game.camera = self
    self.yaw, self.pitch = 0, -16
    self.distance = self.properties.distance
    self.quiet, self.shaking, self.time = 0, 0, 0
    self.blend, self.blend_time = 1, 1
    self.now = { 0, 6, 20, 0, 0 } -- x, y, z, yaw, pitch
    self.from = { 0, 6, 20, 0, 0 }
    self.view = { 0, 6, 20, 0, 0 }
    self.shot = nil
    self.rise = 0 -- 0 to 1: how far the camera is above its usual place
end

function Camera:shake(amount)
    if Game.settings.shake then self.shaking = math.max(self.shaking, amount) end
end

-- Goes from what is shown now to the new view in this time.
function Camera:change(seconds)
    for i = 1, 5 do self.from[i] = self.now[i] end
    self.blend, self.blend_time = 0, math.max(0.001, seconds)
end

-- Looks from one place to another; `drift` moves the camera slowly to the side.
function Camera:show(x, y, z, tx, ty, tz, seconds, drift)
    self:change(seconds or 1)
    self.shot = { x, y, z, tx, ty, tz, drift or 0 }
    self.time = 0
end

function Camera:follow(seconds)
    if self.shot then self:change(seconds or 0.8) end
    self.shot = nil
end

function Camera:behind(yaw)
    self.yaw, self.pitch = yaw, -16
end

function Camera:on_update(dt)
    if maze.scene.paused() or Game.mode ~= "play" or self.shot then return end
    local x, y = Controls.look(Game.settings, dt)
    self.yaw = self.yaw - x
    self.pitch = maze.math.clamp(self.pitch + y, -65, 28)
    -- Without mouse or stick the camera turns slowly behind Fenn.
    self.quiet = (x ~= 0 or y ~= 0) and 0 or self.quiet + dt
    local hero = Game.hero
    if self.quiet > 1.6 and Game.running() and Exact.length(hero.vx, hero.vz) > 2 then
        local d = Exact.difference(self.yaw, hero.yaw)
        -- Not when he comes towards the camera.
        if math.abs(d) < 140 then self.yaw = self.yaw + d * math.min(1, 1.1 * dt) end
    end
end

function Camera:on_late_update(dt)
    self.time = self.time + dt
    local view = self.view
    if self.shot then
        local s = self.shot
        local x, y, z = s[1], s[2], s[3]
        local dx, dy, dz = s[4] - x, s[5] - y, s[6] - z
        local side = s[7] * self.time / math.max(0.1, maze.math.length(dx, dz))
        x, z = x - dz * side, z + dx * side
        view[1], view[2], view[3] = x, y, z
        view[4], view[5] = maze.math.yaw_pitch(s[4] - x, dy, s[6] - z)
    else
        self:follow_hero(view, dt)
    end
    if self.blend < 1 then
        self.blend = math.min(1, self.blend + dt / self.blend_time)
        local t = self.blend * self.blend * (3 - 2 * self.blend)
        for i = 1, 3 do self.now[i] = self.from[i] + (view[i] - self.from[i]) * t end
        for i = 4, 5 do self.now[i] = maze.math.lerp_angle(self.from[i], view[i], t) end
    else
        for i = 1, 5 do self.now[i] = view[i] end
    end
    local n, a = self.now, self.shaking
    self:show_hero(n)
    self.shaking = math.max(0, self.shaking - self.shaking * 7 * dt - 0.02 * dt)
    local sx, sy = 0, 0
    if a > 0.002 then sx, sy = Game.random(-a, a), Game.random(-a, a) end
    self.entity:set_position(n[1] + sx * 0.6, n[2] + sy * 0.6, n[3])
    self.entity:set_rotation(n[5] + sy * 2, n[4] + sx * 2, 0)
end

-- Close before the camera Fenn is like glass, so that he never hides the way.
function Camera:show_hero(n)
    local x, y, z = Game.hero.entity:position()
    local d = maze.math.length(n[1] - x, n[2] - y - 0.65, n[3] - z)
    Game.hero.body:script():fade(maze.math.clamp((d - 0.95) / 0.75, 0, 1))
end

function Camera:follow_hero(view, dt)
    local p, hero = self.properties, Game.hero
    local hx, hy, hz = hero.entity:position()
    -- Small steps and jumps move the camera only softly.
    self.hy = self.hy or hy
    if math.abs(self.hy - hy) > 3 then self.hy = hy end
    self.hy = maze.math.damp(self.hy, hy, hero.on_ground and 9 or 4.5, dt)
    local y = self.hy + p.height
    local wanted = p.distance * (1 + math.max(0, -self.pitch - 16) * 0.012)
    local look = { ignore = hero.entity, layers = { "default" } }
    local function free(from_y, pitch)
        local cx, cy, cz = maze.math.orbit(hx, from_y, hz, self.yaw, pitch, wanted)
        local wall = maze.physics.sphere_cast(hx, from_y, hz, cx, cy, cz, 0.28, look)
        if not wall then return wanted, 0.75 end
        -- The land has no back side, so the camera may go into it a little. Houses have beams and windows.
        return wall.distance, wall.entity:name() == "land" and 0.75 or 0.3
    end
    -- With a wall close behind him the camera rises and looks down over his hat.
    local room, least = free(y, self.pitch)
    local tight = maze.math.clamp((2.6 - room) / 1.6, 0, 1)
    self.rise = maze.math.damp(self.rise, tight, tight > self.rise and 14 or 4, dt)
    local pitch = self.pitch
    if self.rise > 0.001 then
        local up = 0.6 * self.rise
        local roof = maze.physics.sphere_cast(hx, y, hz, hx, y + up, hz, 0.28, look)
        y = y + (roof and roof.distance or up)
        pitch = pitch + (math.min(pitch, -30) - pitch) * self.rise
        -- Not over the wall, only up to it.
        local behind = room * Exact.cos(self.pitch) / Exact.cos(pitch)
        room = math.min(free(y, pitch), maze.math.lerp(wanted, behind, self.rise))
    end
    room = math.max(least, room)
    -- Comes closer at once, and goes back slowly.
    self.distance = room < self.distance and room or maze.math.damp(self.distance, room, 3.5, dt)
    view[1], view[2], view[3] = maze.math.orbit(hx, y, hz, self.yaw, pitch, self.distance)
    view[4], view[5] = self.yaw, pitch
end

return Camera

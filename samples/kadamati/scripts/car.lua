-- How the car drives. The feel comes from car.gd of the author's own Godot project: four springs carry the body over the
-- land, the surface decides about grip and drag, and the handbrake lets the back slide. New here: a gearbox, real jumps
-- and a slide that follows from the speed instead of the steering. Only + - * / and square roots, so that every
-- computer gets the same result.
local Exact = require("scripts/exact")
local Track = require("scripts/track")
local Stage = require("scripts/stage")

local Car = {}
Car.__index = Car
local clamp = maze.math.clamp

local half_track, front, rear, radius = 0.80, -1.34, 1.26, 0.35 -- wheels, metres from the middle
Car.wheels = { { -half_track, front }, { half_track, front }, { -half_track, rear }, { half_track, rear } }
Car.radius = radius

-- grip: sideways and brakes. bite: how fast a slide ends. drag: per second. roll: always, m/s2.
local surfaces = {
    gravel = { grip = 1.0, bite = 4.3, drag = 0.030, roll = 0.5, power = 1.0 },
    mud = { grip = 0.80, bite = 3.0, drag = 0.055, roll = 0.9, power = 0.9 },
    grass = { grip = 0.72, bite = 2.9, drag = 0.110, roll = 1.8, power = 0.8 },
}
-- Speed at which the gear ends (m/s) and what it pulls (m/s2).
local gears = { { 11.5, 16.5 }, { 18.5, 13.2 }, { 26.5, 10.6 }, { 35.5, 8.6 }, { 47, 7.0 } }
local gravity = 11.5
local spring, damping, rebound = 66, 5.6, 7.6    -- for each kilogram of the car, all four wheels
local stiff_pitch, stiff_roll = 92, 120
local droop, bump = 0.14, 0.13                   -- how far a wheel hangs down and goes up, metres
local ground_only = { layers = { "ground" } }

function Car.new(x, z, yaw, place)
    local self = setmetatable({ travel = { 0, 0, 0, 0 }, ground = { 0, 0, 0, 0 }, on = { true, true, true, true }, surface = { "gravel", "gravel", "gravel", "gravel" },
        depth = { 0, 0, 0, 0 }, wx = { 0, 0, 0, 0 }, wz = { 0, 0, 0, 0 }, events = {} }, Car)
    self:put(x, z, yaw, place)
    return self
end

-- Stands still at this place. `place` is the point of the road where the search begins.
function Car:put(x, z, yaw, place)
    self.x, self.z, self.yaw = x, z, yaw
    self.vx, self.vz, self.turn, self.steer = 0, 0, 0, 0
    self.speed, self.side, self.gear, self.shift, self.revs, self.spin = 0, 0, 1, 0, 0.12, 0
    self.vy, self.pitch, self.roll, self.pitch_rate, self.roll_rate = 0, 0, 0, 0, 0
    self.air, self.slip, self.hit, self.pull = 0, 0, 0, 0
    self.place, self.s, self.right = Track.follow(place, x, z)
    self.y = Stage.road[self.place][2]
    self:feel(true)
    local g = self.ground
    self.y = (g[1] + g[2] + g[3] + g[4]) / 4
    self.pitch = ((g[1] + g[2]) - (g[3] + g[4])) / 2 / (rear - front)
    self.roll = ((g[2] + g[4]) - (g[1] + g[3])) / 2 / (2 * half_track)
    for i = 1, 4 do self.travel[i], self.on[i] = 0, true end
    self.wheelspin, self.events = 0, {}
end

-- Finds the ground under each wheel.
function Car:feel(first)
    local s, c = Exact.sin(self.yaw), Exact.cos(self.yaw)
    for i = 1, 4 do
        local w = self.wheels[i]
        local x, z = self.x + w[1] * c + w[2] * s, self.z - w[1] * s + w[2] * c
        local hit = maze.physics.raycast(x, self.y + 6, z, x, self.y - 60, z, ground_only)
        local before = self.ground[i]
        if hit then self.ground[i] = hit.y elseif first then self.ground[i] = self.y end
        self["rate" .. i] = first and 0 or clamp((self.ground[i] - before) * 60, -14, 14)
        self.wx[i], self.wz[i] = x, z
        local _, metre, right = Track.follow(self.place, x, z)
        self.surface[i], self.depth[i] = Track.surface(metre, right, self.ground[i])
    end
end

-- input: steer (-1 left to 1 right), throttle, brake (0 to 1), handbrake
function Car:step(dt, input)
    self:feel(false)
    -- What the wheels feel together.
    local grip, bite, drag, roll, power, depth, wheels = 0, 0, 0, 0, 0, 0, 0
    for i = 1, 4 do
        local q = surfaces[self.surface[i]]
        grip, bite, drag, roll, power = grip + q.grip / 4, bite + q.bite / 4, drag + q.drag / 4, roll + q.roll / 4, power + q.power / 4
        depth = depth + self.depth[i] / 4
        if self.on[i] then wheels = wheels + 0.25 end
    end
    self.wet = depth
    if depth > 0 then
        grip, bite = grip * 0.8, bite * 0.75
        drag, roll = drag + math.min(depth, 0.7) * 1.1, roll + math.min(depth, 0.7) * 6
    end

    -- Steering: quick, and with smaller angles at high speed. In the air it does almost nothing.
    local fx, fz = Exact.forward(self.yaw)
    -- Keys are all or nothing, so the wheel turns slower at high speed, and always comes back quickly.
    local quick = self.steer * (input.steer - self.steer) < 0 and 8.5 or 6.8 - 3.2 * clamp(math.abs(self.speed) / 40, 0, 1)
    self.steer = self.steer + clamp(input.steer - self.steer, -dt * quick, dt * quick)
    local v = self.vx * fx + self.vz * fz                       -- forwards
    local u = -self.vx * fz + self.vz * fx                      -- to the right
    local pace = v < 0 and -v or v
    local hand = input.handbrake and wheels > 0
    local most = math.min(pace / 6.2, 2.25)                     -- radians per second
    if pace > 1 then most = math.min(most, 20 * grip / pace) end
    if hand then most = most * 1.42 end
    local want = -self.steer * most * (v < -0.3 and -1 or 1)
    -- A sliding car turns its nose to where it goes.
    if pace > 4 and v > 0 then want = want - clamp(u / pace, -0.8, 0.8) * (hand and 0.35 or 0.7) end
    self.turn = self.turn + (want - self.turn) * math.min(1, dt * (0.6 + 7.4 * wheels))
    self.yaw = self.yaw + self.turn * 57.29577951308232 * dt

    -- The speed goes on in the old direction: that is the slide.
    fx, fz = Exact.forward(self.yaw)
    v = self.vx * fx + self.vz * fz
    u = -self.vx * fz + self.vz * fx
    local before = v
    self:pull_engine(dt, input, v)
    local braking = 0
    if input.brake > 0 then
        if v > 0.8 then
            braking = 17 * grip * input.brake
        elseif v > -9 then
            self.pull = -7.5 * input.brake
        end
    end
    if hand then braking = math.max(braking, 5.5 * grip) end
    if input.throttle > 0 and v < -0.8 then braking = 17 * grip * input.throttle end
    v = v + self.pull * power * wheels * dt
    -- Loose ground and the air hold the car back.
    local stop = (roll + braking) * wheels * dt
    v = v - v * drag * wheels * dt
    v = v - v * (v < 0 and -v or v) * 0.00255 * dt
    if v > stop then v = v - stop elseif v < -stop then v = v + stop elseif self.pull == 0 then v = 0 end
    -- Hills pull, and the car slides down where it is steep.
    local g = self.ground
    local ahead = clamp(((g[1] + g[2]) - (g[3] + g[4])) / 2 / (rear - front), -1.6, 1.6)
    local across = clamp(((g[2] + g[4]) - (g[1] + g[3])) / 2 / (2 * half_track), -1.6, 1.6)
    if math.abs(ahead) > 0.03 or pace > 0.5 then v = v - ahead * 11 * wheels * dt end
    if math.abs(across) > 0.12 then u = u - across * 9 * wheels * dt end
    -- The tyres end the slide, but only as fast as they hold.
    local hold = u * math.min(1, bite * (hand and 0.33 or 1) * wheels * dt)
    local limit = 21 * grip * wheels * dt
    u = u - clamp(hold, -limit, limit)
    self.vx, self.vz = fx * v - fz * u, fz * v + fx * u
    self.x, self.z = self.x + self.vx * dt, self.z + self.vz * dt
    self.speed, self.side = v, u
    self.slip = clamp(math.abs(u) / 5 + (hand and pace > 3 and 0.5 or 0) + (self.wheelspin or 0) * 0.5, 0, 1.5) * wheels
    self.braking = braking > 0

    self:collide()
    self:ride(dt, clamp((v - before) / dt, -14, 11) * wheels, clamp(self.turn * v, -16, 16) * wheels, wheels)
    self.place, self.s, self.right = Track.follow(self.place, self.x, self.z)
    self.spin = self.spin + (v + (self.wheelspin or 0) * 9) / radius * 57.29577951308232 * dt
    if self.spin > 36000 or self.spin < -36000 then self.spin = self.spin % 360 end
end

-- Automatic gearbox. `revs` goes from 0 to 1; the sound of the engine follows it.
function Car:pull_engine(dt, input, v)
    self.shift = math.max(0, self.shift - dt)
    local top = gears[self.gear][1]
    local pace = v < 0 and -v or v
    if self.shift == 0 then
        if self.gear < #gears and pace > top * 0.965 and input.throttle > 0 then
            self.gear, self.shift = self.gear + 1, 0.16
            self.events.shift = true
        elseif self.gear > 1 and pace < gears[self.gear - 1][1] * 0.74 then
            self.gear, self.shift = self.gear - 1, 0.08
        end
    end
    top = gears[self.gear][1]
    local revs = clamp(pace / top, 0, 1.04)
    self.pull, self.wheelspin = 0, 0
    if v < -0.5 then revs = clamp(pace / 9, 0, 1) end
    if input.throttle > 0 and v > -0.8 then
        local curve = 0.72 + 0.9 * revs - 0.62 * revs * revs    -- strongest a little below the end of the gear
        self.pull = self.shift > 0 and 0 or gears[self.gear][2] * curve * input.throttle
        if revs > 1 then self.pull = 0 end
        if pace < 9 then self.wheelspin = (1 - pace / 9) * input.throttle end
        revs = math.max(revs, 0.30 + 0.38 * self.wheelspin)
    end
    local lively = self.shift > 0 and 14 or 9
    self.revs = self.revs + (math.max(0.12, revs) - self.revs) * math.min(1, dt * lively)
end

-- The body on its four springs. In the air nothing holds it but its weight.
function Car:ride(dt, along, across, wheels)
    local h, steps = dt / 2, 2
    local lowest = -100
    for k = 1, steps do
        local lift, tip, lean = 0, 0, 0
        local touching = 0
        for i = 1, 4 do
            local w = self.wheels[i]
            local corner = self.y - w[2] * self.pitch + w[1] * self.roll
            local rising = self.vy - w[2] * self.pitch_rate + w[1] * self.roll_rate
            local rate = self["rate" .. i]
            local ground = self.ground[i] - rate * dt * (steps - k) / steps
            local c = ground - corner                           -- pressed in: more than 0
            local closing = clamp(rate - rising, -5, 5)
            if c > -droop then
                self.on[i] = true
                touching = touching + 1
                local push = gravity + spring * c + (closing > 0 and damping or rebound) * closing
                if c > bump then push = push + (c - bump) * 900 end
                push = clamp(push, 0, 130)
                lift = lift + push / 4
                tip = tip - w[2] * (push - gravity) / 4
                lean = lean + w[1] * (push - gravity) / 4
            else
                self.on[i] = false
            end
            self.travel[i] = clamp(c, -droop, bump + 0.04)
        end
        self.vy = self.vy + (lift - gravity) * h
        local share = touching / 4
        -- Brakes press the nose down, bends lean the body to the outside. (turn to the left leans to the right)
        self.pitch_rate = self.pitch_rate + (tip * stiff_pitch / 66 + along * 0.72 * share) * h
        self.roll_rate = self.roll_rate + (lean * stiff_roll / 50 - across * 0.62 * share) * h
        if touching == 0 then
            -- In the air the nose slowly follows the way of the car.
            local pace = math.max(8, math.sqrt(self.vx * self.vx + self.vz * self.vz))
            self.pitch_rate = self.pitch_rate + (clamp(self.vy / pace, -0.35, 0.3) * 0.8 - self.pitch) * 7 * h
            self.pitch_rate, self.roll_rate = self.pitch_rate * (1 - 2.2 * h), self.roll_rate * (1 - 2.2 * h) - self.roll * 2 * h
        else
            self.pitch_rate, self.roll_rate = self.pitch_rate * (1 - 3 * h), self.roll_rate * (1 - 3 * h)
        end
        self.pitch_rate, self.roll_rate = clamp(self.pitch_rate, -4, 4), clamp(self.roll_rate, -4, 4)
        self.y = self.y + self.vy * h
        self.pitch = clamp(self.pitch + self.pitch_rate * h, -0.95, 0.95)
        self.roll = clamp(self.roll + self.roll_rate * h, -0.85, 0.85)
        -- The land has the last word: no corner goes deeper than its stop.
        for _ = 1, 2 do
            for i = 1, 4 do
                local w, rate = self.wheels[i], self["rate" .. i]
                local deep = self.ground[i] - rate * dt * (steps - k) / steps - (self.y - w[2] * self.pitch + w[1] * self.roll) - bump - 0.05
                if deep > 0 then
                    local lever = 1 + w[1] * w[1] + w[2] * w[2]
                    self.y, self.roll, self.pitch = self.y + deep / lever, self.roll + deep * w[1] / lever, self.pitch - deep * w[2] / lever
                    local into = rate - (self.vy - w[2] * self.pitch_rate + w[1] * self.roll_rate)
                    if into > 0 then
                        lowest = math.max(lowest, into)
                        self.vy, self.roll_rate, self.pitch_rate = self.vy + into / lever, self.roll_rate + into * w[1] / lever, self.pitch_rate - into * w[2] / lever
                    end
                end
            end
        end
    end
    local flying = not (self.on[1] or self.on[2] or self.on[3] or self.on[4])
    if flying then
        self.air = self.air + dt
    else
        if self.air > 0.22 then self.events.landed = self.air end
        self.air = 0
    end
    -- Far below or far above the land something went wrong: stand on it again.
    local g = self.ground
    local land = (g[1] + g[2] + g[3] + g[4]) / 4
    if self.y < land - 1.2 or self.y > land + 25 then self.y, self.vy = land, 0 end
end

-- Trees, rocks, posts and walls. The car is two circles; it bounces off a little and loses speed, nothing breaks.
local cells, size = Stage.cells, Stage.cell
function Car:collide()
    self.hit = math.max(0, self.hit - 0.05)
    local fx, fz = Exact.forward(self.yaw)
    for _, along in ipairs({ 1.2, -1.15 }) do
        local list = cells[math.floor((self.x + fx * along) / size) * 1000 + math.floor((self.z + fz * along) / size)]
        for k = 1, list and #list or 0 do
            local o = list[k]
            local cx, cz = self.x + fx * along, self.z + fz * along
            local px, pz = o[1], o[2]
            if o[4] then                                        -- a wall from o[1], o[2] to o[4], o[5]
                local wx, wz = o[4] - px, o[5] - pz
                local t = clamp(((cx - px) * wx + (cz - pz) * wz) / (wx * wx + wz * wz), 0, 1)
                px, pz = px + wx * t, pz + wz * t
            end
            local dx, dz = cx - px, cz - pz
            local near, far = o[3] + 0.86, dx * dx + dz * dz
            if far < near * near and far > 0.000001 then
                far = math.sqrt(far)
                local nx, nz = dx / far, dz / far
                self.x, self.z = self.x + nx * (near - far), self.z + nz * (near - far)
                local into = self.vx * nx + self.vz * nz
                if into < 0 then
                    local soft = o[6] or 1                      -- a bush or a hay bale takes less
                    local tx, tz = self.vx - nx * into, self.vz - nz * into
                    self.vx, self.vz = tx * (1 - 0.14 * soft) - nx * into * 0.32 + nx * into * (1 - soft), tz * (1 - 0.14 * soft) - nz * into * 0.32 + nz * into * (1 - soft)
                    -- A blow beside the middle turns the car.
                    local lever = (fx * nz - fz * nx) * (along > 0 and 1 or -1)
                    self.turn = clamp(self.turn - lever * into * -0.09 * soft, -2.6, 2.6)
                    if into < -1.5 then self.events.hit, self.hit = math.max(self.events.hit or 0, -into), 1 end
                end
            end
        end
    end
end

return Car

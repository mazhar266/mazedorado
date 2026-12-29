local Pilot = {
    properties = { speed = 7.65, jump = 9.55, second_jump = 9.1, grace = .105, buffer = .12 }
}

function Pilot:on_start()
    self.body = self.entity:find("body")
    self.head = self.entity:find("head")
    self.scarf = self.entity:find("scarf")
    self.shadow = maze.find("landing shadow")
    self.sides = {}
    for i, side in ipairs({ "left", "right" }) do
        self.sides[i] = {
            ear = self.entity:find(side .. " ear"),
            paw = self.entity:find(side .. " paw"),
            boot = self.entity:find(side .. " boot")
        }
    end
    self.phase, self.yaw, self.squash = 0, 0, 0
    self:reset(self.entity:position())
end

function Pilot:reset(x, y, z)
    self.entity:teleport(x, y, z)
    self.entity:set_velocity(0, 0, 0)
    self.floor, self.jumps, self.grace, self.buffer = y, 0, self.properties.grace, 0
    self.vx, self.vz, self.spin = 0, 0, 0
end

function Pilot:bounce()
    self.entity:set_velocity(self.vx, 9.7, self.vz)
    self.grace, self.jumps = 0, 1
end

function Pilot:on_update(dt)
    local p, input = self.properties, maze.input
    if self.finished then
        self.vx, self.vz = 0, 0
        self.yaw = maze.math.approach_angle(self.yaw, 0, dt * 500)
        return
    end
    local x, z = input.axis("move_x"), input.axis("move_z")
    local length = math.max(1, math.sqrt(x*x + z*z))
    local _, vy = self.entity:velocity()
    local grounded = self.entity:on_ground()
    if grounded then
        self.grace, self.jumps = p.grace, 0
    else
        self.grace = math.max(0, self.grace - dt)
        -- Walking off a ledge leaves just the air jump once the grace time is up.
        if self.grace == 0 then self.jumps = math.max(1, self.jumps) end
    end
    local step = (grounded and 65 or 42) * dt
    self.vx = maze.math.approach(self.vx, x / length * p.speed, step)
    self.vz = maze.math.approach(self.vz, z / length * p.speed, step)
    if x ~= 0 or z ~= 0 then
        self.yaw = maze.math.approach_angle(self.yaw, math.deg(math.atan(x, z)), 1050 * dt)
    end
    self.buffer = input.pressed("jump") and p.buffer or math.max(0, self.buffer - dt)
    if self.buffer > 0 and self.jumps < 2 then
        local double = self.jumps == 1
        self.jumps, self.buffer, self.grace = self.jumps + 1, 0, 0
        vy = double and p.second_jump or p.jump
        maze.audio.play("sounds/hop", { volume = .36, pitch = double and 1.32 or 1 })
        if double then
            self.spin = 1
            maze.find("stage"):call("burst", self.entity, 0, 16, { 147, 255, 246 })
        end
    end
    self.entity:set_velocity(self.vx, vy, self.vz)
end

function Pilot:on_late_update(dt)
    local x, y, z = self.entity:position()
    local _, vy = self.entity:velocity()
    local grounded = self.entity:on_ground()
    if grounded then
        self.floor = y
        if self.jumps > 0 then
            self.squash, self.jumps, self.spin = 1, 0, 0
            maze.audio.play("sounds/land", { volume = .24 })
        end
    end
    local hit = maze.physics.raycast(x, y+.17, z, x, y-9, z, { ignore = self.entity })
    self.shadow:set("MeshRenderer", { visible = hit ~= nil })
    if hit then
        local size = .88 - math.min(.42, hit.distance*.083)
        self.shadow:teleport(hit.x, hit.y+.041, hit.z)
        self.shadow:set_scale(size, .02, size*.82)
    end

    local t = maze.time.now()
    local pace = math.sqrt(self.vx^2 + self.vz^2) / self.properties.speed
    self.phase = self.phase + dt * pace * 17
    self.squash = math.max(0, self.squash - dt * 6)
    self.spin = math.max(0, self.spin - dt * 2.45)
    local stride = math.sin(self.phase) * pace
    local bob = grounded and .107 * math.abs(stride) or 0
    self.body:set_position(0, bob, 0)
    self.body:set_scale(1 + .11*self.squash, 1 - .16*self.squash, 1 + .11*self.squash)
    self.body:set_rotation(0, self.yaw + 360*(1-self.spin), 0)
    self.head:set_position(0, 1.107 + .019*math.sin(3*t), .024)
    self.head:set_rotation(-3 + .57*vy, 0, 3*math.sin(t*2.4))
    self.scarf:set_rotation(-24 + 25*pace + 10*math.sin(t*9), -43 + 9*math.sin(4*t), 0)
    for i, part in ipairs(self.sides) do
        local s = i == 1 and -1 or 1
        part.ear:set_rotation(-11 - 7*pace - .85*vy + 7*math.sin(5*t+i), 0, -s*(14+3*math.cos(3*t)))
        part.paw:set_rotation(s*stride*48, 0, s*(grounded and 17 or 69))
        part.boot:set_rotation(grounded and -s*stride*54 or 19+s*29, 0, s*4)
    end
end

return Pilot

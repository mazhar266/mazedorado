-- Running and jumping. Three things make the jump feel good:
--   coyote time:   a jump still works shortly after walking off an edge
--   jump buffer:   a jump pressed shortly before landing happens on landing
--   short hops:    letting go of the button early cuts the jump
local Player = {
    properties = {
        speed = 120, acceleration = 900, air_acceleration = 650,
        jump_speed = 310, coyote_time = 0.09, jump_buffer = 0.11, max_fall = 340,
        health = 3,
    },
}

local WIDTH, HEIGHT = 10, 14

function Player:on_start()
    self.health = self.properties.health
    self.run = 0            -- own speed, without the platform below
    self.coyote = 0
    self.buffer = 0
    self.stun = 0
    self.safe_time = 0
    self.checkpoint_x, self.checkpoint_y = self.entity:position()
end

-- Returns the entity below the feet, or nil.
function Player:ground()
    local x, y = self.entity:position()
    local below = maze.physics.overlap_box(x, y + HEIGHT / 2 + 1, WIDTH - 2, 2, { layers = { "ground", "platform" } })
    for _, entity in ipairs(below) do
        if entity:has_tag("platform") then return entity end
    end
    return below[1]
end

function Player:on_update(dt)
    local p = self.properties
    local vx, vy = self.entity:velocity()
    self.stun = self.stun - dt
    self.safe_time = self.safe_time - dt
    self.entity:set("Sprite", { visible = self.safe_time <= 0 or math.floor(self.safe_time * 15) % 2 == 0 })

    local ground = self.jumping and vy < 0 and nil or self:ground()
    local carry_x = 0
    if ground then
        self.jumping = false
        self.coyote = p.coyote_time
        if ground:has("RigidBody") then carry_x = ground:velocity() end
        if self.falling and self.falling > 150 then maze.audio.play("sounds/land", { volume = 0.3 }) end
        self.falling = nil
    else
        self.coyote = self.coyote - dt
        self.falling = vy
    end

    -- Walls stop the run.
    if math.abs(vx - (self.carry or 0)) < 1 and math.abs(self.run) > 40 then self.run = 0 end
    self.carry = carry_x

    local wanted = self.stun > 0 and self.run or maze.input.axis("move_x") * p.speed
    local step = (ground and p.acceleration or p.air_acceleration) * dt
    self.run = self.run + maze.math.clamp(wanted - self.run, -step, step)

    self.buffer = maze.input.pressed("jump") and p.jump_buffer or self.buffer - dt
    if self.buffer > 0 and self.coyote > 0 and self.stun <= 0 then
        vy = -p.jump_speed
        self.buffer, self.coyote, self.jumping, ground = 0, 0, true, nil
        maze.audio.play("sounds/jump", { volume = 0.4 })
    end
    if self.jumping and vy < -90 and not maze.input.down("jump") then vy = -90 end
    self.entity:set_velocity(self.run + carry_x, math.min(vy, p.max_fall))
    self.entity:set("RigidBody", { gravity_scale = vy > 0 and 1.4 or 1 })

    self:animate(ground, vy)
    self:touch_enemies(vy)

    local x, y = self.entity:position()
    local _, map_height = maze.tilemap.size(maze.find("map"))
    if y > map_height + 24 then self:die() end
end

function Player:animate(ground, vy)
    if math.abs(self.run) > 5 then self.entity:set("Sprite", { flip_x = self.run < 0 }) end
    if self.stun > 0 then self.entity:play("hurt")
    elseif not ground then self.entity:play(vy < 0 and "jump" or "fall")
    elseif math.abs(self.run) > 10 then self.entity:play("run")
    else self.entity:play("idle") end
end

-- Falling on an enemy squashes it, any other touch hurts.
function Player:touch_enemies(vy)
    local x, y = self.entity:position()
    for _, enemy in ipairs(maze.physics.overlap_box(x, y, WIDTH + 2, HEIGHT + 4, { layers = { "enemy" } })) do
        local ex, ey = enemy:position()
        if vy > 0 and y < ey - 4 then
            enemy:call("squash")
            local bounce = maze.input.down("jump") and 300 or 200
            self.jumping = false
            self.entity:set_velocity(self.run, -bounce)
        else
            self:hurt(x < ex and -1 or 1)
        end
        return
    end
end

function Player:hurt(direction)
    if self.safe_time > 0 then return end
    self.health = self.health - 1
    maze.events.emit("health_changed", self.health)
    maze.audio.play("sounds/hurt")
    if self.health <= 0 then
        self:die()
        return
    end
    self.stun, self.safe_time = 0.3, 1.5
    self.run = direction * 110
    self.entity:set_velocity(self.run, -160)
end

function Player:die()
    maze.log.info("player died")
    maze.state.run.deaths = maze.state.run.deaths + 1
    maze.audio.play("sounds/die")
    self.health = self.properties.health
    self.run, self.stun, self.safe_time, self.falling = 0, 0, 1, nil
    self.entity:set_velocity(0, 0)
    self.entity:teleport(self.checkpoint_x, self.checkpoint_y)
    maze.events.emit("health_changed", self.health)
end

function Player:set_checkpoint(x, y)
    self.checkpoint_x, self.checkpoint_y = x, y
end

return Player

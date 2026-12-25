-- Moves with WASD or the left stick. Aims with the mouse, the arrow keys or the right stick.
local effects = require("scripts/effects")

local Player = {
    properties = { speed = 135, health = 5, fire_interval = 0.16, bullet_speed = 420 },
}

function Player:on_start()
    self.health = self.properties.health
    self.reload = 0
    self.safe_time = 0
    self.power_time = 0
    self.mouse_x, self.mouse_y = maze.input.mouse_screen()
    self.use_mouse = true
    maze.events.emit("health_changed", self.health)
end

function Player:update_aim()
    local ax, ay = maze.input.axis("aim_x"), maze.input.axis("aim_y")
    local sx, sy = maze.input.mouse_screen()
    if maze.math.length(ax, ay) > 0.3 then
        self.use_mouse = false
        self.entity:set_rotation(maze.math.angle(ax, ay))
        return true     -- aiming with stick or keys also shoots
    end
    if sx ~= self.mouse_x or sy ~= self.mouse_y then
        self.use_mouse = true
        self.mouse_x, self.mouse_y = sx, sy
    end
    if self.use_mouse then
        local x, y = self.entity:position()
        local mx, my = maze.input.mouse()
        if maze.math.distance(mx, my, x, y) > 4 then self.entity:set_rotation(maze.math.angle(mx - x, my - y)) end
    end
    return false
end

function Player:on_update(dt)
    local speed = self.properties.speed
    local mx, my = maze.input.axis("move_x"), maze.input.axis("move_y")
    if maze.math.length(mx, my) > 1 then mx, my = maze.math.normalize(mx, my) end
    self.entity:set_velocity(mx * speed, my * speed)

    local shooting = self:update_aim() or maze.input.down("fire")
    self.reload = self.reload - dt
    self.power_time = math.max(0, self.power_time - dt)
    if shooting and self.reload <= 0 then self:shoot() end

    if self.safe_time > 0 then
        self.safe_time = self.safe_time - dt
        local visible = self.safe_time <= 0 or math.floor(self.safe_time * 15) % 2 == 0
        self.entity:set("Sprite", { visible = visible })
    end
end

function Player:shoot()
    self.reload = self.properties.fire_interval
    local x, y = self.entity:position()
    local angles = self.power_time > 0 and { -10, 0, 10 } or { 0 }
    for _, angle in ipairs(angles) do
        angle = angle + self.entity:rotation()
        local dx, dy = maze.math.direction(angle)
        maze.spawn("prefabs/bullet", {
            x = x + dx * 14, y = y + dy * 14, rotation = angle,
            velocity_x = dx * self.properties.bullet_speed, velocity_y = dy * self.properties.bullet_speed,
        })
    end
    maze.audio.play("sounds/shoot", { volume = 0.35, pitch = 0.95 + math.random() * 0.1 })
end

function Player:take_damage()
    if self.safe_time > 0 or not self.entity:valid() then return end
    self.health = self.health - 1
    self.safe_time = 1
    local x, y = self.entity:position()
    effects.burst(x, y, { 90, 180, 255 }, 10, 120)
    effects.shake(6)
    maze.audio.play("sounds/hurt")
    maze.events.emit("health_changed", self.health)
    if self.health <= 0 then
        effects.burst(x, y, { 255, 255, 255 }, 40, 220)
        effects.shake(14)
        maze.audio.play("sounds/explosion")
        self.entity:destroy()
        maze.events.emit("player_died")
    end
end

function Player:heal()
    self.health = math.min(self.properties.health, self.health + 1)
    maze.events.emit("health_changed", self.health)
end

function Player:power_up()
    self.power_time = 8
end

return Player

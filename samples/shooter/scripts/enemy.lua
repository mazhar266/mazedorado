-- All enemies. The prefabs differ only in their numbers.
local effects = require("scripts/effects")

local Enemy = {
    properties = {
        health = 2, speed = 70, points = 10, color = { 120, 220, 90 }, weight = 1,
        shoot_interval = 0,     -- seconds; 0: does not shoot
        keep_distance = 0,      -- stays this far from the player
    },
}

function Enemy:on_start()
    self.health = self.properties.health
    self.flash = 0
    self.touching = false
    self.reload = self.properties.shoot_interval
end

function Enemy:on_update(dt)
    if self.flash > 0 then
        self.flash = self.flash - dt
        if self.flash <= 0 then self.entity:set("Sprite", { color = { 255, 255, 255 } }) end
    end
    local player = maze.find("player")
    if not player then
        self.entity:set_velocity(0, 0)
        return
    end

    local p = self.properties
    local x, y = self.entity:position()
    local px, py = player:position()
    local distance = maze.math.distance(x, y, px, py)
    local dx, dy = maze.math.normalize(px - x, py - y)
    self.entity:set_rotation(maze.math.angle(dx, dy))

    local speed = p.speed
    if distance < p.keep_distance - 20 then speed = -speed elseif distance < p.keep_distance then speed = 0 end
    -- Turn towards the wanted velocity a little each step, so hits can push enemies back.
    local vx, vy = self.entity:velocity()
    local blend = math.min(1, 5 * dt)
    self.entity:set_velocity(maze.math.lerp(vx, dx * speed, blend), maze.math.lerp(vy, dy * speed, blend))

    if p.shoot_interval > 0 then
        self.reload = self.reload - dt
        if self.reload <= 0 and distance < 320 then
            self.reload = p.shoot_interval
            maze.spawn("prefabs/spit", { x = x + dx * 12, y = y + dy * 12, velocity_x = dx * 130, velocity_y = dy * 130 })
            maze.audio.play("sounds/spit", { volume = 0.4 })
        end
    end
    if self.touching then player:call("take_damage") end    -- last, because it can destroy the player
end

function Enemy:on_contact_begin(other)
    if other:has_tag("player") then self.touching = true end
end

function Enemy:on_contact_end(other)
    if other:valid() and other:has_tag("player") then self.touching = false end
end

function Enemy:take_damage(amount, from_x, from_y)
    self.health = self.health - amount
    self.flash = 0.08
    self.entity:set("Sprite", { color = { 255, 90, 90 } })
    local vx, vy = self.entity:velocity()
    local push = 0.3 / self.properties.weight
    self.entity:set_velocity(vx + from_x * push, vy + from_y * push)
    if self.health > 0 then
        maze.audio.play("sounds/hit", { volume = 0.4 })
        return
    end
    local x, y = self.entity:position()
    effects.burst(x, y, self.properties.color, 14, 150)
    effects.shake(2 + self.properties.weight)
    maze.audio.play("sounds/explosion", { volume = 0.5, pitch = 1.3 / self.properties.weight ^ 0.5 })
    self.entity:destroy()
    maze.events.emit("enemy_killed", self.properties.points, x, y)
end

return Enemy

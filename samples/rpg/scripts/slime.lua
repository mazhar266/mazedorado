-- Wanders around and jumps at the player when close. `size` makes a big one.
local Slime = { properties = { health = 3, speed = 45, size = 1, sight = 85 } }

function Slime:on_start()
    self.health = self.properties.health
    self.time = math.random()
    self.push_time = 0
    self.entity:set_scale(self.properties.size, self.properties.size)
    self.vx, self.vy = 0, 0
end

function Slime:on_update(dt)
    self.push_time = self.push_time - dt
    if self.push_time > 0 then return end
    self.entity:set("Sprite", { color = { 255, 255, 255 } })
    local player = maze.find("player")

    -- One hop per 0.8 seconds: choose a direction, move for half the time, rest.
    self.time = self.time + dt
    if self.time >= 0.8 then
        self.time = 0
        local x, y = self.entity:position()
        local px, py
        if player then px, py = player:position() end
        if px and maze.math.distance(x, y, px, py) < self.properties.sight then
            self.vx, self.vy = maze.math.normalize(px - x, py - y)
        else
            self.vx, self.vy = maze.math.direction(math.random() * 360)
            self.vx, self.vy = self.vx * 0.4, self.vy * 0.4
        end
    end
    local speed = self.time < 0.45 and self.properties.speed * 1.6 or 0
    self.entity:set_velocity(self.vx * speed, self.vy * speed)
    self.entity:play(speed > 0 and "hop" or "rest")
    -- Last, because it can destroy the player.
    if player and self.touching then player:call("take_damage", self.entity:position()) end
end

function Slime:on_late_update()
    local x, y = self.entity:position()
    self.entity:set("Transform", { position = { x, y, y } })
end

function Slime:on_contact_begin(other)
    if other:has_tag("player") then self.touching = true end
end

function Slime:on_contact_end(other)
    if other:valid() and other:has_tag("player") then self.touching = false end
end

function Slime:take_damage(push_x, push_y)
    self.health = self.health - 1
    if self.health <= 0 then
        maze.audio.play("sounds/squash")
        maze.log.info("slime beaten")
        self.entity:destroy()
        return
    end
    maze.audio.play("sounds/hit")
    self.push_time = 0.2
    self.entity:set("Sprite", { color = { 255, 120, 120 } })
    self.entity:set_velocity(push_x * 160 / self.properties.size, push_y * 160 / self.properties.size)
end

return Slime

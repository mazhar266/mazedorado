-- Health, health bar and gun: shared by the player, vehicles and planes.
local Unit = {}

local BAR_WIDTH = 15

-- red below 40, yellow below 80, then green
local function bar_color(health)
    if health < 40 then return { 255, 0, 0 } end
    if health < 80 then return { 255, 255, 0 } end
    return { 0, 255, 0 }
end

function Unit.start(self)
    self.health = self.properties.health
    if self.health > 0 then
        self.bar = maze.create({ components = {
            Transform = {},
            Shape = { size = { BAR_WIDTH, 3 }, pivot = { 0, 0 }, layer = 8 },
        } })
        self.label = maze.create({ components = {
            Transform = {},
            Text = { font = "fonts/silkscreen", size = 8, layer = 8 },
        } })
        Unit.show_health(self)
        Unit.follow(self)
    end
end

function Unit.show_health(self)
    local color = bar_color(self.health)
    self.bar:set("Shape", { size = { BAR_WIDTH * self.health / 100, 3 }, color = color })
    self.label:set("Text", { text = tostring(self.health), color = color })
end

-- Keeps the health bar at the top right corner of the picture. Call it in on_late_update.
function Unit.follow(self)
    local x, y = self.entity:position()
    if self.bar and (x ~= self.bar_x or y ~= self.bar_y) then
        self.bar:set_position(x + 16, y - 16)
        self.label:set_position(x + 16, y - 13)
        self.bar_x, self.bar_y = x, y
    end
end

-- Shoots every shot_interval seconds. shot_velocity is read for every shot, so scripts can turn the gun.
function Unit.start_gun(self)
    local p = self.properties
    if p.shot_interval <= 0 then return end
    if p.random_speed then
        p.shot_velocity = { math.random(p.random_speed[1], p.random_speed[2]), 0 }
    end
    maze.timer.every(p.shot_interval, function()
        Unit.shoot(self, p.shot_velocity[1], p.shot_velocity[2], false)
    end, self.entity)
end

function Unit.shoot(self, velocity_x, velocity_y, friendly)
    local x, y = self.entity:position()
    maze.spawn("prefabs/bullet", {
        x = x, y = y, velocity_x = velocity_x, velocity_y = velocity_y,
        properties = { damage = self.properties.shot_damage, lifetime = self.properties.shot_lifetime },
        components = { Collider = {
            layer = friendly and "player_shot" or "enemy_shot",
            collides_with = { friendly and "enemy" or "player" },
        } },
    })
end

function Unit.take_damage(self, amount)
    self.health = self.health - amount
    if self.health <= 0 then
        maze.audio.play("sounds/explosion")
        self.entity:destroy()
    else
        maze.audio.play("sounds/hit", { volume = 0.6 })
        Unit.show_health(self)
    end
end

function Unit.stop(self)
    if self.bar then
        self.bar:destroy()
        self.label:destroy()
    end
end

-- Things that fly far off the map are removed.
function Unit.remove_outside_map(self)
    local map = maze.find("map")
    local width, height = maze.tilemap.size(map)
    local x, y = self.entity:position()
    if x < -200 or y < -200 or x > width + 200 or y > height + 200 then self.entity:destroy() end
end

return Unit

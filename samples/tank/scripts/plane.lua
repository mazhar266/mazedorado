-- Planes. `path` picks how they fly; without one they keep the velocity of their RigidBody.
local Unit = require("scripts/unit")

local Plane = {
    properties = {
        health = 100,
        path = "straight",      -- straight, patrol, wave or circle
        shot_velocity = { 0, 0 },
        shot_interval = 0,
        shot_lifetime = 2,
        shot_damage = 10,
    },
}

local paths = {}

function paths.straight() end

-- Up and down over the whole map, with the gun pointing forward.
function paths.patrol(self)
    local _, y = self.entity:position()
    local _, vy = self.entity:velocity()
    if (y < 26 and vy < 0) or (y > self.map_height - 16 and vy > 0) then vy = -vy end
    self.entity:set_velocity(0, vy)
    self.entity:set_rotation(vy < 0 and 0 or 180)
    self.properties.shot_velocity = { 0, vy < 0 and -200 or 200 }
end

function paths.wave(self)
    local time = maze.time.now()
    self.entity:set_position(16 + time * 90, 216 + math.sin(time) * 50)
end

function paths.circle(self)
    local radius, center, angle = 170, 516, maze.time.now() * 0.9
    self.entity:set_position(center + math.cos(angle) * radius, center + math.sin(angle) * radius)
    self.entity:set_rotation(180 + math.deg(angle))
end

function Plane:on_start()
    local _
    _, self.map_height = maze.tilemap.size(maze.find("map"))
    Unit.start(self)
    Unit.start_gun(self)
end

function Plane:on_update()
    paths[self.properties.path](self)
    Unit.remove_outside_map(self)
end

function Plane:on_late_update() Unit.follow(self) end
function Plane:take_damage(amount) Unit.take_damage(self, amount) end
function Plane:on_destroy() Unit.stop(self) end

return Plane

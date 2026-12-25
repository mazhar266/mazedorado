-- Walks and turns around at walls and edges.
local Slime = { properties = { speed = 28 } }

function Slime:on_start()
    self.direction = -1
    self.map = maze.find("map")
end

function Slime:on_update()
    local x, y = self.entity:position()
    local ahead = x + self.direction * 9
    if maze.tilemap.solid(self.map, ahead, y) or not maze.tilemap.solid(self.map, ahead, y + 12) then
        self.direction = -self.direction
        self.entity:set("Sprite", { flip_x = self.direction > 0 })
    end
    local _, vy = self.entity:velocity()
    self.entity:set_velocity(self.direction * self.properties.speed, vy)
end

function Slime:squash()
    local x, y = self.entity:position()
    maze.spawn("prefabs/squashed", { x = x, y = y })
    maze.audio.play("sounds/squash")
    maze.log.info("slime squashed")
    self.entity:destroy()
end

return Slime

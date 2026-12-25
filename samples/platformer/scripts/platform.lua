-- Moves between its start and start + (move_x, move_y).
local Platform = { properties = { move_x = 0, move_y = 0, speed = 40 } }

function Platform:on_start()
    self.start_x, self.start_y = self.entity:position()
    self.length = maze.math.length(self.properties.move_x, self.properties.move_y)
    self.dx, self.dy = maze.math.normalize(self.properties.move_x, self.properties.move_y)
    self.direction = 1
end

function Platform:on_update()
    local x, y = self.entity:position()
    local along = (x - self.start_x) * self.dx + (y - self.start_y) * self.dy
    if along >= self.length then self.direction = -1 elseif along <= 0 then self.direction = 1 end
    local speed = self.properties.speed * self.direction
    self.entity:set_velocity(self.dx * speed, self.dy * speed)
end

return Platform

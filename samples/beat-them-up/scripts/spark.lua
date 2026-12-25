local Spark = { properties = { height = 30, angle = 0, speed = 80, life = 0.28, color = { 255, 214, 120 } } }

function Spark:on_start()
    local p = self.properties
    self.x, self.y = self.entity:position()
    self.dx, self.dy = maze.math.direction(p.angle)
    self.time = 0
end

function Spark:on_update(dt)
    local p = self.properties
    self.time = self.time + dt
    if self.time > p.life then return self.entity:destroy() end
    local way, left = p.speed * self.time, 1 - self.time / p.life
    local size = 1 + 4 * left
    self.entity:set("Transform", { position = { self.x + self.dx * way, self.y - p.height + self.dy * way, self.y + 1 } })
    self.entity:set("Shape", { size = { size, size }, visible = true, color = { p.color[1], p.color[2], p.color[3], math.floor(255 * left) } })
end

return Spark

-- Hangs up in the air until its wheel was turned, then comes down.
local Game = require("scripts/game")
local Effects = require("scripts/effects")
local Bridge = { properties = { wheel = "", stage = 2 } }

function Bridge:on_start()
    self.angle, self.yaw = self.entity:rotation()
    self.x, self.y, self.z = self.entity:position()
    if Game.stage >= self.properties.stage then
        self.entity:set_rotation(0, self.yaw, 0)
        return
    end
    maze.events.on("wheel", function(name)
        if name ~= self.properties.wheel then return end
        self.speed = 0
        Game.world:show_bridge()
        Game.sound("machine", self.x, self.y + 2, self.z)
    end, self.entity)
end

function Bridge:on_update(dt)
    if not self.speed then return end
    self.speed = self.speed + 55 * dt
    self.angle = self.angle - self.speed * dt
    if self.angle <= 0 then
        self.angle = 0
        -- Bounces a little.
        if self.speed > 14 then
            self.speed = -self.speed * 0.16
            Game.sound("gate", self.x, self.y, self.z + 10)
            Game.camera:shake(0.25)
            for i = 1, 6 do Effects.cloud(self.x + Game.random(-1, 1), self.y + 0.2, self.z + 12 + Game.random(-1, 1), 2, 0.9, 2) end
        else
            self.speed = nil
        end
    end
    self.entity:set_rotation(self.angle, self.yaw, 0)
end

return Bridge

local game = require("scripts/game")

local Player = { properties = { speed = 85 } }

local vectors = { up = { 0, -1 }, down = { 0, 1 }, left = { -1, 0 }, right = { 1, 0 } }

function Player:on_start()
    self.facing = "down"
    self.safe_time = 0
    self.swing_time = 0
    self.push_x, self.push_y, self.push_time = 0, 0, 0
end

function Player:on_update(dt)
    local ui = maze.find("ui")
    if ui:call("busy") then
        self.entity:set_velocity(0, 0)
        return
    end
    self.swing_time = self.swing_time - dt
    self.push_time = self.push_time - dt
    self.safe_time = self.safe_time - dt
    self.entity:set("Sprite", { visible = self.safe_time <= 0 or math.floor(self.safe_time * 15) % 2 == 0 })

    local mx, my = maze.input.axis("move_x"), maze.input.axis("move_y")
    if maze.math.length(mx, my) > 1 then mx, my = maze.math.normalize(mx, my) end
    if self.push_time > 0 then
        self.entity:set_velocity(self.push_x, self.push_y)
    elseif self.swing_time > 0 then
        self.entity:set_velocity(0, 0)
    else
        self.entity:set_velocity(mx * self.properties.speed, my * self.properties.speed)
        if mx ~= 0 or my ~= 0 then
            if math.abs(mx) > math.abs(my) then
                self.facing = mx > 0 and "right" or "left"
            else
                self.facing = my > 0 and "down" or "up"
            end
            self.entity:play("walk_" .. self.facing)
        else
            self.entity:play("stand_" .. self.facing)
        end
        if maze.input.pressed("interact") then self:interact(ui) end
        if maze.input.pressed("attack") then self:swing(ui) end
    end
end

function Player:on_late_update()
    local x, y = self.entity:position()
    self.entity:set("Transform", { position = { x, y, y } })
end

-- The area in front of the player.
function Player:reach(layer)
    local x, y = self.entity:position()
    local v = vectors[self.facing]
    return maze.physics.overlap_box(x + v[1] * 14, y + 4 + v[2] * 14, 20, 20, { layers = { layer }, sensors = true })
end

function Player:interact(ui)
    local person = self:reach("npc")[1]
    if person then ui:call("talk", person:script().properties.person) end
end

function Player:swing(ui)
    if game.count("sword") == 0 then
        ui:call("toast", "You have nothing to fight with.")
        return
    end
    self.swing_time = 0.22
    local x, y = self.entity:position()
    local v = vectors[self.facing]
    local slash = maze.spawn("prefabs/slash", { x = x + v[1] * 14, y = y + 2 + v[2] * 14, rotation = maze.math.angle(v[1], v[2]) })
    maze.timer.after(0.15, function() slash:destroy() end, slash)
    maze.audio.play("sounds/swing", { volume = 0.5 })
    for _, slime in ipairs(self:reach("slime")) do slime:call("take_damage", v[1], v[2]) end
end

function Player:take_damage(from_x, from_y)
    if self.safe_time > 0 or not self.entity:valid() then return end
    local state = game.state()
    state.health = state.health - 1
    maze.events.emit("state_changed")
    maze.audio.play("sounds/hurt")
    if state.health <= 0 then
        maze.find("ui"):call("player_fainted")
        self.entity:destroy()
        return
    end
    local x, y = self.entity:position()
    local dx, dy = maze.math.normalize(x - from_x, y - from_y)
    self.push_x, self.push_y, self.push_time = dx * 170, dy * 170, 0.15
    self.safe_time = 1.2
end

return Player

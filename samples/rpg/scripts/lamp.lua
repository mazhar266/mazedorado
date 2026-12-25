-- The lamps of the village light up when the quest is done.
local game = require("scripts/game")

local Lamp = {}

function Lamp:on_start()
    self:update_light()
    maze.events.on("state_changed", function() self:update_light() end, self.entity)
end

function Lamp:update_light()
    self.entity:play(game.state().quest == "done" and "on" or "off")
end

return Lamp

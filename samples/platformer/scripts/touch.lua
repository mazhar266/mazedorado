-- Things the player touches: coin, spikes, checkpoint and goal.
local Touch = { properties = { kind = "coin" } }

local actions = {}

function actions.coin(self)
    maze.events.emit("coin")
    maze.audio.play("sounds/coin", { volume = 0.5 })
    self.entity:destroy()
end

function actions.spikes(_, player)
    player:call("die")
end

function actions.checkpoint(self, player)
    if self.used then return end
    self.used = true
    self.entity:play("on")
    maze.audio.play("sounds/checkpoint", { volume = 0.5 })
    player:call("set_checkpoint", self.entity:position())
end

function actions.goal(self)
    if self.used then return end
    self.used = true
    maze.events.emit("goal")
end

function Touch:on_contact_begin(other)
    if self.entity:valid() and other:has_tag("player") then actions[self.properties.kind](self, other) end
end

return Touch

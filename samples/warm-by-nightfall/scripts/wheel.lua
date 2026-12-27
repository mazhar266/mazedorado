-- A wheel that is turned as long as the key is held. When it is done, it says so with an event.
local Wheel = { properties = { text = "Turn the wheel", seconds = 1.8 } }

function Wheel:on_start()
    self.part = self.entity:find("wheel")
    self.way = 0
end

function Wheel:prompt(hero)
    if self.done then return end
    if hero.carried then return "Needs both hands", "none" end
    return self.properties.text .. " (hold)"
end

function Wheel:use(hero)
    if self.done or hero.carried then return false end
    hero:start_turning(self.entity)
    return true
end

function Wheel:turn(dt)
    self.way = self.way + dt / self.properties.seconds
    self.part:set_rotation(0, 0, self.way * 420)
    if self.way < 1 then return false end
    self.done = true
    maze.events.emit("wheel", self.entity:name())
    return true
end

return Wheel

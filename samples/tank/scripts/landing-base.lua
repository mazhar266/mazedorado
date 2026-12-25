local LandingBase = { properties = { action = "finish" } }   -- finish or repair

function LandingBase:on_contact_begin(other)
    if not other:has_tag("player") then return end
    if self.properties.action == "repair" then
        other:call("repair")
    else
        maze.events.emit("player_landed")
    end
end

return LandingBase

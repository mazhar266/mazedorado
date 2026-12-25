-- Leads to a spawn point (entrance) of another scene. May need an item.
local game = require("scripts/game")

local Door = { properties = { scene = "", entrance = "", needs = "" } }

function Door:on_contact_begin(other)
    if not other:has_tag("player") then return end
    local p = self.properties
    if p.needs ~= "" and game.count(p.needs) == 0 then
        maze.find("ui"):call("show", "Door", "It is locked.")
        return
    end
    maze.audio.play("sounds/door")
    maze.log.info("door to", p.scene)
    game.travel(p.scene, p.entrance)
end

return Door

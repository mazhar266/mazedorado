local Game = require("scripts/game")
local Sign = { properties = { text = "" } }

function Sign:prompt()
    -- Reads itself when Fenn comes near for the first time.
    if not self.read then
        self.read = true
        Game.hud:say(self.properties.text, 6)
    end
    return "Read"
end

function Sign:use()
    Game.hud:say(self.properties.text, 6)
    return true
end

return Sign

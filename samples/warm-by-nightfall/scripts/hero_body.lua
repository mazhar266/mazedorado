-- The visible part of Fenn hears the events of the animations.
local Game = require("scripts/game")
local Body = {}

function Body:on_animation_event(name)
    if name == "step" and Game.hero then
        Game.hero:step()
    elseif name == "creak" then
        Game.sound_here("ratchet", 0.6, Game.random(0.9, 1.1))
    end
end

function Body:on_animation_end(animation)
    if animation == "breath" then
        if Game.hero.carried then
            self.entity:play_overlay("carry", { loop = true })
        else
            self.entity:stop_overlay()
        end
    end
end

return Body

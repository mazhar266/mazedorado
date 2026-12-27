-- The visible part of Fenn hears the events of the animations.
local Game = require("scripts/game")
local Body = {}

-- 0 to 1: how much of him the camera sees. The camera asks for less when it is very close.
function Body:fade(part)
    local alpha = math.floor(80 + 175 * part + 0.5)
    if alpha == (self.alpha or 255) then return end
    self.alpha = alpha
    self.entity:set("MeshRenderer", { color = { 255, 255, 255, alpha } })
end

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

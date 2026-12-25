-- Lies on the ground until the player walks over it. `key` marks it as taken in the game state.
local game = require("scripts/game")
local items = require("scripts/items")

local Item = { properties = { item = "potion", key = "" } }

function Item:on_contact_begin(other)
    if not self.entity:valid() or not other:has_tag("player") then return end
    local item = self.properties.item
    game.give(item)
    game.state().taken[self.properties.key] = true
    if item == "sunstone" then
        game.state().quest = "found"
        maze.log.info("found the sun stone")
    end
    maze.audio.play("sounds/item")
    maze.find("ui"):call("toast", "Found: " .. items[item].name)
    self.entity:destroy()
end

return Item

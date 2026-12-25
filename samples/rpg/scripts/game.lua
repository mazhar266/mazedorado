-- The state of the whole game, kept in maze.state.game so that it survives scene changes.
-- Saving writes this one table.
local items = require("scripts/items")

local game = { MAX_HEALTH = 5 }

local SLOT = "game"

function game.new()
    maze.state.game = {
        scene = "scenes/village",
        entrance = "start",     -- name of the spawn point to use in the next scene
        health = game.MAX_HEALTH,
        items = {},             -- item name -> count
        quest = "none",         -- none, accepted, found, done
        taken = {},             -- things that are gone for good: key -> true
    }
    maze.scene.load("scenes/village")
end

-- A scene that is started directly, without the title, gets a new game.
function game.state()
    if not maze.state.game then
        maze.state.game = {
            scene = maze.scene.current(), entrance = "start", health = game.MAX_HEALTH,
            items = {}, quest = "none", taken = {},
        }
    end
    return maze.state.game
end

function game.travel(scene, entrance)
    local state = game.state()
    state.scene, state.entrance = scene, entrance
    state.x, state.y = nil, nil
    maze.scene.load(scene)
end

function game.count(item)
    return game.state().items[item] or 0
end

function game.give(item, amount)
    local owned = game.state().items
    owned[item] = (owned[item] or 0) + (amount or 1)
    if owned[item] <= 0 then owned[item] = nil end
end

-- Uses one item from the inventory. Returns the message to show.
function game.use(item)
    local info = items[item]
    if not info.use then return info.text end
    local used, message = info.use(game.state(), game.MAX_HEALTH)
    if used then game.give(item, -1) end
    maze.events.emit("state_changed")
    return message
end

function game.can_load()
    return maze.save.exists(SLOT)
end

function game.save()
    local state = game.state()
    local player = maze.find("player")
    state.scene = maze.scene.current()
    state.x, state.y = player:position()
    local ok, message = maze.save.write(SLOT, state)
    if not ok then return "Could not save: " .. message end
    maze.log.info("game saved in", state.scene)
    return "Game saved."
end

function game.load()
    local state, message = maze.save.read(SLOT)
    if not state then
        maze.log.warn("cannot load the saved game:", message or "there is none")
        return false
    end
    maze.state.game = state
    maze.log.info("game loaded, quest", state.quest, "health", state.health)
    maze.scene.load(state.scene)
    return true
end

function game.objective()
    local quest = game.state().quest
    if quest == "none" then return "Talk to the people of the village." end
    if quest == "accepted" and game.count("key") == 0 then
        return "Find a way into the cave. Bram the smith has the key."
    end
    if quest == "accepted" then return "Bring the Sun Stone from the cave in the east." end
    if quest == "found" then return "Take the Sun Stone to Mira." end
    return "The lamps of the village shine again. Well done!"
end

return game

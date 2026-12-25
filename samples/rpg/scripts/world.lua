-- Fills a map: reads the "objects" layer and places the player, people, items, doors and slimes.
local game = require("scripts/game")

local World = { properties = { title = "" } }

local function add_wall(x, y, width, height)
    maze.create({ components = { Transform = { position = { x, y } }, Collider = { size = { width, height }, friction = 0 } } })
end

function World:on_start()
    math.randomseed(1)      -- the slimes wander the same way every time
    local state = game.state()
    local map = maze.find("map")
    local width, height = maze.tilemap.size(map)
    maze.find("camera"):set("Camera", { bounds = { 0, 0, width, height } })
    add_wall(-8, height / 2, 16, height)
    add_wall(width + 8, height / 2, 16, height)
    add_wall(width / 2, -8, width, 16)
    add_wall(width / 2, height + 8, width, 16)

    local start_x, start_y = state.x, state.y      -- set when a saved game was loaded
    for _, object in ipairs(maze.tilemap.objects(map, "objects")) do
        local key = maze.scene.current() .. ":" .. object.id
        if object.type == "spawn" then
            if not start_x and object.name == state.entrance then start_x, start_y = object.x, object.y end
        elseif not state.taken[key] then
            local properties = object.properties
            local options = { x = object.x, y = object.y, properties = properties, components = {} }
            if object.type == "npc" then
                options.components.Sprite = { texture = "textures/" .. properties.person }
            elseif object.type == "item" then
                options.components.Sprite = { texture = "textures/" .. properties.item }
                properties.key = key
            elseif object.type == "door" then
                options.components.Collider = { size = { object.width, object.height } }
            end
            local entity = maze.spawn("prefabs/" .. object.type, options)
            entity:set("Transform", { position = { object.x, object.y, object.y } })   -- lower on the screen: in front
        end
    end
    state.x, state.y = nil, nil
    if not start_x then     -- the scene was started directly, without a known entrance
        for _, object in ipairs(maze.tilemap.objects(map, "objects")) do
            if object.type == "spawn" then start_x, start_y = object.x, object.y end
        end
    end
    maze.spawn("prefabs/player", { x = start_x, y = start_y })
    maze.find("ui"):call("toast", self.properties.title)
end

return World

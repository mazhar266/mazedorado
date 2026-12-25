-- Builds a level from the "objects" layer of its Tiled map, and keeps the display up to date.
-- An object's class (type) picks the prefab; its custom properties go to the script of the prefab.
local Level = { properties = { title = "", next_scene = "" }, runs_when_paused = true }

function Level:on_start()
    -- maze.state.run survives scene changes. It is missing when a level is started directly.
    maze.state.run = maze.state.run or { coins = 0, total = 0, deaths = 0, time = 0 }
    self.run = maze.state.run

    local map = maze.find("map")
    local width, height = maze.tilemap.size(map)
    maze.find("camera"):set("Camera", { bounds = { 0, 0, width, height } })
    for _, object in ipairs(maze.tilemap.objects(map, "objects")) do
        local options = { x = object.x, y = object.y }
        if object.type == "platform" then options.properties = object.properties end
        if object.type == "spikes" then options.components = { Collider = { size = { object.width - 4, object.height } } } end
        maze.spawn("prefabs/" .. object.type, options)
        if object.type == "coin" then self.run.total = self.run.total + 1 end
    end

    maze.find("title"):set("Text", { text = self.properties.title })
    maze.timer.after(2.5, function() maze.find("title"):destroy() end)
    self:show_coins()
    maze.events.on("coin", function()
        self.run.coins = self.run.coins + 1
        self:show_coins()
    end)
    maze.events.on("health_changed", function(health)
        for i = 1, 3 do
            maze.find("heart" .. i):set("Sprite", { color = i <= health and { 255, 255, 255 } or { 40, 40, 60 } })
        end
    end)
    maze.events.on("goal", function()
        maze.log.info("finished", maze.scene.current(), "coins", self.run.coins, "deaths", self.run.deaths)
        self.run.time = self.run.time + maze.time.now()
        maze.audio.play("sounds/goal")
        maze.scene.load(self.properties.next_scene)
    end)
end

function Level:show_coins()
    maze.find("coins"):set("Text", { text = "x " .. self.run.coins })
end

function Level:on_update()
    if maze.input.pressed("quit") then maze.scene.load("scenes/title") end
    if maze.input.pressed("pause") then
        maze.scene.set_paused(not maze.scene.paused())
        maze.find("paused"):set("Text", { visible = maze.scene.paused() })
    end
end

return Level

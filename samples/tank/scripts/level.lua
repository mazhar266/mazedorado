-- Rules of a level: day or night map, messages, restart and the way to the next level.
local Level = {
    properties = { title = "", day_map = "", night_map = "", next_scene = "" },
    runs_when_paused = true,
}

local function text(name, y, size, value, color)
    return maze.create({ name = name, components = {
        Transform = { position = { 320, y } },
        Text = {
            text = value, font = "fonts/press-start", size = size, pivot = { 0.5, 0.5 },
            color = color, layer = 20, space = "screen",
        },
    } })
end

function Level:on_start()
    -- Day is from 9 to 18 o'clock, as in version 1.
    local hour = os.date("*t").hour
    local day = hour >= 9 and hour < 18
    maze.find("map"):set("Tilemap", { map = day and self.properties.day_map or self.properties.night_map })

    local title = text("title", 40, 16, self.properties.title, { 255, 214, 90 })
    local help = text("help", 342, 8, "ARROWS: MOVE   SPACE: SHOOT   F1: COLLIDERS   ESC: QUIT", { 255, 255, 255 })
    maze.timer.after(6, function()
        title:destroy()
        help:destroy()
    end)

    maze.events.on("player_destroyed", function()
        maze.log.info("player destroyed in", maze.scene.current())
        text("game-over", 160, 32, "GAME OVER", { 255, 80, 80 })
        text("retry", 205, 8, "PRESS ENTER TO TRY AGAIN", { 255, 255, 255 })
        self.continue_to = maze.scene.current()
    end)
    maze.events.on("player_landed", function()
        maze.log.info("landed in", maze.scene.current())
        maze.audio.play("sounds/land")
        maze.scene.set_paused(true)
        text("landed", 160, 32, "WELL DONE", { 120, 255, 120 })
        text("next", 205, 8, "PRESS ENTER TO CONTINUE", { 255, 255, 255 })
        self.continue_to = self.properties.next_scene
    end)
end

function Level:on_update()
    if maze.input.pressed("quit") then maze.quit() end
    if maze.input.pressed("colliders") then maze.debug.show_colliders(not maze.debug.colliders_shown()) end
    if self.continue_to and maze.input.pressed("start") then
        maze.scene.load(self.continue_to)
        self.continue_to = nil
    end
end

return Level

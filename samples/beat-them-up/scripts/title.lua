local Title = {}

function Title:on_start()
    self.time = 0
    self.press, self.rex = maze.find("press"), maze.find("rex")
    maze.audio.play_music("sounds/street", { volume = 0.35, fade = 0.5 })
    local best = maze.save.read("best")
    if best then maze.find("best"):set("Text", { text = "BEST " .. string.format("%06d", math.floor(best.score)) }) end
end

function Title:on_update(dt)
    self.time = self.time + dt
    self.press:set("Text", { visible = math.floor(self.time * 2) % 2 == 0 })
    self.rex:play(self.time % 4 > 3 and "bite" or "idle")
    if maze.input.pressed("menu") then return maze.quit() end
    if maze.scene.loading() then return end
    if maze.input.pressed("start") or maze.input.pressed("attack") then
        maze.audio.play("sounds/start")
        maze.scene.load("scenes/street")
    end
end

return Title

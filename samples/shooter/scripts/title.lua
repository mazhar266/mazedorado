local Title = {}

function Title:on_start()
    local best = maze.save.read("best")
    if best then maze.find("best"):set("Text", { text = "BEST SCORE " .. math.floor(best.score) }) end
end

function Title:on_update()
    if maze.input.pressed("start") or maze.input.pressed("fire") then maze.scene.load("scenes/arena") end
    if maze.input.pressed("quit") then maze.quit() end
end

return Title

local Title = {}

function Title:on_update()
    if maze.input.pressed("start") or maze.input.pressed("jump") then
        maze.state.run = { coins = 0, total = 0, deaths = 0, time = 0 }
        maze.scene.load("scenes/level1")
    end
    if maze.input.pressed("quit") then maze.quit() end
end

return Title

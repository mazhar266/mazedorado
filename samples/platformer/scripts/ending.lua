local Ending = {}

function Ending:on_start()
    local run = maze.state.run or { coins = 0, total = 0, deaths = 0, time = 0 }
    maze.log.info("game won, coins", run.coins, "of", run.total)
    maze.find("result"):set("Text", { text = string.format(
        "Coins   %d of %d\nDeaths  %d\nTime    %d:%02d",
        run.coins, run.total, run.deaths, run.time // 60, math.floor(run.time % 60)) })
end

function Ending:on_update()
    if maze.input.pressed("start") or maze.input.pressed("quit") then maze.scene.load("scenes/title") end
end

return Ending

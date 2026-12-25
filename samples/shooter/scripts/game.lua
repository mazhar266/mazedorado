-- Waves, score, messages, pause and game over.
local Game = {
    properties = { first_wave_delay = 1.5, seed = 7 },
    runs_when_paused = true,
}

-- An enemy kind appears from the given wave on. A higher weight makes it more common.
local kinds = {
    { prefab = "prefabs/bug", from_wave = 1, weight = 6 },
    { prefab = "prefabs/spitter", from_wave = 2, weight = 3 },
    { prefab = "prefabs/brute", from_wave = 4, weight = 1 },
}

local function set_text(name, value)
    maze.find(name):set("Text", { text = value })
end

function Game:on_start()
    -- The same seed gives the same waves in every run, so they can be learned.
    math.randomseed(self.properties.seed)
    self.score = 0
    self.wave = 0
    self.alive = 0
    self.to_spawn = 0
    self.best = (maze.save.read("best") or {}).score or 0
    self:show_score()

    maze.events.on("enemy_killed", function(points, x, y)
        self.alive = self.alive - 1
        self.score = self.score + points * self.wave
        self:show_score()
        self:maybe_drop(x, y)
        if self.alive == 0 and self.to_spawn == 0 and not self.over then
            maze.log.info("wave", self.wave, "cleared, score", self.score)
            maze.audio.play("sounds/wave")
            self:announce("WAVE CLEARED")
            maze.timer.after(2, function() self:next_wave() end)
        end
    end)
    maze.events.on("health_changed", function(health)
        for i = 1, 5 do
            maze.find("heart" .. i):set("Sprite", { color = i <= health and { 255, 255, 255 } or { 40, 40, 60 } })
        end
    end)
    maze.events.on("player_died", function() self:game_over() end)

    self:announce("GET READY")
    maze.timer.after(self.properties.first_wave_delay, function() self:next_wave() end)
end

function Game:show_score()
    set_text("score", string.format("SCORE %d", self.score))
    set_text("best", string.format("BEST %d", math.max(self.best, self.score)))
end

function Game:announce(message)
    set_text("message", message)
    if self.message_timer then maze.timer.cancel(self.message_timer) end
    self.message_timer = maze.timer.after(1.6, function() set_text("message", "") end)
end

function Game:next_wave()
    if self.over then return end
    self.wave = self.wave + 1
    self.to_spawn = 3 + self.wave * 2
    set_text("wave", "WAVE " .. self.wave)
    self:announce("WAVE " .. self.wave)
    maze.timer.every(math.max(0.25, 0.8 - self.wave * 0.06), function()
        if self.over or self.to_spawn == 0 then return false end
        self:spawn_enemy()
    end)
end

function Game:pick_kind()
    local total = 0
    for _, kind in ipairs(kinds) do
        if self.wave >= kind.from_wave then total = total + kind.weight end
    end
    local ticket = math.random() * total
    for _, kind in ipairs(kinds) do
        if self.wave >= kind.from_wave then
            ticket = ticket - kind.weight
            if ticket <= 0 then return kind.prefab end
        end
    end
    return kinds[1].prefab
end

-- Enemies climb out of the hatches. The one nearest to the player stays closed.
function Game:spawn_enemy()
    local player = maze.find("player")
    if not player then return end
    local px, py = player:position()
    local hatches = maze.find_all("hatch")
    table.sort(hatches, function(a, b)
        local ax, ay = a:position()
        local bx, by = b:position()
        return maze.math.distance(ax, ay, px, py) > maze.math.distance(bx, by, px, py)
    end)
    local x, y = hatches[math.random(#hatches - 1)]:position()
    maze.spawn(self:pick_kind(), { x = x, y = y })
    self.to_spawn = self.to_spawn - 1
    self.alive = self.alive + 1
end

function Game:maybe_drop(x, y)
    local roll = math.random()
    if roll < 0.07 then
        maze.spawn("prefabs/heart", { x = x, y = y })
    elseif roll < 0.13 then
        maze.spawn("prefabs/power", { x = x, y = y })
    end
end

function Game:game_over()
    self.over = true
    maze.log.info("game over, score", self.score)
    if self.score > self.best then
        maze.save.write("best", { score = self.score })
        self:end_message("NEW BEST SCORE " .. self.score)
    else
        self:end_message("SCORE " .. self.score)
    end
end

function Game:end_message(message)
    if self.message_timer then maze.timer.cancel(self.message_timer) end
    set_text("message", "GAME OVER")
    set_text("submessage", message .. "\nPRESS ENTER TO TRY AGAIN")
end

function Game:on_update()
    if maze.input.pressed("quit") then
        maze.scene.load("scenes/title")
    elseif self.over then
        if maze.input.pressed("start") then maze.scene.load(maze.scene.current()) end
    elseif maze.input.pressed("start") then
        local paused = not maze.scene.paused()
        maze.scene.set_paused(paused)
        set_text("submessage", paused and "PAUSED - PRESS ENTER" or "")
    end
end

return Game

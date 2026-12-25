-- Runs the level: where the camera stops, who comes, and when it is over.
local combat = require("scripts/combat")

local Stage = { properties = { seed = 5, width = 2400 } }

-- The camera stops with its right edge at `stop` until all waves are beaten. An entry of a wave is
-- { kind, side }: -1 comes from the left, 1 from the right.
local arenas = {
    { stop = 560, waves = { { { "punk", 1 }, { "punk", 1 } }, { { "punk", -1 }, { "punk", 1 } } } },
    { stop = 1040, waves = { { { "punk", 1 }, { "bruiser", 1 } }, { { "raptor", 1 }, { "punk", -1 }, { "punk", 1 } } } },
    { stop = 1500, waves = { { { "raptor", -1 }, { "raptor", 1 }, { "raptor_blue", 1 } }, { { "bruiser", 1 }, { "punk", -1 }, { "raptor", 1 } } } },
    { stop = 1960, waves = { { { "triceratops", 1 }, { "punk", -1 }, { "bruiser", 1 } }, { { "bruiser", -1 }, { "raptor_blue", 1 }, { "raptor_blue", -1 } } } },
    { stop = 2400, boss = true, waves = { { { "rex", 1 } } } },
}

local view = 432

function Stage:on_start()
    math.randomseed(self.properties.seed)   -- the same game for the same input
    combat.stage = self
    self.left, self.right, self.edge = 0, arenas[1].stop, 0
    self.arena, self.wave, self.alive = 1, 0, 0
    self.score, self.combo, self.combo_time, self.shake = 0, 0, 0, 0
    self.close = {}   -- the members of the gang that may attack
    self.playing, self.won, self.time = true, false, 0
    maze.events.on("enemy_defeated", function(enemy) self:defeated(enemy) end)
    maze.events.on("hero_defeated", function() self:hero_defeated() end)
    maze.events.on("shake", function(strength) self.shake = math.max(self.shake, strength) end)
    maze.events.on("combo", function(count) self:add_combo(count) end)
    maze.audio.play_music("sounds/street", { volume = 0.5, fade = 0.5 })
    self.camera = maze.find("camera")
    self:apply_bounds()
    self:hud("banner", "STAGE 1\n\nSMUGGLERS' ROW", 2.5)
end

function Stage:hud(name, ...)
    maze.find("hud"):call(name, ...)
end

function Stage:hero()
    local hero = maze.find("hero")
    return hero and hero:script()
end

-- The hero, unless out of the fight.
function Stage:target()
    local hero = self:hero()
    if hero and hero.ready and not hero.dead and self.playing then return hero end
end

function Stage:apply_bounds()
    self.camera:set("Camera", { bounds = { self.left, 0, math.max(view, self.right - self.left), 240 } })
end

function Stage:on_update(dt)
    self.time = self.time + dt
    self.combo_time = self.combo_time - dt
    if self.combo_time <= 0 and self.combo > 0 then
        self.combo = 0
        self:hud("set_combo", 0)
    end
    self:shake_camera(dt)
    if self.playing and not self.fighting and not self.won then self:follow() end
end

function Stage:shake_camera(dt)
    if self.shake <= 0 then return end
    self.shake = math.max(0, self.shake - 18 * dt)
    local s = self.shake
    self.camera:set("Camera", { offset = { (math.random() * 2 - 1) * s, (math.random() * 2 - 1) * s } })
end

-- Between two fights: the way back closes, and the next fight starts when the camera has reached its place.
function Stage:follow()
    local x, _, width = maze.camera.bounds()
    if x > self.left + 1 then
        self.left = math.min(x, self.right - view)
        self:apply_bounds()
    end
    if x + width >= self.right - 2 then
        self.left = self.right - view
        self:apply_bounds()
        self.fighting, self.wave = true, 0
        self:hud("show_go", false)
        maze.log.info("fight", self.arena)
        if arenas[self.arena].boss then
            maze.audio.play_music("sounds/boss", { volume = 0.5, fade = 0.5 })
            maze.audio.play("sounds/roar", { volume = 0.9 })
            self.shake = 7
            self:hud("banner", "WARNING!\n\nTYRANNOSAURUS", 2)
        end
        self:next_wave()
    end
end

function Stage:next_wave()
    self.wave = self.wave + 1
    local wave = arenas[self.arena].waves[self.wave]
    if not wave then return self:arena_cleared() end
    for i, entry in ipairs(wave) do self:spawn(entry[1], entry[2], i) end
end

function Stage:spawn(kind, side, index)
    local out = (kind == "rex" and 60 or 30) + 26 * ((index or 1) - 1)
    local x = side < 0 and self.left - out or self.right + out
    local y = combat.top + 18 + ((index or 1) * 37 + 11 * self.wave) % (combat.bottom - combat.top - 30)
    maze.spawn("prefabs/" .. kind, { x = x, y = y })
    self.alive = self.alive + 1
end

function Stage:defeated(enemy)
    self.alive = self.alive - 1
    self:release(enemy)
    self:add_score(enemy.by_hero and enemy.score or math.floor(enemy.score / 2))
    if enemy.title == "TYRANNOSAURUS" then return self:win() end
    if self.fighting and self.alive == 0 then maze.timer.after(0.8, function() self:next_wave() end) end
end

function Stage:arena_cleared()
    maze.log.info("cleared", self.arena)
    self.fighting = false
    self.arena = self.arena + 1
    self.right = arenas[self.arena].stop
    self:apply_bounds()
    self:hud("show_go", true)
    maze.audio.play("sounds/go", { volume = 0.7 })
end

-- --- Who may attack ---

function Stage:claim(fighter)
    if self.close[fighter] then return true end
    local count = 0
    for _ in pairs(self.close) do count = count + 1 end
    if count >= 2 then return false end
    self.close[fighter] = true
    return true
end

function Stage:release(fighter)
    self.close[fighter] = nil
end

-- --- Score ---

function Stage:add_score(points)
    self.score = self.score + points
    self:hud("set_score", self.score)
end

function Stage:add_combo(count)
    self.combo, self.combo_time = self.combo + count, 1.6
    self:add_score(10 * count * math.min(self.combo, 10))
    self:hud("set_combo", self.combo)
end

function Stage:show_enemy(enemy)
    self:hud("set_enemy", enemy.title, enemy.hp / enemy.max_hp)
end

function Stage:message(text, x, y)
    local message = maze.spawn("prefabs/message", { x = x, y = y })
    message:set("Text", { text = text })
end

-- --- The end ---

function Stage:win()
    self.won, self.playing = true, false
    maze.log.info("stage clear, score", self.score)
    maze.audio.stop_music(1)
    for _, fighter in ipairs(combat.fighters()) do   -- the small ones run away
        if fighter.team ~= "hero" and fighter.team ~= "prop" and not fighter.dead then fighter.entity:destroy() end
    end
    maze.timer.after(1.5, function()
        maze.audio.play("sounds/win", { volume = 1 })
        local best = maze.save.read("best")
        local record = not best or self.score > best.score
        if record then maze.save.write("best", { score = self.score }) end
        self:hud("show_result", self.score, record)
    end)
end

function Stage:hero_defeated()
    self.playing = false
    maze.audio.play("sounds/down", { volume = 0.9 })
    self:hud("show_continue")
end

function Stage:continue()
    self.playing, self.score = true, 0
    local hero = self:hero()
    hero.lives = hero.properties.lives
    hero:revive()
    self:hud("set_score", 0)
    maze.log.info("continued")
end

return Stage

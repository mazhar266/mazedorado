local combat = require("scripts/combat")

local Hud = { runs_when_paused = true }

local yellow, white, red = { 255, 214, 90 }, { 255, 255, 255 }, { 235, 70, 80 }

local function text(value, x, y, pivot, color, size)
    return maze.create({ components = {
        Transform = { position = { x, y } },
        Text = { text = value, font = "fonts/press-start", size = size or 8, pivot = pivot, color = color, layer = 31,
            space = "screen", align = "center" },
    } })
end

local function box(x, y, width, height, color, layer)
    return maze.create({ components = {
        Transform = { position = { x, y } },
        Shape = { size = { width, height }, pivot = { 0, 0 }, color = color, layer = layer or 30, space = "screen" },
    } })
end

function Hud:on_start()
    self.menu, self.time = nil, 0
    box(8, 18, 122, 9, { 10, 12, 20 })
    self.trail = box(9, 19, 120, 7, { 170, 40, 50 })
    self.health = box(9, 19, 120, 7, { 90, 205, 110 })
    self.shown, self.wanted = 1, 1
    text("RUBY", 9, 7, { 0, 0 }, white)
    self.lives = text("", 130, 7, { 1, 0 }, yellow)
    self.score = text("000000", 216, 7, { 0.5, 0 }, yellow)
    self.enemy_back = box(302, 18, 122, 9, { 10, 12, 20 })
    self.enemy_bar = box(303, 19, 120, 7, { 235, 130, 60 })
    self.enemy_name = text("", 424, 7, { 1, 0 }, white)
    self.combo = text("", 12, 60, { 0, 0 }, yellow, 16)
    self.go = text("GO >", 420, 60, { 1, 0 }, yellow, 16)
    self.shade = box(0, 0, 432, 240, { 0, 0, 0, 150 }, 30)
    self.big = text("", 216, 105, { 0.5, 0.5 }, white, 16)
    self.small = text("", 216, 175, { 0.5, 0.5 }, white)
    self:enemy_visible(false)
    self:visible(self.shade, false)
    self.going, self.enemy_time, self.banner_time = false, 0, 0
    maze.events.on("hero_changed", function(hero) self:set_hero(hero) end)
end

function Hud:visible(entity, on)
    entity:set(entity:has("Text") and "Text" or "Shape", { visible = on })
end

function Hud:enemy_visible(on)
    for _, part in ipairs({ self.enemy_back, self.enemy_bar, self.enemy_name }) do self:visible(part, on) end
end

function Hud:set_hero(hero)
    self.wanted = hero.hp / hero.max_hp
    self.health:set("Shape", { size = { 120 * self.wanted, 7 }, color = self.wanted > 0.3 and { 90, 205, 110 } or red })
    self.lives:set("Text", { text = "x" .. hero.lives })
end

function Hud:set_score(score)
    self.score:set("Text", { text = string.format("%06d", score) })
end

function Hud:set_combo(count)
    self.combo:set("Text", { text = count >= 3 and count .. " HITS" or "" })
end

function Hud:set_enemy(name, part)
    self:enemy_visible(true)
    self.enemy_name:set("Text", { text = name })
    self.enemy_bar:set("Shape", { size = { 120 * part, 7 } })
    self.enemy_time = 3
end

function Hud:show_go(on)
    self.going = on
end

function Hud:banner(message, seconds)
    self.big:set("Text", { text = message, color = white })
    self.banner_time = seconds
end

function Hud:panel(menu, big, small, color)
    self.menu, self.banner_time = menu, 0
    self:visible(self.shade, menu ~= nil)
    self.big:set("Text", { text = big or "", color = color or white })
    self.small:set("Text", { text = small or "" })
end

function Hud:show_result(score, record)
    self:panel("result", "STAGE CLEAR!\n\n" .. string.format("%06d", score),
        (record and "NEW RECORD!\n\n" or "") .. "THE DINOSAURS CAN GO HOME.\n\nPRESS ENTER", yellow)
end

function Hud:show_continue()
    self.count = 10
    self:panel("continue", "CONTINUE?", "", red)
end

function Hud:on_update(dt)
    self.time = self.time + dt
    if self.shown > self.wanted then self.shown = math.max(self.wanted, self.shown - 0.5 * dt) else self.shown = self.wanted end
    self.trail:set("Shape", { size = { 120 * self.shown, 7 } })
    self:visible(self.go, self.going and math.floor(self.time * 3) % 2 == 0)
    if self.enemy_time > 0 then
        self.enemy_time = self.enemy_time - dt
        if self.enemy_time <= 0 then self:enemy_visible(false) end
    end
    if self.banner_time > 0 then
        self.banner_time = self.banner_time - dt
        if self.banner_time <= 0 then self.big:set("Text", { text = "" }) end
    end

    local confirm, back = maze.input.pressed("start"), maze.input.pressed("menu")
    if self.menu == nil then
        if (confirm or back) and combat.stage.playing then
            maze.scene.set_paused(true)
            self:panel("pause", "PAUSE", "ENTER: GO ON\n\nESCAPE: TITLE")
        end
    elseif self.menu == "pause" then
        if confirm then
            maze.scene.set_paused(false)
            self:panel(nil)
        elseif back then
            maze.scene.load("scenes/title")
        end
    elseif self.menu == "result" then
        if confirm or back then maze.scene.load("scenes/title") end
    elseif self.menu == "continue" then
        self.count = self.count - dt
        self.small:set("Text", { text = math.max(0, math.ceil(self.count) - 1) .. "\n\nPRESS ENTER" })
        if confirm then
            self:panel(nil)
            combat.stage:continue()
        elseif self.count <= 0 or back then
            maze.log.info("game over")
            maze.scene.load("scenes/title")
        end
    end
end

return Hud

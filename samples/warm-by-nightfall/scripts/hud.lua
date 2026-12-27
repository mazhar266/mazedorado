-- What lies over the picture while the game runs: embers, lanterns, hints, the next goal.
local Controls = require("scripts/controls")
local Game = require("scripts/game")

local Hud = { runs_when_paused = true }
-- The places below are for a screen of 1280 x 720. In a window of another shape the screen is larger on one side, and
-- each thing stays with its anchor. Without one that is the top left corner.
local top, top_right, middle, bottom = { 0.5, 0 }, { 1, 0 }, { 0.5, 0.5 }, { 0.5, 1 }
local cream, dark = { 255, 244, 222, 255 }, { 14, 18, 38, 255 }

local function picture(texture, x, y, layer, extra)
    local sprite = { texture = "images/" .. texture, space = "screen", layer = layer }
    for k, v in pairs(extra or {}) do sprite[k] = v end
    return maze.create({ name = "hud", components = { Transform = { position = { x, y, 0 } }, Sprite = sprite } })
end

local function words(x, y, size, layer, extra)
    local text = { font = "fonts/text", size = size, space = "screen", layer = layer, color = cream, pivot = { 0.5, 0.5 } }
    for k, v in pairs(extra or {}) do text[k] = v end
    return maze.create({ name = "hud", components = { Transform = { position = { x, y, 0 } }, Text = text } })
end

-- Text with a dark copy behind it, so that it can be read on snow.
local function shadowed(x, y, size, layer, extra)
    local below = words(x + 1.5, y + 2, size, layer, extra)
    below:set("Text", { color = dark })
    local above = words(x, y, size, layer + 1, extra)
    local both = {}
    function both.set(text)
        below:set("Text", { text = text })
        above:set("Text", { text = text })
    end
    function both.show(visible)
        below:set("Text", { visible = visible })
        above:set("Text", { visible = visible })
    end
    function both.move(nx, ny)
        below:set_position(nx + 1.5, ny + 2, 0)
        above:set_position(nx, ny, 0)
    end
    return both
end

function Hud:on_start()
    Game.hud = self
    self.vignette = picture("vignette", 640, 360, 1, { anchor = middle })
    self.embers = {}
    for i = 1, Game.embers do self.embers[i] = picture("ember_full", 46 + (i - 1) * 42, 46, 10) end
    self.ember_time = {}
    self.lantern = picture("lantern", 1186, 46, 10, { size = { 34, 44 }, anchor = top_right })
    self.lantern_text = shadowed(1214, 48, 28, 10, { pivot = { 0, 0.5 }, anchor = top_right })
    self.goal_shade = picture("shade", 0, 94, 9)
    self.goal_text = shadowed(28, 94, 23, 10, { pivot = { 0, 0.5 } })
    self.marker = picture("marker", 0, 0, 9, { visible = false })
    self.prompt_shade = picture("shade", 640, 588, 9, { size = { 520, 110 }, anchor = bottom })
    self.key = picture("key", 0, 588, 10, { anchor = bottom })
    self.key_text = words(0, 588, 22, 11, { color = { 84, 56, 44, 255 }, anchor = bottom })
    self.prompt_text = shadowed(0, 588, 26, 10, { pivot = { 0, 0.5 }, anchor = bottom })
    self.bubble = picture("bubble", 640, 668, 12, { visible = false, size = { 700, 76 }, anchor = bottom })
    self.say_text = words(640, 668, 24, 13, { align = "center", visible = false, anchor = bottom })
    self.bars = {}
    for i = 1, 2 do
        self.bars[i] = maze.create({ name = "hud", components = { Transform = { position = { 640, i == 1 and -40 or 760, 0 } },
            Shape = { color = { 6, 8, 18 }, space = "screen", layer = 8, anchor = i == 1 and top or bottom } } })
    end
    self.black = maze.create({ name = "hud", components = { Transform = { position = { 640, 360, 0 } }, Shape = { color = { 6, 8, 18, 255 }, space = "screen", layer = 60, anchor = middle } } })
    self:fill_screen(maze.camera.screen_size())
    maze.events.on("screen:resized", function(width, height) self:fill_screen(width, height) end, self.entity)
    self.black_now, self.black_goal, self.black_speed = 1, 0, 1.2
    self.bar_now, self.bar_goal, self.say_time, self.say_alpha, self.marker_time = 0, 0, 0, 0, 0
    self.marker_on = false
    self.prompt_now = false
    self:show(false)
end

function Hud:fill_screen(width, height)
    self.width, self.height = width, height
    self.vignette:set("Sprite", { size = { width, height } })
    self.black:set("Shape", { size = { width, height } })
    for _, bar in ipairs(self.bars) do bar:set("Shape", { size = { width, 80 } }) end
end

function Hud:show(visible)
    self.visible = visible
    for _, e in ipairs(self.embers) do e:set("Sprite", { visible = visible }) end
    self.lantern:set("Sprite", { visible = visible })
    self.lantern_text.show(visible)
    self.goal_text.show(visible)
    self.goal_shade:set("Sprite", { visible = visible })
    self:prompt()
end

function Hud:show_embers(count, lost)
    for i, e in ipairs(self.embers) do
        e:set("Sprite", { texture = i <= count and "images/ember_full" or "images/ember_empty" })
        if (lost and i == count + 1) or (not lost and i == count) then self.ember_time[i] = 0.35 end
    end
end

function Hud:show_lanterns()
    self.lantern_text.set(string.format("%d/%d", Game.lanterns, Game.world.all_lanterns))
    self.lantern_time = 0.4
end

-- The key is that of an action, or "none".
function Hud:prompt(text, action)
    local key = action and action ~= "none" and Controls.name(action) or ""
    if text == self.prompt_now and key == self.key_now then return end
    self.prompt_now, self.key_now = text, key
    local on = text ~= nil and self.visible
    self.prompt_shade:set("Sprite", { visible = on })
    self.key:set("Sprite", { visible = on and key ~= "" })
    self.key_text:set("Text", { visible = on and key ~= "", text = key })
    self.prompt_text.show(on)
    if not on then return end
    self.prompt_text.set(text)
    -- The font needs about 12 units per letter at this size.
    local width = maze.text.length(text) * 12.4 + (key ~= "" and 52 or 0)
    local x = 640 - width / 2
    self.prompt_shade:set("Sprite", { size = { width + 190, 110 } })
    self.key:set_position(x + 20, 588, 0)
    self.key_text:set_position(x + 20, 588, 0)
    self.prompt_text.move(x + (key ~= "" and 52 or 0), 588)
end

function Hud:say(text, seconds)
    if text ~= "" then self.say_text:set("Text", { text = text }) end
    self.say_time = text == "" and 0 or seconds
end

function Hud:goal(text, x, y, z)
    if text ~= self.goal_now then
        self.goal_now = text
        self.goal_text.set(text or "")
        local width = maze.text.length(text or "") * 10.6
        self.goal_shade:set("Sprite", { size = { width * 1.3 + 90, 84 } })
        self.goal_shade:set_position(28 + width / 2, 94, 0)
    end
    self.goal_place = x and { x, y, z } or nil
end

function Hud:letterbox(on)
    self.bar_goal = on and 1 or 0
    if Game.mode == "play" then self:show(not on) end
end

function Hud:fade(goal, seconds)
    self.black_goal, self.black_speed = goal, 1 / seconds
end

function Hud:on_late_update(dt)
    local approach = maze.math.approach
    if self.black_now ~= self.black_goal then
        self.black_now = approach(self.black_now, self.black_goal, self.black_speed * dt)
        self.black:set("Shape", { color = { 6, 8, 18, math.floor(255 * self.black_now) }, visible = self.black_now > 0 })
    end
    if self.bar_now ~= self.bar_goal then
        self.bar_now = approach(self.bar_now, self.bar_goal, 2.5 * dt)
        self.bars[1]:set_position(640, -40 + 70 * self.bar_now, 0)
        self.bars[2]:set_position(640, 760 - 70 * self.bar_now, 0)
    end
    if maze.scene.paused() then return end
    self.say_time = math.max(0, self.say_time - dt)
    local alpha = approach(self.say_alpha, self.say_time > 0 and 1 or 0, 5 * dt)
    if alpha ~= self.say_alpha then
        self.say_alpha = alpha
        self.bubble:set("Sprite", { visible = alpha > 0, color = { 255, 255, 255, math.floor(255 * alpha) } })
        self.say_text:set("Text", { visible = alpha > 0, color = { cream[1], cream[2], cream[3], math.floor(255 * alpha) } })
    end
    for i, e in ipairs(self.embers) do
        local t = self.ember_time[i]
        if t then
            t = t - dt
            local s = 1 + math.max(0, t) * 1.6
            e:set_scale(s, s, 1)
            self.ember_time[i] = t > 0 and t or nil
        end
    end
    if self.lantern_time then
        self.lantern_time = self.lantern_time - dt
        local s = 1 + math.max(0, self.lantern_time) * 1.2
        self.lantern:set_scale(s, s, 1)
        if self.lantern_time <= 0 then self.lantern_time = nil end
    end
    self:place_marker(dt)
end

function Hud:place_marker(dt)
    local g = self.goal_place
    local on = g ~= nil and self.visible and Game.running()
    self.marker_time = self.marker_time + dt
    if on then
        local hero = Game.hero
        local x, y = maze.camera.to_screen(g[1], g[2], g[3])
        local right, low = self.width - 50, self.height - 160
        if maze.math.length(g[1] - hero.x, g[3] - hero.z) < 2.6 then
            on = false
        elseif not x or x < 50 or x > right or y < 130 or y > low then
            -- Not in the picture: at the side to which the camera has to turn.
            local turn = (maze.math.yaw_pitch(g[1] - hero.x, 0, g[3] - hero.z)) - Game.camera.yaw
            turn = turn - math.floor(turn / 360 + 0.5) * 360
            if math.abs(turn) < 40 then
                x, y = maze.math.clamp(x or self.width / 2, 50, right), 130
            else
                x, y = turn > 0 and 50 or right, self.height / 2 - 30
            end
        end
        if on then self.marker:set_position(x, y - 14 + 5 * math.sin(self.marker_time * 4), 0) end
    end
    if on ~= self.marker_on then
        self.marker_on = on
        self.marker:set("Sprite", { visible = on, color = { 255, 255, 255, 215 } })
    end
end

return Hud

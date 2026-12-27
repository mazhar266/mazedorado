-- Title, pause, settings, and what is shown after a failure and at the end. Works with keys, gamepad and mouse.
local Controls = require("scripts/controls")
local Game = require("scripts/game")

local Menu = { runs_when_paused = true }
local cream, gold, grey, dark = { 255, 244, 222, 255 }, { 255, 190, 92, 255 }, { 170, 180, 206, 255 }, { 14, 18, 38, 255 }
local headline = { 255, 206, 122, 255 }
local middle = { 0.5, 0.5 } -- pages are made for 1280 x 720 and stay in the middle of a larger screen

function Menu:on_start()
    Game.menu = self
    self.parts = {}
    self.direction, self.repeat_in = { 0, 0 }, 0
    -- Nobody plays while another window is in front.
    maze.events.on("window:focus_lost", function() self.lost_focus = true end, self.entity)
end

-- --- Drawing ----------------------------------------------------------------------------

function Menu:words(text, x, y, size, color, font, extra)
    local function one(dx, dy, c, layer)
        local t = { text = text, font = "fonts/" .. (font or "text"), size = size, space = "screen", layer = layer, color = c, pivot = { 0.5, 0.5 }, align = "center", anchor = middle }
        for k, v in pairs(extra or {}) do t[k] = v end
        local e = maze.create({ name = "menu", components = { Transform = { position = { x + dx, y + dy, 0 } }, Text = t } })
        self.parts[#self.parts + 1] = e
        return e
    end
    local below = one(2, 3, dark, 41)
    return one(0, 0, color or cream, 42), below
end

function Menu:picture(texture, x, y, extra)
    local s = { texture = "images/" .. texture, space = "screen", layer = 40, anchor = middle }
    for k, v in pairs(extra or {}) do s[k] = v end
    local e = maze.create({ name = "menu", components = { Transform = { position = { x, y, 0 } }, Sprite = s } })
    self.parts[#self.parts + 1] = e
    return e
end

function Menu:clear()
    for _, e in ipairs(self.parts) do e:destroy() end
    self.parts, self.items = {}, nil
end

-- items: { text or function, what to do, what left and right do }
function Menu:list(items, y, gap, size)
    self.items, self.index = items, math.min(self.index or 1, #items)
    self.gap = gap
    for i, item in ipairs(items) do
        item.y = y + (i - 1) * gap
        item.entity, item.below = self:words(self.label(item), 640, item.y, size or 30)
    end
    self:mark()
end

function Menu.label(item) return type(item[1]) == "function" and item[1]() or item[1] end

function Menu:mark()
    for i, item in ipairs(self.items) do
        local s = i == self.index and 1.08 or 1
        item.entity:set("Text", { color = i == self.index and gold or cream, text = self.label(item) })
        item.below:set("Text", { text = self.label(item) })
        item.entity:set_scale(s, s, 1)
        item.below:set_scale(s, s, 1)
    end
end

-- --- Pages ------------------------------------------------------------------------------

function Menu:open(page)
    self:clear()
    self.page = page
    self.held = true -- a key that is still down from the game or the page before does not count
    maze.input.capture_mouse(false)
end

function Menu:close()
    self:clear()
    self.page = nil
    maze.input.capture_mouse(true)
end

function Menu:title()
    self:open("title")
    self.index = 1
    self:picture("shade", 640, 190, { size = { 1300, 420 } })
    self:words("Warm by Nightfall", 640, 168, 104, headline, "title")
    self:words("The evening round of the smallest stove", 640, 250, 27)
    local items = { { "Begin the evening", function()
        self:close()
        Game.world:new_game()
    end } }
    local progress = Game.world.read_progress()
    if progress then
        table.insert(items, 1, { "Go on from the last fire", function()
            maze.state.resume = progress
            self:leave()
        end })
    end
    items[#items + 1] = { "How to play", function() self:help("title") end }
    items[#items + 1] = { "Settings", function() self:settings("title") end }
    items[#items + 1] = { "Leave", function() maze.quit() end }
    self:picture("shade", 640, 384 + #items * 23, { size = { 560, 150 + #items * 54 } })
    self:list(items, 408, 46)
    local best = maze.save.read("best")
    if type(best) == "table" and tonumber(best.time) then self:words("Best time  " .. Game.clock(best.time), 640, 660, 23, grey) end
end

-- Loads the scene again.
function Menu:leave()
    self:clear()
    self.page = "leaving"
    Game.hud:fade(1, 0.3)
    self.leaving = 0.35
end

function Menu:pause()
    maze.scene.set_paused(true)
    Game.hud:show(false)
    self:open("pause")
    self.index = 1
    self:picture("panel", 640, 366, { size = { 560, 470 } })
    self:words("A short rest", 640, 190, 52, headline, "title")
    self:words("Time  " .. Game.clock(Game.time), 640, 242, 23, grey)
    self:list({
        { "Go on", function() self:resume() end },
        { "How to play", function() self:help("pause") end },
        { "Settings", function() self:settings("pause") end },
        { "Back to the last fire", function()
            self:resume()
            Game.world:again()
        end },
        { "Back to the title", function() self:leave() end },
    }, 300, 50)
end

function Menu:resume()
    self:close()
    Game.hud:show(Game.running())
    maze.scene.set_paused(false)
end

function Menu:help(from)
    self:open("help")
    self.back = from
    self.index = 1
    self:picture("panel", 640, 360, { size = { 900, 560 } })
    self:words("How to play", 640, 128, 48, headline, "title")
    local rows = {
        { "Walk", "W A S D or arrow keys", "Left stick" }, { "Look", "Mouse", "Right stick" }, { "Jump", "Space (hold: higher)", "A" },
        { "Warm breath", "F or left mouse button", "X" }, { "Take, put down, use", "E or right mouse button", "B" }, { "Pause", "Escape or P", "Start" },
    }
    for i, row in ipairs(rows) do
        for k, x in ipairs({ 230, 500, 890 }) do self:words(row[k], x, 178 + i * 40, 22, k == 1 and gold or cream, nil, { pivot = { 0, 0.5 } }) end
    end
    self:words("Three breaths melt ice and warm a cold machine.\nA fire bowl gives back all embers.", 640, 496, 22, grey)
    self:list({ { "Back", function() self:go_back() end } }, 580, 50)
end

function Menu:go_back()
    if self.back == "pause" then self:pause() else self:title() end
end

function Menu:settings(from)
    self:open("settings")
    self.back = from
    self.index = 1
    local s = Game.settings
    self:picture("panel", 640, 380, { size = { 640, 520 } })
    self:words("Settings", 640, 174, 48, headline, "title")
    local function number(name, key, low, high)
        return { function() return string.format("%s   < %d >", name, s[key]) end, function() s[key] = s[key] >= high and low or s[key] + 1 end,
            function(d) s[key] = math.floor(maze.math.clamp(s[key] + d, low, high)) end }
    end
    local function switch(name, key)
        local function flip() s[key] = not s[key] end
        return { function() return name .. "   < " .. (s[key] and "on" or "off") .. " >" end, flip, flip }
    end
    -- The window keeps its own state: the player can also press F11 or Alt+Enter.
    local function full_screen()
        return { function() return "Full screen   < " .. (maze.window.fullscreen() and "on" or "off") .. " >" end,
            function() Game.set_fullscreen(not maze.window.fullscreen()) end, function() Game.set_fullscreen(not maze.window.fullscreen()) end }
    end
    local items = { number("Music", "music", 0, 10), number("Sounds", "sound", 0, 10), number("Camera speed", "look", 1, 10), switch("Look upside down", "invert"), switch("Camera shake", "shake") }
    local names = { "low", "medium", "high" }
    local place = { low = 1, medium = 2, high = 3 }
    items[#items + 1] = { function() return "Picture quality   < " .. s.quality .. " >" end, function() s.quality = names[place[s.quality] % 3 + 1] end,
        function(d) s.quality = names[math.max(1, math.min(3, place[s.quality] + d))] end }
    if maze.window and maze.window.set_fullscreen then items[#items + 1] = full_screen() end
    items[#items + 1] = switch("Vertical sync", "vsync")
    items[#items + 1] = { "Back", function() self:leave_settings() end }
    self:list(items, 236, 43, 27)
end

function Menu:leave_settings()
    Game.save_settings()
    self:go_back()
end

function Menu:cold()
    self:open("cold")
    self.index = 1
    Game.hud:show(false)
    self:picture("shade", 640, 230, { size = { 1100, 360 } })
    self:picture("shade", 640, 464, { size = { 760, 260 } })
    self:words("Your fire went out", 640, 210, 68, { 190, 214, 255, 255 }, "title")
    self:words(Game.stage > 0 and "Somewhere behind you, a bowl is still burning." or "Good that the stove house is near.", 640, 276, 26)
    self:list({
        { Game.stage > 0 and "Warm up at the last fire" or "Warm up at home", function()
            self:close()
            Game.world:again()
        end },
        { "Back to the title", function() self:leave() end },
    }, 440, 50)
end

function Menu:results(old_best, is_best, lanterns)
    self:open("results")
    self.index = 1
    local all = Game.lanterns == lanterns
    self:picture("panel", 640, 372, { size = { 640, 500 }, color = { 255, 255, 255, 235 } })
    self:words("Good night, Upper Thaw", 640, 176, 48, headline, "title")
    local rows = {
        { "Your time", Game.clock(Game.time), gold },
        { is_best and (old_best and "New best! Before" or "Best time") or "Best time", Game.clock(old_best or Game.time), cream },
        { "Lanterns", string.format("%d of %d", Game.lanterns, lanterns), all and gold or cream },
        { "Falls", tostring(Game.falls), cream },
    }
    for i, row in ipairs(rows) do
        self:words(row[1], 420, 200 + i * 46, 26, cream, nil, { pivot = { 0, 0.5 } })
        self:words(row[2], 860, 200 + i * 46, 28, row[3], nil, { pivot = { 1, 0.5 } })
    end
    self:words(all and "Every lantern shines. Fenn could not be prouder." or "Thank you for playing.", 640, 440, 23, grey)
    self:list({
        { "Another evening", function()
            maze.state.start_at_once = true
            self:leave()
        end },
        { "Back to the title", function() self:leave() end },
    }, 504, 50)
end

-- --- Input ------------------------------------------------------------------------------

function Menu:on_update(dt)
    if self.page then self.lost_focus = nil end
    self:read_direction(dt)
    if self.leaving then
        self.leaving = self.leaving - dt
        if self.leaving <= 0 then
            self.leaving = nil
            maze.scene.load("scenes/mountain")
        end
    elseif self.items then
        self:choose()
    elseif not self.page and Game.mode == "play" and not Game.world.hit_pause then
        if Controls.pressed("pause") or self.lost_focus then
            self:pause()
        elseif not maze.input.mouse_captured() and (Controls.pressed("breath") or Controls.pressed("use")) then
            -- After a change of windows a click takes the mouse again.
            maze.input.capture_mouse(true)
        end
    end
end

-- Keys, cross and stick choose. After a short while it goes on by itself. self.side and self.down are -1, 0 or 1.
function Menu:read_direction(dt)
    local x, y = Controls.menu_direction()
    self.side, self.down = 0, 0
    if x == 0 and y == 0 then self.held = false end
    if x ~= self.direction[1] or y ~= self.direction[2] then
        self.direction[1], self.direction[2] = x, y
        self.repeat_in = 0.42
        if not self.held then self.side, self.down = x, y end
    elseif not self.held and (x ~= 0 or y ~= 0) then
        self.repeat_in = self.repeat_in - dt
        if self.repeat_in <= 0 then
            self.repeat_in = 0.13
            self.side, self.down = x, y
        end
    end
end

function Menu:choose()
    local before, side = self.index, self.side
    if self.down ~= 0 then self.index = (self.index - 1 + self.down) % #self.items + 1 end
    if side ~= 0 and self.items[self.index][3] then
        self.items[self.index][3](side)
        Game.apply_settings()
        Game.sound_here("menu_move")
        self:mark()
        return
    end
    -- The mouse only counts when it moves.
    local mx, my = maze.input.mouse_screen()
    local width, height = maze.camera.screen_size()
    mx, my = mx - (width - 1280) / 2, my - (height - 720) / 2
    local moved = self.mouse_x and (mx ~= self.mouse_x or my ~= self.mouse_y)
    self.mouse_x, self.mouse_y = mx, my
    local over
    for i, item in ipairs(self.items) do
        if math.abs(mx - 640) < 240 and math.abs(my - item.y) < self.gap / 2 then over = i end
    end
    local clicked = over and Controls.pressed("click")
    if over and (moved or clicked) then self.index = over end
    if self.index ~= before then
        Game.sound_here("menu_move")
        self:mark()
    end
    if clicked or Controls.pressed("confirm") then
        Game.sound_here("menu_choose")
        local chosen = self.items[self.index]
        chosen[2]()
        if chosen[3] and self.items then
            Game.apply_settings()
            self:mark()
        end
    elseif Controls.pressed("back") then
        if self.page == "pause" then
            self:resume()
        elseif self.page == "help" then
            self:go_back()
        elseif self.page == "settings" then
            self:leave_settings()
        end
    end
end

return Menu

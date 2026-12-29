-- Title, choice of the livery, settings, pause and results. Works with keys, gamepad and mouse.
local Controls = require("scripts/controls")
local Game = require("scripts/game")
local Stage = require("scripts/stage")

local Menu = {}
local cream, gold, grey, dark = { 255, 246, 226, 255 }, { 255, 196, 84, 255 }, { 206, 196, 176, 255 }, { 22, 16, 12, 255 }
local green, red = { 132, 224, 128, 255 }, { 255, 116, 92, 255 }
-- Pages are made for 1280 x 720. Those at the left stay at the left edge of a larger screen, the others in the middle.
local left, middle = { 0, 0.5 }, { 0.5, 0.5 }
local race

function Menu.start(main)
    race = main
    Menu.parts, Menu.items, Menu.page = {}, nil, nil
    Menu.direction, Menu.repeat_in, Menu.side, Menu.down = { 0, 0 }, 0, 0, 0
end

-- --- Drawing ----------------------------------------------------------------------------

function Menu.words(text, x, y, size, color, pivot, align)
    local function one(dx, dy, c, layer)
        local e = maze.create({ name = "menu", components = { Transform = { position = { x + dx, y + dy, 0 } },
            Text = { text = text, font = "fonts/main", size = size, space = "screen", layer = layer, color = c, pivot = pivot or { 0.5, 0.5 }, align = align or "center", anchor = Menu.anchor } } })
        Menu.parts[#Menu.parts + 1] = e
        return e
    end
    local below = one(size * 0.04 + 0.8, size * 0.055 + 1, dark, 41)
    return one(0, 0, color or cream, 42), below
end

function Menu.picture(texture, x, y, w, h, color)
    local e = maze.create({ name = "menu", components = { Transform = { position = { x, y, 0 } },
        Sprite = { texture = "ui/" .. texture, size = { w, h }, space = "screen", layer = 40, anchor = Menu.anchor, color = color } } })
    Menu.parts[#Menu.parts + 1] = e
    return e
end

function Menu.clear()
    for _, e in ipairs(Menu.parts) do e:destroy() end
    Menu.parts, Menu.items = {}, nil
end

-- items: { text or function, what to do, what left and right do }
function Menu.list(items, x, y, gap, size, pivot)
    Menu.items, Menu.gap, Menu.x, Menu.at_left = items, gap, x, pivot ~= nil
    Menu.index = math.min(Menu.index or 1, #items)
    for i, item in ipairs(items) do
        item.y = y + (i - 1) * gap
        item.entity, item.below = Menu.words(Menu.label(item), x, item.y, size, nil, pivot, pivot and "left")
    end
    Menu.mark()
end

function Menu.label(item) return type(item[1]) == "function" and item[1]() or item[1] end

function Menu.mark()
    for i, item in ipairs(Menu.items) do
        local on = i == Menu.index
        local s = on and 1.09 or 1
        item.entity:set("Text", { color = on and gold or cream, text = Menu.label(item) })
        item.below:set("Text", { text = Menu.label(item) })
        item.entity:set_scale(s, s, 1)
        item.below:set_scale(s, s, 1)
    end
end

-- --- Pages ------------------------------------------------------------------------------

function Menu.open(page, anchor, index)
    Menu.clear()
    Menu.page, Menu.anchor, Menu.index = page, anchor, index or 1
    Menu.age = 0
    Menu.held = true -- a key that is still down from the page before does not count
end

function Menu.close()
    Menu.clear()
    Menu.page = nil
end

local place = { 0, 0.5 }

function Menu.title(index)
    Menu.open("title", left, index)
    Menu.picture("side", 330, 360, 660, 1200)
    Menu.words("Kadamati", 70, 148, 112, gold, place, "left")
    Menu.words("Rally", 74, 232, 66, cream, place, "left")
    Menu.words("Tea hills, forest mud and rice fields after the rain", 76, 288, 21, grey, place, "left")
    Menu.list({
        { "Drive", function() race:begin() end },
        { function() return "Car   < " .. Game.bird_names[Game.settings.bird] .. " >" end, function() Menu.garage() end, function(d) Menu.next_bird(d) end },
        { function() return "Time   < " .. Game.time_names[Game.settings.time] .. " >" end, function() Menu.next_time(1) end, function(d) Menu.next_time(d) end },
        { "Settings", function() Menu.settings("title") end },
        { "How to drive", function() Menu.help("title") end },
        { "Leave", function() maze.quit() end },
    }, 76, 356, 46, 31, place)
    if race.best then Menu.words("Best time   " .. Game.clock(race.best.time), 76, 662, 23, grey, place, "left") end
end

local function next_of(list, value, d)
    for i, v in ipairs(list) do if v == value then return list[(i - 1 + d) % #list + 1] end end
    return list[1]
end

function Menu.next_bird(d)
    Game.settings.bird = next_of(Game.birds, Game.settings.bird, d)
    race:look()
    Game.save_settings()
end

function Menu.next_time(d)
    Game.settings.time = next_of(Game.times, Game.settings.time, d)
    race:look()
    Game.save_settings()
end

-- The car stands still and the camera goes around it.
function Menu.garage()
    Menu.open("garage", left)
    race:place(Stage.start - 8)
    Menu.picture("side", 330, 360, 660, 1200)
    Menu.words("The car", 70, 148, 76, gold, place, "left")
    Menu.words("The Shalik is small, light and drives with all four wheels.\nEach livery is a bird of the Kadamati hills.", 76, 226, 21, grey, place, "left")
    local text, below
    local function show()
        local words = "Named after " .. Game.bird_words[Game.settings.bird]
        text:set("Text", { text = words })
        below:set("Text", { text = words })
    end
    Menu.list({
        { function() return "Livery   < " .. Game.bird_names[Game.settings.bird] .. " >" end, function() Menu.next_bird(1) show() end, function(d) Menu.next_bird(d) show() end },
        { "Back", function() Menu.leave_garage() end },
    }, 76, 330, 50, 33, place)
    text, below = Menu.words("", 76, 460, 24, cream, place, "left")
    show()
end

function Menu.leave_garage()
    race:title()
    Menu.title(2)
end

function Menu.pause()
    maze.scene.set_paused(true)
    Menu.open("pause", middle)
    Menu.picture("panel", 640, 366, 520, 470)
    Menu.words("Pause", 640, 184, 58, gold)
    Menu.words(Game.clock(race.time), 640, 236, 24, grey)
    Menu.list({
        { "Go on", function() Menu.resume() end },
        { "Start again", function() race:begin() end },
        { "Settings", function() Menu.settings("pause") end },
        { "How to drive", function() Menu.help("pause") end },
        { "Back to the title", function() race:title() end },
    }, 640, 304, 50, 31)
end

function Menu.resume()
    Menu.close()
    maze.scene.set_paused(false)
end

function Menu.help(from)
    Menu.open("help", middle)
    Menu.back = from
    Menu.picture("panel", 640, 360, 940, 600)
    Menu.words("How to drive", 640, 108, 50, gold)
    local rows = {
        { "Throttle, brake", "W, S or arrow keys", "Right, left trigger" }, { "Steer", "A, D or arrow keys", "Left stick" }, { "Handbrake", "Space", "A or B" },
        { "Back to the road", "R", "X or Back" }, { "Camera", "C", "Y" }, { "Headlights", "L", "Cross up" }, { "Pause", "Escape or P", "Start" },
    }
    for i, row in ipairs(rows) do
        for k, x in ipairs({ 214, 510, 850 }) do Menu.words(row[k], x, 142 + i * 36, 23, k == 1 and gold or cream, place, "left") end
    end
    Menu.words("The signs above call the next bend: 1 is slow, 6 is fast, and the colour says how dangerous it is.\nPull the handbrake for a moment to turn into a tight bend. Holding the throttle ends the slide.\nMud and grass hold less than gravel. Deep water stops you.", 640, 486, 21, grey)
    Menu.list({ { "Back", function() Menu.go_back() end } }, 640, 592, 50, 31)
end

function Menu.go_back()
    if Menu.back == "pause" then Menu.pause() else Menu.title(Menu.page == "help" and 5 or 4) end
end

function Menu.settings(from)
    Menu.open("settings", middle)
    Menu.back = from
    local s = Game.settings
    Menu.picture("panel", 640, 372, 660, 610)
    Menu.words("Settings", 640, 116, 50, gold)
    local function number(name, key)
        return { function() return string.format("%s   < %d >", name, s[key]) end, function() s[key] = s[key] >= 10 and 0 or s[key] + 1 end,
            function(d) s[key] = math.floor(maze.math.clamp(s[key] + d, 0, 10)) end }
    end
    local function switch(name, key)
        local function flip() s[key] = not s[key] end
        return { function() return name .. "   < " .. (s[key] and "on" or "off") .. " >" end, flip, flip }
    end
    local names = { "low", "medium", "high" }
    -- The window keeps its own state: the player can also press F11 or Alt+Enter.
    local function full() Game.set_fullscreen(not maze.window.fullscreen()) end
    Menu.list({
        number("Music", "music"), number("Sounds", "sound"), number("Engine", "engine"),
        { function() return "Picture quality   < " .. s.quality .. " >" end, function() s.quality = next_of(names, s.quality, 1) end, function(d) s.quality = next_of(names, s.quality, d) end },
        { function() return "Full screen   < " .. (maze.window.fullscreen() and "on" or "off") .. " >" end, full, full },
        switch("Vertical sync", "vsync"), switch("Camera shake", "shake"), switch("Car of the best run", "ghost"), switch("Calls of the co-driver", "calls"),
        { "Back", function() Menu.leave_settings() end },
    }, 640, 176, 44, 28)
end

function Menu.leave_settings()
    Game.save_settings()
    Menu.go_back()
end

function Menu.results(r)
    Menu.open("results", middle)
    Menu.picture("panel", 640, 372, 640, 560)
    Menu.words(r.new and "Best time!" or "Finish", 640, 138, 58, gold)
    Menu.words(Game.clock(r.time), 640, 208, 64)
    if r.old then Menu.words((r.new and "before  " or "best  ") .. Game.clock(r.old) .. "    " .. Game.difference(r.time - r.old), 640, 256, 24, r.new and green or red) end
    local before = 0
    local rows = { "Tea garden", "Forest", "Hill and rice" }
    for i, split in ipairs(r.splits) do
        Menu.words(rows[i], 420, 268 + i * 34, 25, cream, place, "left")
        Menu.words(Game.clock(split - before), 860, 268 + i * 34, 25, cream, { 1, 0.5 })
        before = split
    end
    Menu.words("Village", 420, 404, 25, cream, place, "left")
    Menu.words(Game.clock(r.time - before), 860, 404, 25, cream, { 1, 0.5 })
    if r.resets > 0 then Menu.words(r.resets == 1 and "once back on the road" or r.resets .. " times back on the road", 640, 444, 21, grey) end
    Menu.list({ { "Drive again", function() race:begin() end }, { "Back to the title", function() race:title() end } }, 640, 504, 52, 32)
end

-- --- Input ------------------------------------------------------------------------------

function Menu.update(dt)
    Menu.read_direction(dt)
    Menu.age = (Menu.age or 0) + dt
    if Menu.items then Menu.choose() end
end

-- Keys, cross and stick choose. After a short while it goes on by itself. Menu.side and Menu.down are -1, 0 or 1.
function Menu.read_direction(dt)
    local x, y = Controls.menu_direction()
    Menu.side, Menu.down = 0, 0
    if x == 0 and y == 0 then Menu.held = false end
    if x ~= Menu.direction[1] or y ~= Menu.direction[2] then
        Menu.direction[1], Menu.direction[2] = x, y
        Menu.repeat_in = 0.42
        if not Menu.held then Menu.side, Menu.down = x, y end
    elseif not Menu.held and (x ~= 0 or y ~= 0) then
        Menu.repeat_in = Menu.repeat_in - dt
        if Menu.repeat_in <= 0 then
            Menu.repeat_in = 0.13
            Menu.side, Menu.down = x, y
        end
    end
end

function Menu.choose()
    local before = Menu.index
    if Menu.down ~= 0 then Menu.index = (Menu.index - 1 + Menu.down) % #Menu.items + 1 end
    if Menu.side ~= 0 and Menu.items[Menu.index][3] then
        Menu.items[Menu.index][3](Menu.side)
        Game.apply_settings()
        Game.sound("menu_move", 0.6)
        Menu.mark()
        return
    end
    -- The mouse only counts when it moves.
    local mx, my = maze.input.mouse_screen()
    local width, height = maze.camera.screen_size()
    mx, my = mx - (width - 1280) * Menu.anchor[1], my - (height - 720) * Menu.anchor[2]
    local moved = Menu.mouse_x and (mx ~= Menu.mouse_x or my ~= Menu.mouse_y)
    Menu.mouse_x, Menu.mouse_y = mx, my
    local over
    local from, to = Menu.x - 230, Menu.x + 230
    if Menu.at_left then from, to = Menu.x - 20, Menu.x + 460 end
    for i, item in ipairs(Menu.items) do
        if mx > from and mx < to and math.abs(my - item.y) < Menu.gap / 2 then over = i end
    end
    -- Whoever still uses the handbrake at the finish does not start again by mistake.
    if Menu.page == "results" and Menu.age < 0.8 then return end
    local clicked = over and Controls.pressed("click")
    if over and (moved or clicked) then Menu.index = over end
    if Menu.index ~= before then
        Game.sound("menu_move", 0.6)
        Menu.mark()
    end
    if clicked or Controls.pressed("confirm") then
        Game.sound("menu_choose", 0.7)
        local chosen = Menu.items[Menu.index]
        chosen[2]()
        if chosen[3] and Menu.items then
            Game.apply_settings()
            for _, item in ipairs(Menu.items) do if item == chosen then Menu.mark() break end end
        end
    elseif Controls.pressed("back") then
        if Menu.page == "pause" then
            Menu.resume()
        elseif Menu.page == "help" then
            Menu.go_back()
        elseif Menu.page == "settings" then
            Menu.leave_settings()
        elseif Menu.page == "garage" then
            Menu.leave_garage()
        end
    end
end

return Menu

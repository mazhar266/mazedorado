-- What lies over the picture while driving: time, splits, calls of the co-driver, speed, gear, and the way to the finish.
-- The places are for a screen of 1280 x 720; in a window of another shape each thing stays with its anchor.
local Stage = require("scripts/stage")
local Game = require("scripts/game")
local Hud = {}

local top, top_right, middle, bottom_left, bottom_right, bottom = { 0.5, 0 }, { 1, 0 }, { 0.5, 0.5 }, { 0, 1 }, { 1, 1 }, { 0.5, 1 }
local cream, dark, gold, green, red = { 255, 246, 226, 255 }, { 22, 16, 12, 255 }, { 255, 196, 84, 255 }, { 132, 224, 128, 255 }, { 255, 116, 92, 255 }
local parts = {}

local function make(components, x, y, group)
    components.Transform = { position = { x, y, 0 } }
    local e = maze.create({ name = "hud", components = components })
    parts[#parts + 1] = { e, components.Sprite and "Sprite" or components.Shape and "Shape" or "Text", group }
    return e
end

local function picture(texture, x, y, layer, anchor, extra, group)
    local sprite = { texture = "ui/" .. texture, space = "screen", layer = layer, anchor = anchor }
    for k, v in pairs(extra or {}) do sprite[k] = v end
    return make({ Sprite = sprite }, x, y, group)
end

local function bar(x, y, w, h, color, layer, anchor, pivot, group)
    return make({ Shape = { size = { w, h }, color = color, space = "screen", layer = layer, anchor = anchor, pivot = pivot or { 0, 0.5 } } }, x, y, group)
end

-- Text with a dark copy behind it, so that it can be read on everything.
local function words(x, y, size, anchor, pivot, group)
    local function one(dx, dy, color, layer)
        return make({ Text = { font = "fonts/main", size = size, space = "screen", layer = layer, color = color, pivot = pivot or { 0.5, 0.5 }, anchor = anchor } }, x + dx, y + dy, group)
    end
    local both = { one(size * 0.045 + 0.8, size * 0.06 + 1, dark, 20), one(0, 0, cream, 21) }
    function both.set(text, color)
        if text ~= both.text then
            both.text = text
            both[1]:set("Text", { text = text })
            both[2]:set("Text", { text = text })
        end
        if color and color ~= both.color then
            both.color = color
            both[2]:set("Text", { color = color })
        end
    end
    function both.fade(alpha)
        local a = math.floor(255 * maze.math.clamp(alpha, 0, 1))
        if a == both.alpha then return end
        both.alpha = a
        local c = both.color or cream
        both[1]:set("Text", { color = { dark[1], dark[2], dark[3], a } })
        both[2]:set("Text", { color = { c[1], c[2], c[3], a } })
    end
    return both
end

local track_x, track_low, track_high = 40, 620, 200 -- the line that shows the way to the finish

function Hud.start()
    parts = {}
    Hud.time = words(640, 44, 46, top)
    Hud.split = words(640, 88, 27, top)
    Hud.best = words(1246, 40, 23, top_right, { 1, 0.5 })
    Hud.speed_shade = picture("shade", 1130, 640, 5, bottom_right, { size = { 420, 260 } })
    Hud.speed = words(1168, 636, 76, bottom_right, { 1, 0.5 })
    Hud.unit = words(1178, 654, 24, bottom_right, { 0, 0.5 })
    Hud.gear = words(1218, 610, 44, bottom_right)
    Hud.revs = {}
    for i = 1, 14 do Hud.revs[i] = bar(1010 + (i - 1) * 17, 690, 13, 12, { 90, 84, 74, 200 }, 20, bottom_right) end
    bar(track_x, (track_low + track_high) / 2, 5, track_low - track_high, { 22, 16, 12, 150 }, 8, bottom_left, { 0.5, 0.5 })
    for _, s in ipairs(Stage.checkpoints) do
        bar(track_x, track_low - (track_low - track_high) * (s - Stage.start) / (Stage.finish - Stage.start), 17, 4, gold, 9, bottom_left, { 0.5, 0.5 })
    end
    Hud.ghost_mark = make({ Shape = { shape = "circle", size = { 12, 12 }, color = { 140, 208, 255, 255 }, space = "screen", layer = 10, anchor = bottom_left } }, track_x, track_low)
    Hud.mark = make({ Shape = { shape = "circle", size = { 16, 16 }, color = { 255, 120, 60, 255 }, space = "screen", layer = 11, anchor = bottom_left } }, track_x, track_low)
    Hud.call_shade = picture("plate", 640, 214, 12, top, { size = { 210, 34 }, visible = false }, "call")
    Hud.call = { picture("call_6", 640, 154, 12, top, { size = { 80, 80 }, visible = false }, "call"), picture("call_6", 716, 164, 12, top, { size = { 50, 50 }, visible = false }, "call") }
    Hud.call_text = words(640, 214, 25, top)
    Hud.big = words(640, 278, 120, middle)
    Hud.note = words(640, 560, 30, bottom)
    Hud.black = bar(640, 360, 1280, 720, { 10, 8, 6, 255 }, 60, middle, { 0.5, 0.5 }, "own")
    Hud.vignette = picture("vignette", 640, 360, 1, middle, {}, "own")
    local function cover(w, h)
        Hud.black:set("Shape", { size = { w, h } })
        Hud.vignette:set("Sprite", { size = { w, h } })
    end
    cover(maze.camera.screen_size())
    maze.events.on("screen:resized", cover)
    Hud.dark, Hud.dark_goal = 1, 0
    Hud.split_time, Hud.note_time, Hud.big_time = 0, 0, 0
    Hud.shown, Hud.call_kind = {}, nil
    Hud.unit.set("km/h")
    Hud.show(false)
end

function Hud.show(on)
    Hud.on = on
    for _, p in ipairs(parts) do
        if not p[3] then p[1]:set(p[2], { visible = on }) end
    end
    if not on then Hud.show_call(nil) end
end

function Hud.say(text, seconds, color)
    Hud.note.set(text, color or cream)
    Hud.note_time = seconds
end

function Hud.shout(text, seconds, color)
    Hud.big.set(text, color or cream)
    Hud.big_time, Hud.big_all = seconds, seconds
end

function Hud.show_split(text, difference)
    Hud.split.set(text, difference and (difference <= 0 and green or red) or gold)
    Hud.split_time = 4
end

function Hud.fade(goal) Hud.dark_goal = goal end

local names = { jump = "Jump", ford = "Water", finish = "Finish" }
local function name_of(call)
    if names[call.kind] then return names[call.kind] end
    local side = call.kind == "left" and "Left" or "Right"
    if call.hairpin then return "Hairpin " .. side:lower() end
    return side .. " " .. call.grade .. (call.long and " long" or "")
end
local function picture_of(call)
    if names[call.kind] then return "ui/call_" .. call.kind end
    return call.hairpin and "ui/call_hairpin" or "ui/call_" .. call.grade
end

function Hud.show_call(call, after, distance)
    if call ~= Hud.call_now or after ~= Hud.after_now then
        Hud.call_now, Hud.after_now = call, after
        for i, c in ipairs({ call or false, after or false }) do
            if c then
                Hud.call[i]:set("Sprite", { visible = true, texture = picture_of(c), flip_x = c.kind == "right" })
            else
                Hud.call[i]:set("Sprite", { visible = false })
            end
        end
        Hud.call_shade:set("Sprite", { visible = call ~= nil })
    end
    Hud.call_text.set(call and name_of(call) .. (distance and distance > 12 and "  " .. distance // 10 * 10 .. " m" or "") or "")
end

function Hud.update(dt, race)
    if Hud.dark ~= Hud.dark_goal then
        Hud.dark = maze.math.approach(Hud.dark, Hud.dark_goal, dt * 2.6)
        Hud.black:set("Shape", { color = { 10, 8, 6, math.floor(255 * Hud.dark) }, visible = Hud.dark > 0 })
    end
    if maze.scene.paused() then return end
    Hud.split_time, Hud.note_time, Hud.big_time = Hud.split_time - dt, Hud.note_time - dt, Hud.big_time - dt
    Hud.split.fade(Hud.split_time * 2)
    Hud.note.fade(Hud.note_time * 2.5)
    Hud.big.fade(Hud.big_time * 3)
    if not Hud.on then return end
    local car = race.car
    Hud.time.set(Game.clock(race.time))
    local pace = tostring(math.floor(math.sqrt(car.vx * car.vx + car.vz * car.vz) * 3.6 + 0.5))
    Hud.speed.set(pace)
    Hud.gear.set(car.speed < -0.5 and "R" or tostring(car.gear), car.shift > 0 and gold or cream)
    local lit = math.floor(car.revs * 14 + 0.5)
    if lit ~= Hud.lit then
        Hud.lit = lit
        for i, e in ipairs(Hud.revs) do
            e:set("Shape", { color = i > lit and { 60, 54, 46, 190 } or i > 12 and { 255, 92, 66, 255 } or i > 9 and { 255, 196, 84, 255 } or { 236, 230, 214, 255 } })
        end
    end
    local function along(s) return track_low - (track_low - track_high) * maze.math.clamp((s - Stage.start) / (Stage.finish - Stage.start), 0, 1) end
    Hud.mark:set_position(track_x, along(car.s), 0)
    Hud.ghost_mark:set_position(track_x, race.ghost_s and along(race.ghost_s) or -60, 0)
end

return Hud

local Hud = {}
Hud.__index = Hud

local ink = { 29, 55, 80 }
local center = { .5, .5 }
local right = { 1, 0 }

local function screen(x, y, components)
    components.Transform = { position = { x, y, 0 } }
    return maze.create({ components = components })
end

local function sprite(name, x, y, w, h, layer, anchor)
    return screen(x, y, { Sprite = {
        texture = "images/" .. name, size = { w, h }, layer = layer, space = "screen", anchor = anchor or { 0, 0 }
    } })
end

local function text(label, x, y, size, layer, color, anchor)
    return screen(x, y, { Text = {
        text = label, font = "fonts/lilita", size = size, color = color, layer = layer,
        align = "center", pivot = center, space = "screen", anchor = anchor or center
    } })
end

local function resize()
    local w, h = maze.camera.screen_size()
    local scale = math.max(w/1280, h/720)
    maze.find("clouds"):set_scale(246*scale, 1, 139*scale)
end

function Hud.new(stage)
    local self = setmetatable({ stage = stage, hearts = {} }, Hud)
    resize()
    maze.events.on("screen:resized", resize)
    for i = 1, 3 do
        self.hearts[i] = sprite("heart", 5+43*i, 47, 44, 44, 1)
    end
    sprite("counter", 244, 47, 154, 56, 1)
    self.counter = text("", 272, 46, 24, 2, { 255, 249, 225 }, { 0, 0 })
    self:score()
    self.sound = sprite(maze.state.quiet and "mute" or "sound", 1163, 48, 54, 56, 20, right)
    self.pause = sprite("pause", 1230, 48, 54, 56, 20, right)
    self.title = sprite("title", 640, 50, 400, 70, 2, { .5, 0 })
    self.keys = sprite("guide", 640, 661, 580, 63, 2, { .5, 1 })
    return self
end

function Hud:score()
    self.counter:set("Text", { text = self.stage.score .. " / " .. self.stage.total })
    for i, heart in ipairs(self.hearts) do
        heart:set("Sprite", { texture = i <= self.stage.lives and "images/heart" or "images/empty" })
    end
end

function Hud:guide(progress)
    if progress == self.progress then return end
    self.progress = progress
    local tint = { 255, 255, 255, math.floor(255*(1-progress)) }
    self.keys:set("Sprite", { color = tint })
    self.title:set("Sprite", { color = tint })
end

function Hud:notice(message)
    local backing = sprite("button", 640, 62, 224, 55, 4, { .5, 0 })
    local label = text(message, 640, 58, 28, 5, ink, { .5, 0 })
    maze.timer.after(1.46, function()
        backing:destroy()
        label:destroy()
    end)
end

local qualities = { high = "medium", medium = "low", low = "high" }

function Hud:highlight()
    for i, button in ipairs(self.buttons) do
        button:set("Sprite", { color = i == self.selection and { 255, 201, 60 } or { 205, 235, 239 } })
    end
    self.graphics:set("Text", { text = "Graphics   /   " .. maze.graphics.get().quality })
end

function Hud:open(menu)
    self.menu, self.selection, self.buttons = menu, 1, {}
    self.mx, self.my = maze.input.mouse_screen()
    maze.scene.set_paused(true)
    local title, message = "Paused", "Follow the suns to the bell.\nJump on a beetle to bounce!"
    if menu ~= "pause" then
        title = menu == "won" and "Bell rung!" or "Out of hearts"
        if menu == "won" and self.stage.score == self.stage.total then title = "Perfect flight!" end
        message = self.stage.score .. " of " .. self.stage.total .. " suns collected"
    end
    self.pause:set("Sprite", { visible = menu == "pause", texture = "images/play" })
    self.panel = {
        screen(640, 360, { Shape = { size = { 16384, 16384 }, color = { 13, 31, 57, 134 }, anchor = center, space = "screen", layer = 9 } }),
        sprite("panel", 640, 360, 420, 374, 10, center),
        text(title, 640, 226, 47, 11, ink),
        text(message, 640, 294, 24, 11, ink)
    }
    for i, label in ipairs({ menu == "pause" and "Resume" or "Play again", "", menu == "pause" and "Restart stage" or "Quit" }) do
        local y = 304 + i*62
        self.buttons[i] = sprite("button", 640, y, 310, 54, 11, center)
        local caption = text(label, 640, y-3, 24, 12, ink)
        if i == 2 then self.graphics = caption end
        table.insert(self.panel, self.buttons[i])
        table.insert(self.panel, caption)
    end
    self:highlight()
end

function Hud:activate(i)
    if i == 2 then
        maze.graphics.set({ quality = qualities[maze.graphics.get().quality] })
        self:highlight()
    elseif i == 1 and self.menu == "pause" then
        for _, part in ipairs(self.panel) do part:destroy() end
        self.pause:set("Sprite", { texture = "images/pause" })
        self.menu = nil
        maze.scene.set_paused(false)
    elseif i == 3 and self.menu ~= "pause" then
        maze.quit()
    else
        maze.scene.load(maze.scene.current())
    end
end

function Hud:input()
    local pressed = maze.input.pressed
    local w, h = maze.camera.screen_size()
    local mx, my = maze.input.mouse_screen()
    local click = pressed("click")
    if pressed("mute") or (click and (mx-w+117)^2 + (my-48)^2 < 28^2) then
        maze.state.quiet = not maze.state.quiet
        self.sound:set("Sprite", { texture = maze.state.quiet and "images/mute" or "images/sound" })
        maze.audio.set_master_volume(maze.state.quiet and 0 or 1)
    elseif pressed("pause") or (click and (mx-w+50)^2 + (my-48)^2 < 28^2) then
        if not self.menu then self:open("pause")
        elseif self.menu == "pause" then self:activate(1) end
        return true
    elseif self.menu then
        local previous = self.selection
        local row = math.floor((my-h/2+56)/62+.5)
        if math.abs(mx-w/2) < 155 and row >= 1 and row <= 3 and math.abs(my-h/2+56-row*62) < 27 then
            if click then self:activate(row) return true end
            if mx ~= self.mx or my ~= self.my then self.selection = row end
        end
        self.mx, self.my = mx, my
        if pressed("up") then self.selection = (self.selection+1)%3+1 end
        if pressed("down") then self.selection = self.selection%3+1 end
        if previous ~= self.selection then self:highlight() end
        if pressed("confirm") then self:activate(self.selection) end
        return true
    end
end

return Hud

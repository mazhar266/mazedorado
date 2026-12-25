-- Everything on the screen: hearts, short messages, and one text box with a list of choices that is
-- used for talks, the bag and the menu. The game is paused while the box is open.
local game = require("scripts/game")
local items = require("scripts/items")
local dialogs = require("scripts/dialogs")

local Ui = { runs_when_paused = true }

local TEXT, YELLOW, DARK, BORDER = { 255, 255, 255 }, { 254, 231, 97 }, { 24, 20, 37, 235 }, { 139, 155, 180 }
local LINE = 16

local function panel(x, y, width, height, filled, layer)
    return maze.create({ components = {
        Transform = { position = { x, y } },
        Shape = {
            size = { width, height }, pivot = { 0, 0 }, color = filled and DARK or BORDER, filled = filled,
            layer = layer, space = "screen", visible = false,
        },
    } })
end

local function text(x, y, color, options)
    options = options or {}
    return maze.create({ components = {
        Transform = { position = { x, y } },
        Text = {
            font = "fonts/vt323", size = 16, color = color, layer = 32, space = "screen",
            wrap_width = options.wrap or 0, pivot = options.pivot or { 0, 0 },
        },
    } })
end

function Ui:on_start()
    self.hearts = {}
    for i = 1, game.MAX_HEALTH do
        self.hearts[i] = maze.create({ components = {
            Transform = { position = { 14 * i, 14 } },
            Sprite = { texture = "textures/heart", layer = 20, space = "screen" },
        } })
    end
    self.box = { panel(16, 186, 448, 72, true, 30), panel(16, 186, 448, 72, false, 31) }
    self.list = { panel(0, 0, 10, 10, true, 30), panel(0, 0, 10, 10, false, 31) }
    self.title = text(24, 190, YELLOW)
    self.body = text(24, 206, TEXT, { wrap = 432 })
    self.choices = {}
    for i = 1, 6 do self.choices[i] = text(0, 0, TEXT) end
    self.message = text(240, 40, YELLOW, { pivot = { 0.5, 0.5 } })
    self:refresh()
    maze.events.on("state_changed", function() self:refresh() end)
end

function Ui:refresh()
    local health = game.state().health
    for i, heart in ipairs(self.hearts) do
        heart:set("Sprite", { color = i <= health and { 255, 255, 255 } or { 40, 40, 60 } })
    end
end

-- A short message at the top that goes away by itself.
function Ui:toast(message)
    self.message:set("Text", { text = message })
    if self.toast_timer then maze.timer.cancel(self.toast_timer) end
    self.toast_timer = maze.timer.after(2.5, function() self.message:set("Text", { text = "" }) end)
end

-- True while the box is open, and until the end of the step in which it closed.
function Ui:busy()
    return self.open or self.closed_at == maze.time.now()
end

-- options: list of { label, function }. Without options, the next key press calls on_close.
function Ui:show(title, body, options, on_close)
    self.open = true
    self.fresh = true       -- the key press that opened the box must not close it
    self.options, self.on_close, self.selected = options or {}, on_close, 1
    self.full_text, self.shown = body, 0
    self.title:set("Text", { text = title })
    maze.scene.set_paused(true)
    for _, part in ipairs(self.box) do part:set("Shape", { visible = true }) end
    self:show_options(false)
end

function Ui:show_options(visible)
    visible = visible and #self.options > 0
    local width = 0
    for _, option in ipairs(self.options) do width = math.max(width, #option[1] * 7 + 28) end
    local height = #self.options * LINE + 10
    local x, y = 464 - width, 182 - height
    for _, part in ipairs(self.list) do
        part:set_position(x, y)
        part:set("Shape", { visible = visible, size = { width, height } })
    end
    for i, label in ipairs(self.choices) do
        local option = self.options[i]
        label:set_position(x + 8, y + 4 + (i - 1) * LINE)
        label:set("Text", {
            text = visible and option and (i == self.selected and "> " or "  ") .. option[1] or "",
            color = i == self.selected and YELLOW or TEXT,
        })
    end
end

function Ui:close()
    self.open = false
    self.closed_at = maze.time.now()
    self.options = {}
    for _, part in ipairs(self.box) do part:set("Shape", { visible = false }) end
    self:show_options(false)
    self.title:set("Text", { text = "" })
    self.body:set("Text", { text = "" })
    maze.scene.set_paused(false)
end

function Ui:talk(person)
    local dialog = dialogs[person]
    self:say(dialog, dialog.start())
end

function Ui:say(dialog, name)
    local line = dialog.lines[name]
    if line.action then line.action() end
    local options = {}
    for _, choice in ipairs(line.choices or {}) do
        options[#options + 1] = { choice[1], function()
            local target = choice[2]
            if type(target) == "function" then target = target() end
            self:say(dialog, target)
        end }
    end
    self:show(dialog.name, line.text, options, line.next and function() self:say(dialog, line.next) end)
end

function Ui:show_bag()
    local names = {}
    for name in pairs(game.state().items) do names[#names + 1] = name end
    table.sort(names)
    if #names == 0 then
        self:show("Bag", "Your bag is empty.")
        return
    end
    local options = {}
    for _, name in ipairs(names) do
        options[#options + 1] = { string.format("%s x%d", items[name].name, game.count(name)), function()
            self:show(items[name].name, game.use(name))
        end }
    end
    self:show("Bag", "Choose an item to use it.", options)
end

function Ui:show_menu()
    self:show("Menu", game.objective(), {
        { "Continue", function() self:close() end },
        { "Save", function() self:show("Menu", game.save()) end },
        { "Load", function()
            if not game.load() then self:show("Menu", "There is no saved game.") end
        end },
        { "Title screen", function() maze.scene.load("scenes/title") end },
    })
end

function Ui:player_fainted()
    maze.log.info("player fainted")
    local options = { { "Title screen", function() maze.scene.load("scenes/title") end } }
    if game.can_load() then table.insert(options, 1, { "Load the saved game", function() game.load() end }) end
    self.must_choose = true
    self:show("", "Everything goes dark ...", options)
end

function Ui:on_update(dt)
    if maze.scene.loading() then return end
    if not self.open then
        if self:busy() then return end
        if maze.input.pressed("menu") then self:show_menu() elseif maze.input.pressed("bag") then self:show_bag() end
        return
    end
    if self.fresh then
        self.fresh = false
        return
    end

    -- Text appears letter by letter; a key press shows all of it.
    local confirm = maze.input.pressed("interact")
    if self.shown < #self.full_text then
        self.shown = confirm and #self.full_text or math.min(#self.full_text, self.shown + 60 * dt)
        self.body:set("Text", { text = self.full_text:sub(1, math.floor(self.shown)) })
        if self.shown >= #self.full_text then self:show_options(true) end
        return
    end

    local count = #self.options
    if count > 0 then
        local move = (maze.input.pressed("down") and 1 or 0) - (maze.input.pressed("up") and 1 or 0)
        if move ~= 0 then
            self.selected = (self.selected - 1 + move) % count + 1
            maze.audio.play("sounds/select", { volume = 0.4 })
            self:show_options(true)
        end
    end
    if confirm then
        maze.audio.play("sounds/select", { volume = 0.6 })
        if count > 0 then
            self.options[self.selected][2]()
        elseif self.on_close then
            self.on_close()
        else
            self:close()
        end
    elseif (maze.input.pressed("menu") or maze.input.pressed("bag")) and not self.must_choose then
        self:close()
    end
end

return Ui

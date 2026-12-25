local game = require("scripts/game")

local Title = {}

function Title:on_start()
    self.options = { { "New game", game.new } }
    if game.can_load() then table.insert(self.options, 1, { "Continue", game.load }) end
    self.options[#self.options + 1] = { "Quit", maze.quit }
    self.selected = 1
    self:show()
end

function Title:show()
    local lines = {}
    for i, option in ipairs(self.options) do lines[i] = (i == self.selected and "> " or "  ") .. option[1] end
    maze.find("options"):set("Text", { text = table.concat(lines, "\n") })
end

function Title:on_update()
    if maze.scene.loading() then return end
    local move = (maze.input.pressed("down") and 1 or 0) - (maze.input.pressed("up") and 1 or 0)
    if move ~= 0 then
        self.selected = (self.selected - 1 + move) % #self.options + 1
        maze.audio.play("sounds/select", { volume = 0.4 })
        self:show()
    end
    if maze.input.pressed("interact") then self.options[self.selected][2]() end
end

return Title

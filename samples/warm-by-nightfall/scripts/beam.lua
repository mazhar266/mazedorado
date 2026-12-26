-- The light of the fourth fire. It goes west, from mirror to mirror, until something stops it.
local Game = require("scripts/game")
local Effects = require("scripts/effects")
local Beam = { properties = { stage = 4 } }

function Beam:on_start()
    self.x, self.y, self.z = self.entity:position()
    self.parts, self.shown = {}, {}
    for i = 1, 5 do
        self.parts[i] = maze.create({ name = "beam_part", components = {
            Transform = { position = { 0, -100, 0 } }, MeshRenderer = { model = "models/beam", visible = false, cast_shadows = false } } })
    end
    self.light = maze.create({ name = "beam_light", components = { Transform = { position = { 0, -100, 0 } }, PointLight = { color = { 255, 214, 140 }, intensity = 0, range = 8 } } })
    self.time = 0
end

function Beam:on_update(dt)
    if Game.stage < self.properties.stage then return end
    if not self.mirrors then
        self.mirrors, self.wall = maze.find_all("mirror"), maze.find("ice_wall")
        self.voice = maze.audio.play("sounds/beam", { x = self.x - 7, y = self.y, z = self.z - 4, loop = true, volume = 0.22, min_distance = 3, max_distance = 24 })
    end
    self.time = self.time + dt
    local x, z, dx, dz = self.x, self.z, -1, 0
    local last, on_wall
    local width = 0.5 + 0.06 * math.sin(self.time * 12)
    for i = 1, #self.parts do
        local part, length = self.parts[i], 0
        if dx then
            length = 18
            local next_mirror
            for _, entity in ipairs(self.mirrors) do
                local m = entity:script()
                local along = (m.x - x) * dx + (m.z - z) * dz
                local aside = math.abs((m.x - x) * dz - (m.z - z) * dx)
                if m ~= last and aside < 0.5 and along > 0.4 and along < length then next_mirror, length = m, along end
            end
            local wall = not next_mirror and self.wall and self.wall:valid() and dz < 0 and math.abs(x - self.wall:script().x) < 4
            if wall then length, on_wall = (z - self.wall:script().z) - 0.6, true end
            part:set_position(x, self.y, z)
            part:set_rotation(0, dx ~= 0 and (dx < 0 and 90 or -90) or (dz < 0 and 0 or 180), 0)
            part:set_scale(width, width, length)
            x, z = x + dx * length, z + dz * length
            if next_mirror then
                dx, dz = next_mirror:reflect(dx, dz)
                last = next_mirror
            else
                dx, dz = nil, nil
            end
        end
        if self.shown[i] ~= (length > 0) then
            self.shown[i] = length > 0
            part:set("MeshRenderer", { visible = length > 0 })
        end
    end
    self.light:set_position(x, self.y, z)
    self.light:set("PointLight", { intensity = 9 })
    self.wait = (self.wait or 0) - dt
    if self.wait <= 0 then
        self.wait = 0.12
        Effects.add("spark", x, self.y, z, Game.random(-1, 1), Game.random(0, 1.6), Game.random(-1, 1), 0.7, 0.5, -2)
    end
    if on_wall then self.wall:call("shine", dt) end
end

return Beam

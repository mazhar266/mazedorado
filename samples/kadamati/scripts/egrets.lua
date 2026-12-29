-- White birds stand in the rice and fly away when the car comes.
local Track = require("scripts/track")
local Exact = require("scripts/exact")
local Game = require("scripts/game")
local Egrets = {}
local groups = { { 1668, 22, 5 }, { 1735, -26, 4 }, { 1812, 24, 6 }, { 1905, -22, 5 }, { 1990, 25, 4 } } -- metre, to the right, how many
local height = 9.95 -- of the fields

function Egrets.start()
    Egrets.all = {}
    for _, g in ipairs(groups) do
        local x, _, z, yaw = Track.at(g[1])
        local fx, fz = Exact.forward(yaw)
        for _ = 1, g[3] do
            local along, side = Game.random(-9, 9), g[2] + Game.random(-6, 6)
            local bird = { x = x + fx * along - fz * side, z = z + fz * along + fx * side, side = g[2] > 0 and 1 or -1, road = yaw, phase = Game.random(0, 6), turn = Game.random(0, 360), pace = Game.random(0.85, 1.2) }
            bird.entity = maze.create({ name = "egret", components = { Transform = { position = { bird.x, height + 0.45, bird.z }, rotation = { 0, bird.turn, 0 } },
                MeshRenderer = { model = "models/egret", materials = { "materials/cloth" }, draw_distance = 200 } } })
            Egrets.all[#Egrets.all + 1] = bird
        end
    end
end

function Egrets.reset()
    for _, b in ipairs(Egrets.all) do
        if b.time then
            b.time = nil
            b.entity:teleport(b.x, height + 0.45, b.z)
            b.entity:set_rotation(0, b.turn, 0)
            b.entity:set_scale(1, 1, 1)
        end
    end
end

function Egrets.update(car, dt)
    if car.s < 1500 or car.s > 2200 then return end
    for _, b in ipairs(Egrets.all) do
        if b.time then
            b.time = b.time + dt
            local t = b.time * b.pace
            if t < 14 then
                local yaw = b.road - b.side * (50 + 20 * math.sin(b.phase)) + 12 * math.sin(t * 0.7 + b.phase)
                local fx, _, fz = maze.math.forward(yaw, 0)
                local far = 1.5 * t * t / (1 + 0.16 * t)
                b.entity:set_position(b.x + fx * far, height + 0.45 + math.min(16, 1.9 * t) + 0.12 * math.sin(t * 9 + b.phase), b.z + fz * far)
                b.entity:set_rotation(8, yaw, 0)
                b.entity:set_scale(1, 0.1 + 1.5 * math.sin(t * 11 + b.phase), 1) -- the wings go up and down
            end
        elseif maze.math.length(b.x - car.x, b.z - car.z) < 46 then
            b.time = -Game.random(0, 0.35)
        end
    end
end

return Egrets

-- Steam, sparks and splinters. A few entities of each kind are used again and again, so that nothing is made while playing.
local Game = require("scripts/game")
local Effects = {}

-- Fields of ParticleEmitter3D. Size, speed and number come with each call.
local kinds = {
    steam = {
        count = 14, pool = {}, emitter = {
            rate = 0, max_particles = 60, spread = 80, speed_random = 0.7, lifetime = 1.0, lifetime_random = 0.45, gravity = -0.9, drag = 2.4,
            size_random = 0.45, color_start = { 246, 249, 255, 74 }, color_end = { 236, 242, 255, 0 }, fade_in = 0.15, lit = true, intensity = 1.5, softness = 0.35,
        },
    },
    sparks = {
        count = 8, pool = {}, emitter = {
            rate = 0, max_particles = 80, spread = 65, speed_random = 0.7, lifetime = 1.1, lifetime_random = 0.6, gravity = 4, drag = 0.6,
            size_start = 0.075, size_end = 0.02, size_random = 0.5, stretch = 0.035, color_start = { 255, 214, 130, 255 }, color_end = { 255, 90, 20, 60 },
            fade_in = 0, blend = "additive", intensity = 5, softness = 0,
        },
    },
}
local shards = {}

function Effects.start()
    for name, kind in pairs(kinds) do
        kind.pool, kind.next = {}, 1
        for i = 1, kind.count do
            kind.pool[i] = maze.create({ name = name, components = { Transform = { position = { 0, -200, 0 } }, ParticleEmitter3D = kind.emitter } })
        end
        kind.trigger = 0
    end
    shards = { next = 1 }
    for i = 1, 26 do
        local entity = maze.spawn("prefabs/shard", { y = -200 })
        entity:set("MeshRenderer", { visible = false })
        shards[i] = { entity = entity, life = 0 }
    end
end

-- A burst: `fields` are those of ParticleEmitter3D that this one needs.
function Effects.burst(name, x, y, z, count, fields)
    local kind = kinds[name]
    local entity = kind.pool[kind.next]
    kind.next = kind.next % #kind.pool + 1
    kind.trigger = kind.trigger + 1
    fields.burst, fields.trigger = count, kind.trigger
    entity:teleport(x, y, z)
    entity:set("ParticleEmitter3D", fields)
end

local up, dot, wide = { 0, 1, 0 }, { 0, 0, 0 }, 80

-- Round steam that goes to all sides and up.
function Effects.cloud(x, y, z, count, size, speed)
    Effects.burst("steam", x, y, z, math.ceil(count * 2.2), {
        box = dot, direction = up, spread = wide, speed = speed * 1.2, lifetime = 1.1, size_start = size * 0.8, size_end = size * 2.4 })
end

-- Steam in one direction; `box` is where it begins, `spread` in degrees.
function Effects.steam(x, y, z, count, size, dx, dy, dz, speed, lifetime, spread, box)
    Effects.burst("steam", x, y, z, count, {
        box = box or dot, direction = { dx, dy, dz }, spread = spread, speed = speed, lifetime = lifetime, size_start = size * 0.6, size_end = size * 2.2 })
end

function Effects.sparks(x, y, z, count, speed, dx, dy, dz, spread)
    Effects.burst("sparks", x, y, z, count, { direction = dx and { dx, dy, dz } or up, spread = spread or 65, speed = speed * 1.5 })
end

-- Splinters of ice are small models: they turn and fall.
local r = Game.random
function Effects.shards(x, y, z, count)
    for _ = 1, count do
        local p = shards[shards.next]
        shards.next = shards.next % #shards + 1
        p.x, p.y, p.z = x + r(-0.6, 0.6), y + r(-0.5, 0.6), z + r(-0.6, 0.6)
        p.vx, p.vy, p.vz = r(-3, 3), r(1.5, 5), r(-3, 3)
        p.size, p.life, p.age, p.turn, p.spin = r(0.7, 1.7), r(0.6, 1.1), 0, r(0, 360), r(-200, 200)
        p.entity:set("MeshRenderer", { visible = true })
        p.entity:teleport(p.x, p.y, p.z)
    end
end

function Effects.update(dt)
    for i = 1, #shards do
        local p = shards[i]
        if p.life > 0 then
            p.age = p.age + dt
            if p.age >= p.life then
                p.life = 0
                p.entity:set("MeshRenderer", { visible = false })
            else
                p.vy = p.vy - 13 * dt
                p.x, p.y, p.z = p.x + p.vx * dt, p.y + p.vy * dt, p.z + p.vz * dt
                p.turn = p.turn + p.spin * dt
                local s = p.size * (1 - p.age / p.life)
                p.entity:set_position(p.x, p.y, p.z)
                p.entity:set_rotation(p.turn, p.turn * 0.7, 0)
                p.entity:set_scale(s, s, s)
            end
        end
    end
end

return Effects

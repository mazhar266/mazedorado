-- Steam, smoke, sparks and splinters. A fixed number of entities is used again and again.
local Game = require("scripts/game")
local Effects = {}

local kinds = {
    puff = { prefab = "prefabs/puff", count = 34 },
    smoke = { prefab = "prefabs/smoke", count = 24 },
    spark = { prefab = "prefabs/spark", count = 44 },
    shard = { prefab = "prefabs/shard", count = 26 },
}
local pools = {}

function Effects.start()
    pools = {}
    for name, kind in pairs(kinds) do
        local pool = { next = 1 }
        for i = 1, kind.count do
            local entity = maze.spawn(kind.prefab, { y = -200 })
            entity:set("MeshRenderer", { visible = false })
            pool[i] = { entity = entity, life = 0 }
        end
        pools[name] = pool
    end
end

-- `size` is the largest size, `rise` the acceleration upwards.
function Effects.add(kind, x, y, z, vx, vy, vz, size, life, rise)
    local pool = pools[kind]
    if not pool then return end
    local p = pool[pool.next]
    pool.next = pool.next % #pool + 1
    p.x, p.y, p.z, p.vx, p.vy, p.vz = x, y, z, vx, vy, vz
    p.size, p.life, p.age, p.rise = size, life, 0, rise or 0
    p.turn = Game.random(0, 360)
    p.spin = Game.random(-200, 200)
    p.entity:set("MeshRenderer", { visible = true })
    p.entity:set_scale(size * 0.3, size * 0.3, size * 0.3)
    p.entity:teleport(x, y, z)
end

function Effects.update(dt)
    for name, pool in pairs(pools) do
        local soft = name == "puff" or name == "smoke"
        for i = 1, #pool do
            local p = pool[i]
            if p.life > 0 then
                p.age = p.age + dt
                local t = p.age / p.life
                if t >= 1 then
                    p.life = 0
                    p.entity:set("MeshRenderer", { visible = false })
                else
                    p.vy = p.vy + p.rise * dt
                    if soft then
                        local slow = 1 - 2.2 * dt
                        p.vx, p.vz = p.vx * slow, p.vz * slow
                    end
                    p.x, p.y, p.z = p.x + p.vx * dt, p.y + p.vy * dt, p.z + p.vz * dt
                    p.turn = p.turn + p.spin * dt
                    local s = soft and p.size * (0.3 + 0.7 * math.min(1, t * 3)) * (t < 0.5 and 1 or (1 - t) * 2) or p.size * (1 - t)
                    p.entity:set_position(p.x, p.y, p.z)
                    p.entity:set_rotation(p.turn, p.turn * 0.7, 0)
                    p.entity:set_scale(s, s, s)
                end
            end
        end
    end
end

local r = Game.random

function Effects.cloud(x, y, z, count, size, speed)
    for _ = 1, count do
        Effects.add("puff", x, y, z, r(-speed, speed), r(0.2, speed * 0.7), r(-speed, speed), size * r(0.6, 1.2), r(0.5, 1.0), 0.6)
    end
end

function Effects.sparks(x, y, z, count, speed)
    for _ = 1, count do
        Effects.add("spark", x, y, z, r(-speed, speed), r(speed * 0.4, speed * 1.4), r(-speed, speed), r(0.6, 1.5), r(0.6, 1.4), -4)
    end
end

function Effects.shards(x, y, z, count)
    for _ = 1, count do
        Effects.add("shard", x + r(-0.6, 0.6), y + r(-0.5, 0.6), z + r(-0.6, 0.6), r(-3, 3), r(1.5, 5), r(-3, 3), r(0.7, 1.7), r(0.6, 1.1), -13)
    end
end

return Effects

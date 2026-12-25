-- Rules that every fighter shares: who can hit whom, and what a hit does.
--
-- A fighter stands on the street at (x, y); y is also its depth. `z` is its height above the street. There are no
-- physics bodies: a hit is a comparison of ranges in x, y and z, which is easy to tune for this kind of game.
local combat = {}

combat.top, combat.bottom = 108, 228   -- the part of the street one can walk on
combat.gravity = 750

-- Dinosaurs belong to nobody: they bite the gang as well.
local enemies = {
    hero = { gang = true, dino = true, prop = true },
    gang = { hero = true },
    dino = { hero = true, gang = true, prop = true },
    thrown = { gang = true, dino = true, prop = true },
}

function combat.fighters()
    local list = {}
    for _, entity in ipairs(maze.find_all("fighter")) do
        local fighter = entity:script()
        if fighter.ready and not fighter.dead then list[#list + 1] = fighter end
    end
    return list
end

-- The space a fighter takes up in x. Long animals reach further to the front.
local function extent(f)
    local front, back = f.front, f.back
    if f.face > 0 then return f.x - back, f.x + front end
    return f.x - front, f.x + back
end

-- spec: from, to (in front of the attacker), depth, low, high, damage, push, and for a knock-down: lift.
-- `already` holds the fighters that this attack has hit before. Returns the number of new hits.
function combat.strike(attacker, spec, already)
    local a, b = attacker.x + spec.from * attacker.face, attacker.x + spec.to * attacker.face
    if a > b then a, b = b, a end
    local side = enemies[spec.team or attacker.team]
    local count = 0
    for _, other in ipairs(combat.fighters()) do
        if other ~= attacker and side[other.team] and not already[other] then
            local left, right = extent(other)
            local touches = right >= a and left <= b and math.abs(other.y - attacker.y) <= (spec.depth or 12)
                and other.z <= attacker.z + (spec.high or 50) and other.z + other.height >= attacker.z + (spec.low or 0)
            if touches and other:take_hit(attacker, spec) then
                already[other] = true
                count = count + 1
                local x = maze.math.clamp((a + b) / 2, left, right)
                combat.spark(x, other.y, other.z + math.min(other.height * 0.65, 60), spec.lift and 9 or 5)
            end
        end
    end
    return count
end

function combat.spark(x, y, z, count, color)
    for i = 1, count do
        maze.spawn("prefabs/spark", { x = x, y = y, properties = {
            height = z, angle = 360 * i / count, speed = 60 + 25 * (i % 3), color = color,
        } })
    end
end

function combat.sound(name, volume)
    maze.audio.play("sounds/" .. name, { volume = volume or 0.6, pitch = 0.94 + 0.12 * math.random() })
end

return combat

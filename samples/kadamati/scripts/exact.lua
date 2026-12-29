-- Angles in degrees. Only + - * / and math.sqrt, which give the same result on every computer: recorded games
-- stay the same everywhere. Yaw 0 looks to -z, 90 to -x, as in Transform.
local Exact = {}

function Exact.sin(degrees)
    local a = degrees - math.floor(degrees / 360 + 0.5) * 360
    if a > 90 then a = 180 - a elseif a < -90 then a = -180 - a end
    local x = a * 0.017453292519943295
    local s = x * x
    return x * (1 - s / 6 * (1 - s / 20 * (1 - s / 42 * (1 - s / 72 * (1 - s / 110 * (1 - s / 156))))))
end

function Exact.cos(degrees) return Exact.sin(degrees + 90) end

local function atan(x) -- 0 to 1
    local add = 0
    if x > 0.4142135623730951 then
        x = (x - 1) / (x + 1)
        add = 45
    end
    local s, sum, power = x * x, 0, x
    for i = 1, 31, 2 do
        sum = sum + power / i
        power = -power * s
    end
    return add + sum * 57.29577951308232
end

-- The yaw that looks in this direction.
function Exact.yaw(x, z)
    local s, c = math.abs(x), math.abs(z)
    if s == 0 and c == 0 then return 0 end
    local a = s <= c and atan(s / c) or 90 - atan(c / s)
    if z > 0 then a = 180 - a end
    return x > 0 and -a or a
end

function Exact.forward(yaw) return -Exact.sin(yaw), -Exact.cos(yaw) end

function Exact.length(x, z) return math.sqrt(x * x + z * z) end

function Exact.difference(from, to) -- -180 to 180
    local d = to - from
    return d - math.floor(d / 360 + 0.5) * 360
end

function Exact.approach_yaw(yaw, target, step)
    local d = Exact.difference(yaw, target)
    if d > step then d = step elseif d < -step then d = -step end
    return yaw + d
end

function Exact.approach(value, target, step)
    if value < target then return math.min(value + step, target) end
    return math.max(value - step, target)
end

return Exact

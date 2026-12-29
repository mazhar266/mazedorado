-- Where on the road is something? The road is a list of points, two metres apart, made by source/make_level.py.
local Exact = require("scripts/exact")
local Stage = require("scripts/stage")
local Track = { points = Stage.road, last = #Stage.road, spacing = 2 }

-- Moves the place `i` along the road as long as the next point is closer. So nobody can jump to another part of the road.
-- Returns the new place, the metre on the road, and how far to the right of its middle x, z is.
function Track.follow(i, x, z)
    local road = Track.points
    local function far(k)
        local p = road[k]
        local dx, dz = x - p[1], z - p[3]
        return dx * dx + dz * dz
    end
    local best = far(i)
    for _ = 1, 40 do
        local up, down = i < Track.last and far(i + 1) or best, i > 1 and far(i - 1) or best
        if up < best then
            i, best = i + 1, up
        elseif down < best then
            i, best = i - 1, down
        else
            break
        end
    end
    local p = road[i]
    local fx, fz = Exact.forward(p[4])
    local along = (x - p[1]) * fx + (z - p[3]) * fz
    local right = -(x - p[1]) * fz + (z - p[3]) * fx
    if along > 1.5 or along < -1.5 then
        along = maze.math.clamp(along, -1.5, 1.5)
        local d = math.sqrt(best)
        right = right < 0 and -d or d
    end
    return i, (i - 1) * Track.spacing + along, right
end

-- x, y, z, yaw and curvature at a metre of the road.
function Track.at(s)
    local f = maze.math.clamp(s / Track.spacing + 1, 1, Track.last - 0.001)
    local i = math.floor(f)
    local a, b, t = Track.points[i], Track.points[i + 1], f - i
    return a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t, a[3] + (b[3] - a[3]) * t, a[4] + (b[4] - a[4]) * t, a[5] + (b[5] - a[5]) * t
end

-- What the wheels stand on: its name, and how deep the water is over ground of the height y.
function Track.surface(s, right, y)
    local d = right < 0 and -right or right
    local rice = s > Stage.rice[1] and s < Stage.rice[2]
    local depth = (rice and Stage.rice_water or Stage.water) - y
    if rice and d < 6 then depth = 0 end
    if depth < 0 then depth = 0 end
    if d < 4.6 then
        return (s > Stage.mud[1] and s < Stage.mud[2]) and "mud" or "gravel", depth
    elseif rice and d > 6.5 then
        return "mud", depth
    end
    return "grass", depth
end

return Track

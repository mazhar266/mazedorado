-- The engine, the ground under the wheels, the wind and the land.
-- The engine has three loops, for few, some and many turns. Their pitch follows the revs, and they are mixed.
local Game = require("scripts/game")
local Sound = {}
local clamp = maze.math.clamp
-- `revs` at which each loop has its own pitch, and the turns of the crankshaft per second: as in source/make_sounds.py.
local loops = { { "engine_low", 0.22 }, { "engine_middle", 0.52 }, { "engine_high", 0.88 } }
local function turns(revs) return 17 + 92 * revs end

local function loop(name) return { voice = maze.audio.play("sounds/" .. name, { loop = true, volume = 0 }), volume = 0 } end

local function set(sound, volume)
    volume = clamp(volume, 0, 1)
    if math.abs(volume - sound.volume) > 0.004 or (volume == 0 and sound.volume ~= 0) then
        sound.volume = volume
        maze.audio.set_volume(sound.voice, volume)
    end
end

function Sound.start()
    Sound.engine = {}
    for i, l in ipairs(loops) do Sound.engine[i] = loop(l[1]) end
    Sound.gravel, Sound.mud, Sound.grass, Sound.water, Sound.slide, Sound.wind = loop("gravel"), loop("mud"), loop("grass"), loop("water"), loop("slide"), loop("wind")
    Sound.birds = loop("birds")
    Sound.crickets = loop("crickets")
    Sound.load = 0
end

local function soft(sound, volume) set(sound, sound.volume + (volume - sound.volume) * 0.25) end

-- `share`: 1 while driving, less behind the title.
function Sound.update(car, input, share)
    Sound.load = Sound.load + ((input.throttle > 0 and 1 or 0.42) - Sound.load) * 0.18
    local loud = (0.30 + 0.45 * car.revs) * Sound.load * Game.settings.engine / 7 * share
    for i, l in ipairs(loops) do
        -- Full at its own revs, silent at those of its neighbours.
        local other = car.revs < l[2] and loops[i - 1] or car.revs >= l[2] and loops[i + 1]
        local part = other and clamp((other[2] - car.revs) / (other[2] - l[2]), 0, 1) or 1
        set(Sound.engine[i], loud * math.sqrt(part))
        maze.audio.set_pitch(Sound.engine[i].voice, turns(car.revs) / turns(l[2]))
    end
    local pace = math.abs(car.speed)
    local parts = { gravel = 0, mud = 0, grass = 0, water = 0 }
    for i = 1, 4 do
        if car.on[i] then
            local kind = car.depth[i] > 0.02 and "water" or car.surface[i]
            parts[kind] = parts[kind] + 0.25
        end
    end
    local fast = clamp(pace / 30, 0, 1)
    soft(Sound.gravel, parts.gravel * fast * 0.55 * share)
    soft(Sound.mud, parts.mud * fast * 0.7 * share)
    soft(Sound.grass, parts.grass * fast * 0.6 * share)
    soft(Sound.water, parts.water * clamp(pace / 8, 0, 1) * share)
    soft(Sound.slide, clamp(car.slip - 0.25, 0, 1) * clamp(pace / 12, 0, 1) * 0.5 * share)
    soft(Sound.wind, clamp(pace / 45, 0, 1) ^ 2 * 0.5 * share)
end

-- Birds by day, crickets in the evening.
function Sound.land(time, pace)
    local quiet = 1 - 0.6 * clamp(pace / 30, 0, 1)
    soft(Sound.birds, (time == "dusk" and 0.08 or time == "mist" and 0.34 or 0.28) * quiet)
    soft(Sound.crickets, (time == "dusk" and 0.34 or 0) * quiet)
end

function Sound.quiet()
    for _, s in ipairs(Sound.engine) do set(s, 0) end
    for _, name in ipairs({ "gravel", "mud", "grass", "water", "slide", "wind" }) do set(Sound[name], 0) end
end

function Sound.events(car)
    local e = car.events
    if e.hit then
        local hard = clamp(e.hit / 14, 0.15, 1)
        Game.sound(hard > 0.4 and "crash" or "knock", 0.35 + 0.65 * hard, Game.random(0.9, 1.1))
    end
    if e.landed then Game.sound("land", clamp(e.landed * 1.1, 0.3, 1), Game.random(0.92, 1.05)) end
    if e.bang then Game.sound("pop_" .. math.floor(Game.random(1, 4.99)), 0.5, Game.random(0.9, 1.1)) end
    if e.shift then Game.sound("shift", 0.22) end
end

return Sound

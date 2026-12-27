-- What all scripts share: settings, the state of this game, and small helpers.
local Game = {
    embers = 5,
    settings = { look = 5, music = 6, sound = 8, shake = true, invert = false, quality = "high", vsync = true },
}

function Game.reset()
    Game.mode = "title" -- title, play, cold, ending
    Game.frozen = false -- Fenn and the machines stand still, for example while the camera shows something
    Game.stage, Game.time, Game.falls, Game.lanterns = 0, 0, 0, 0
    Game.lit_lanterns = {}
    Game.hero, Game.camera, Game.world, Game.hud, Game.menu = nil, nil, nil, nil, nil
end
Game.reset()

function Game.load_settings()
    local saved = maze.save.read("settings")
    if type(saved) == "table" then
        for key, default in pairs(Game.settings) do
            if type(saved[key]) == type(default) then Game.settings[key] = saved[key] end
        end
    end
    if type(saved) == "table" and type(saved.fullscreen) == "boolean" and Game.fullscreen_chosen == nil then
        Game.fullscreen_chosen = saved.fullscreen
        if maze.window and maze.window.set_fullscreen then maze.window.set_fullscreen(saved.fullscreen) end
    end
    Game.settings.look = maze.math.clamp(Game.settings.look, 1, 10)
    Game.apply_settings()
end

function Game.apply_settings()
    maze.audio.set_music_volume(maze.math.clamp(Game.settings.music, 0, 10) / 10)
    maze.audio.set_sfx_volume(maze.math.clamp(Game.settings.sound, 0, 10) / 10)
    local shadows = { low = 45, medium = 60, high = 70 }
    if not shadows[Game.settings.quality] then Game.settings.quality = "high" end
    maze.graphics.set({ quality = Game.settings.quality, shadow_distance = shadows[Game.settings.quality], vsync = Game.settings.vsync })
end

-- Only what the player chose here is saved and used at the next start; F11 and the options of the player stay as they are.
function Game.set_fullscreen(on)
    maze.window.set_fullscreen(on)
    Game.fullscreen_chosen = on
end

function Game.save_settings()
    Game.apply_settings()
    local all = { fullscreen = Game.fullscreen_chosen }
    for key, value in pairs(Game.settings) do all[key] = value end
    maze.save.write("settings", all)
end

-- Numbers that look random and are the same in every run.
local seed = 1
function Game.random(low, high)
    seed = (seed * 48271) % 2147483647
    return low + (high - low) * (seed / 2147483647)
end
function Game.seed(value) seed = value end

function Game.sound(name, x, y, z, volume, pitch)
    return maze.audio.play("sounds/" .. name, { x = x, y = y, z = z, volume = volume or 1, pitch = pitch or 1, min_distance = 4, max_distance = 45 })
end
function Game.sound_here(name, volume, pitch)
    return maze.audio.play("sounds/" .. name, { volume = volume or 1, pitch = pitch or 1 })
end

function Game.clock(seconds)
    return string.format("%d:%02d", math.floor(seconds / 60), math.floor(seconds % 60))
end

-- How far a place is from the way, in metres; 0 on it. Over the brook everything counts as the way.
local land = require("scripts/land")
function Game.off_the_way(x, y, z)
    if z > -43 and z < -25 and y < 2 and math.abs(x) < 16 then return 0 end
    local best = 1000
    for _, c in ipairs(land.circles) do
        local dx, dz = x - c[1], z - c[2]
        best = math.min(best, math.sqrt(dx * dx + dz * dz) - c[3])
    end
    for _, s in ipairs(land.strips) do
        local dx, dz = s[3] - s[1], s[4] - s[2]
        local t = math.max(0, math.min(1, ((x - s[1]) * dx + (z - s[2]) * dz) / (dx * dx + dz * dz)))
        local ox, oz = x - s[1] - t * dx, z - s[2] - t * dz
        best = math.min(best, math.sqrt(ox * ox + oz * oz) - s[5])
    end
    return math.max(0, best)
end

-- May things move? In the title and while the camera shows something, they wait.
function Game.running() return Game.mode == "play" and not Game.frozen end

return Game

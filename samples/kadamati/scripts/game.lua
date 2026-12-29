-- What all scripts share: settings, the state of the game, and small helpers.
local Game = {
    birds = { "doyel", "tiya", "machranga", "shalik" },
    bird_names = { doyel = "Doyel", tiya = "Tiya", machranga = "Machranga", shalik = "Shalik" },
    bird_words = { doyel = "the magpie robin, No. 27", tiya = "the parakeet, No. 38", machranga = "the kingfisher, No. 12", shalik = "the myna, No. 44" },
    times = { "day", "dusk", "mist" },
    time_names = { day = "After the rain", dusk = "Dusk", mist = "Morning mist" },
    settings = { music = 5, sound = 8, engine = 7, quality = "high", vsync = true, shake = true, ghost = true, calls = true, bird = "machranga", time = "day", camera = 1 },
}

function Game.reset()
    Game.mode = "title" -- title, countdown, race, finished
    Game.race, Game.menu, Game.hud, Game.camera = nil, nil, nil, nil
end
Game.reset()

local function known(value, list)
    for _, v in ipairs(list) do if v == value then return true end end
    return false
end

function Game.load_settings()
    local saved = maze.save.read("settings")
    if type(saved) == "table" then
        for key, default in pairs(Game.settings) do
            if type(saved[key]) == type(default) then Game.settings[key] = saved[key] end
        end
        if type(saved.fullscreen) == "boolean" and Game.fullscreen_chosen == nil then
            Game.fullscreen_chosen = saved.fullscreen
            maze.window.set_fullscreen(saved.fullscreen)
        end
    end
    local s = Game.settings
    if not known(s.bird, Game.birds) then s.bird = "machranga" end
    if not known(s.time, Game.times) then s.time = "day" end
    for _, key in ipairs({ "music", "sound", "engine" }) do s[key] = math.floor(maze.math.clamp(s[key], 0, 10)) end
    s.camera = math.floor(maze.math.clamp(s.camera, 1, 3))
    Game.apply_settings()
end

function Game.apply_settings()
    local s = Game.settings
    maze.audio.set_music_volume(s.music / 10)
    maze.audio.set_sfx_volume(s.sound / 10)
    local shadows = { low = 45, medium = 75, high = 110 }
    if not shadows[s.quality] then s.quality = "high" end
    maze.graphics.set({ quality = s.quality, shadow_distance = shadows[s.quality], vsync = s.vsync })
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

function Game.sound(name, volume, pitch)
    return maze.audio.play("sounds/" .. name, { volume = volume or 1, pitch = pitch or 1 })
end

function Game.clock(seconds)
    local hundredths = math.floor(seconds * 100 + 0.5)
    return string.format("%d:%02d.%02d", hundredths // 6000, hundredths // 100 % 60, hundredths % 100)
end

function Game.difference(seconds)
    return string.format("%s%.2f", seconds < 0 and "-" or "+", math.abs(seconds))
end

return Game

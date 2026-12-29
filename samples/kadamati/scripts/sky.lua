-- The three times of the day: sun, sky, fog and lamps.
local Sky = {}

local looks = {
    day = { pitch = -38, yaw = 62, sun = { 255, 236, 206 }, power = 3.6, texture = "images/sky_day", light = 1.0, ambient = 1.3, fog = { 186, 204, 214 }, dense = 0.0012, start = 40, exposure = 0.5, lamps = false },
    dusk = { pitch = -9.5, yaw = -38, sun = { 255, 190, 134 }, power = 2.5, texture = "images/sky_dusk", light = 0.9, ambient = 1.5, fog = { 196, 146, 130 }, dense = 0.0019, start = 30, exposure = 1.1, tint = { 214, 232, 255 }, lamps = true },
    mist = { pitch = -24, yaw = 118, sun = { 255, 240, 220 }, power = 1.0, texture = "images/sky_mist", light = 0.85, ambient = 1.0, fog = { 206, 212, 210 }, dense = 0.0125, start = 12, exposure = 0.2, lamps = true },
}

function Sky.show(name)
    local s = looks[name]
    maze.find("sun"):set_rotation(s.pitch, s.yaw, 0)
    maze.find("sun"):set("DirectionalLight", { color = s.sun, intensity = s.power })
    maze.find("environment"):set("Environment", { sky = "texture", sky_texture = s.texture, sky_intensity = s.light, ambient_intensity = s.ambient,
        ambient_color = s.tint or { 255, 255, 255 }, fog_color = s.fog, fog_density = s.dense, fog_start = s.start, exposure = s.exposure })
    return s.lamps
end

return Sky

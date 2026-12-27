-- The story of the evening: stages, light and sky, falls, checkpoints and the end.
local Exact = require("scripts/exact")
local Controls = require("scripts/controls")
local Game = require("scripts/game")
local Effects = require("scripts/effects")
local lit_materials = require("scripts/lit")

local World = { runs_when_paused = true }

-- The sun sinks with each fire. The last one is the night.
local skies = {
    [0] = { pitch = -31, sun = { 255, 210, 164 }, power = 3.5, sky = { 86, 124, 190 }, horizon = { 240, 200, 176 }, fog = { 206, 194, 206 }, ambient = 1.0, dense = 0.0060 },
    { pitch = -27, sun = { 255, 196, 142 }, power = 3.4, sky = { 80, 112, 182 }, horizon = { 246, 190, 158 }, fog = { 208, 184, 196 }, ambient = 0.95, dense = 0.0062 },
    { pitch = -24, sun = { 255, 186, 126 }, power = 3.4, sky = { 74, 102, 178 }, horizon = { 252, 182, 142 }, fog = { 206, 176, 186 }, ambient = 0.95, dense = 0.0060 },
    { pitch = -20, sun = { 255, 170, 108 }, power = 3.2, sky = { 66, 90, 166 }, horizon = { 252, 164, 124 }, fog = { 190, 158, 178 }, ambient = 0.92, dense = 0.0060 },
    { pitch = -16, sun = { 255, 150, 100 }, power = 2.8, sky = { 54, 74, 150 }, horizon = { 244, 142, 120 }, fog = { 150, 130, 168 }, ambient = 0.88, dense = 0.0060 },
    { pitch = -34, sun = { 150, 184, 255 }, power = 1.1, sky = { 16, 26, 70 }, horizon = { 50, 72, 124 }, fog = { 40, 56, 100 }, ambient = 0.85, dense = 0.0035 },
}

local snow = {
    rate = 560, burst = 1500, max_particles = 5000, box = { 36, 15, 36 }, direction = { 0.35, -1, 0.3 }, spread = 14, speed = 1.9, speed_random = 0.4,
    lifetime = 4.8, lifetime_random = 0.35, size_start = 0.075, size_end = 0.075, size_random = 0.55, lit = true, intensity = 1.5,
    color_start = { 246, 249, 255, 255 }, color_end = { 246, 249, 255, 255 }, fade_in = 0.12, softness = 0.05,
}
-- What a gust drives over the ledge.
local blown_snow = {
    active = false, rate = 420, max_particles = 900, box = { 26, 8, 14 }, direction = { 0, -0.06, 1 }, spread = 4, speed = 17, speed_random = 0.35,
    lifetime = 0.9, lifetime_random = 0.4, size_start = 0.07, size_end = 0.05, size_random = 0.5, stretch = 0.05, lit = true, intensity = 1.5,
    color_start = { 246, 249, 255, 220 }, color_end = { 246, 249, 255, 0 }, fade_in = 0.15, softness = 0.1,
}

-- Where Fenn wakes up again after a fire, and where he looks.
local places = {
    [0] = { 0, 0.02, 6.5, 0 }, { 0, 0.02, -1.6, 0 }, { 2.8, 0.02, -48, -60 }, { 29.5, 3.02, -66.6, -60 }, { -5.4, 15.02, -101.4, 90 },
}

function World:on_start()
    local state = maze.state
    Game.reset()
    Game.world = self
    Game.seed(20)
    Game.load_settings()
    Effects.start()
    self.resume = state.resume
    state.resume = nil
    if self.resume then
        Game.stage, Game.time, Game.falls = self.resume.stage, self.resume.time, self.resume.falls
        for _, name in ipairs(self.resume.lanterns) do
            Game.lit_lanterns[name] = true
            Game.lanterns = Game.lanterns + 1
        end
    end
    self.usable, self.carryable, self.warmable = maze.find_all("use"), maze.find_all("carry"), maze.find_all("warm")
    self.braziers, self.all_lanterns = maze.find_all("brazier"), #maze.find_all("lantern")
    self.environment, self.sun = maze.find("environment"), maze.find("sun")
    self.stars, self.aurora = maze.find("stars"), maze.find("aurora")
    self.sky = { from = skies[Game.stage], to = skies[Game.stage], t = 1 }
    self:paint_sky()
    self.shadow_wait = 0
    self.snow = maze.create({ name = "snow", components = { Transform = {}, ParticleEmitter3D = snow } })
    self.blown = maze.create({ name = "blown_snow", components = { Transform = {}, ParticleEmitter3D = blown_snow } })
    self.first = true
    maze.audio.play_music("music/village_of_snow", { fade = 1.5, volume = 0.8 })
    maze.audio.play("music/wind", { loop = true, volume = 0.35 })
end

-- After all scripts have started.
function World:begin()
    for stage = 1, Game.stage do self:light_up(stage, true) end
    if self.resume then
        local p = places[Game.stage]
        Game.hero:place(p[1], p[2], p[3], p[4])
        Game.camera:behind(p[4])
        self:play()
    elseif maze.state.start_at_once then
        maze.state.start_at_once = nil
        self:new_game()
    else
        Game.camera:show(4.3, 1.75, 8.9, -6.6, 3.3, -11, 0, 0.03)
        Game.hero.yaw = -112
        Game.menu:title()
    end
    Game.hud:show_embers(Game.hero.embers, false)
    Game.hud:show_lanterns()
end

function World:play()
    Game.mode, Game.frozen = "play", false
    Game.camera:follow(1.2)
    Game.hud:show(true)
    maze.audio.play_music("music/november_snow", { fade = 3, volume = 0.75 })
end

function World:new_game()
    Game.mode, Game.frozen = "play", true
    Game.hud:show(true)
    Game.hero.yaw = 0
    Game.camera:behind(0)
    Game.camera:show(0, 1.5, 3.4, 0, 0.75, 6.5, 2.2, 0.12)
    Game.hud:letterbox(true)
    maze.input.capture_mouse(true)
    maze.audio.play_music("music/november_snow", { fade = 4, volume = 0.75 })
    maze.log.info("the evening begins")
    self:story({
        { "Every evening, Fenn the smallest stove\ncarries the fire through Upper Thaw.", 3.6 },
        { "Tonight a storm has blown out every flame but his.", 3.0 },
        { "The village must be warm by nightfall.", 2.6 },
    }, function()
        Game.hud:letterbox(false)
        Game.camera:follow(1.2)
        Game.frozen = false
        Game.hud:say(Controls.how_to_move(), 7)
    end)
end

-- Shows lines one after the other. A key press goes on.
function World:story(lines, done)
    self.lines, self.line, self.line_time, self.story_done = lines, 0, 0, done
end

function World:tell(dt)
    if not self.lines then return end
    self.line_time = self.line_time - dt
    if self.line > 0 and Controls.pressed("confirm") then self.line_time = 0 end
    if self.line_time > 0 then return end
    self.line = self.line + 1
    local line = self.lines[self.line]
    if line then
        self.line_time = line[2]
        Game.hud:say(line[1], line[2])
        return
    end
    self.lines = nil
    Game.hud:say("", 0)
    self.story_done()
end

-- --- Every step ----------------------------------------------------------------------

function World:on_update(dt)
    if self.first then
        self.first = false
        self:begin()
    end
    Controls.update()
    if self.hit_pause then
        self.hit_pause = self.hit_pause - dt
        if self.hit_pause <= 0 then
            self.hit_pause = nil
            maze.scene.set_paused(false)
        end
        return
    end
    if maze.scene.paused() then return end
    if Game.mode == "play" and not Game.frozen then Game.time = Game.time + dt end
    self:tell(dt)
    self:follow_shot(dt)
    self:rescue_step(dt)
    if Game.mode == "ending" then self:ending_step(dt) end
    if self.sky.t < 1 then
        self.sky.t = math.min(1, self.sky.t + dt / self.sky.seconds)
        -- The light of the sky is worked out again for each change, so not in every step.
        self.sky.wait = (self.sky.wait or 0) - 1
        if self.sky.wait <= 0 or self.sky.t == 1 then
            self.sky.wait = 6
            self:paint_sky()
        end
    end
    self.shadow_wait = self.shadow_wait - dt
    if self.shadow_wait <= 0 then
        self.shadow_wait = 0.5
        self:choose_shadows()
        if Game.mode == "play" then Game.hud:goal(self:goal()) end
    end
end

function World:on_late_update(dt)
    if maze.scene.paused() then return end
    Effects.update(dt)
    self:snowfall(dt)
end

-- Flakes appear in a large box around the camera. When it jumps to another place, a burst fills the air there.
function World:snowfall(dt)
    local x, y, z = Game.camera.entity:position()
    local from = self.snow_at or { x, y, z, 0, 0 }
    local dx, dz = x - from[1], z - from[3]
    if dx * dx + dz * dz > 9 then
        self.snow:set("ParticleEmitter3D", { trigger = self.snow:get("ParticleEmitter3D", "trigger") + 1 })
        dx, dz = 0, 0
    end
    -- A little ahead of a camera that moves, because it leaves the older flakes behind.
    local ahead_x = maze.math.damp(from[4], dx / dt * 1.6, 2, dt)
    local ahead_z = maze.math.damp(from[5], dz / dt * 1.6, 2, dt)
    self.snow_at = { x, y, z, ahead_x, ahead_z }
    self.snow:teleport(x + ahead_x, y + 3, z + ahead_z)
    self.blown:teleport(x, y, z - 5)
    local gust = (Game.gust or 0) > 0
    if gust ~= self.gusting then
        self.gusting = gust
        self.blown:set("ParticleEmitter3D", { active = gust })
    end
end

-- Only the nearest fire has shadows: they cost much, and more are not noticed.
function World:choose_shadows()
    local best, distance
    for _, b in ipairs(self.braziers) do
        local x, _, z = b:position()
        local d = Exact.length(x - Game.hero.x, z - Game.hero.z)
        if b:script().lit and (not best or d < distance) then best, distance = b, d end
    end
    if best == self.shadow_owner then return end
    if self.shadow_owner then self.shadow_owner:find("light"):set("PointLight", { cast_shadows = false }) end
    if best then best:find("light"):set("PointLight", { cast_shadows = true }) end
    self.shadow_owner = best
end

function World:near(x, z, distance)
    if Game.mode ~= "play" then return true end
    return Exact.length(x - Game.hero.x, z - Game.hero.z) < distance
end

function World:pause_moment(seconds)
    self.hit_pause = seconds
    maze.scene.set_paused(true)
end

-- --- Light ------------------------------------------------------------------------------

function World:paint_sky()
    local a, b, t = self.sky.from, self.sky.to, self.sky.t
    local function mix(x, y) return x + (y - x) * t end
    local function colour(x, y) return { math.floor(mix(x[1], y[1])), math.floor(mix(x[2], y[2])), math.floor(mix(x[3], y[3])) } end
    self.environment:set("Environment", {
        sky_color = colour(a.sky, b.sky), horizon_color = colour(a.horizon, b.horizon), fog_color = colour(a.fog, b.fog),
        ambient_intensity = mix(a.ambient, b.ambient), fog_density = mix(a.dense, b.dense),
    })
    local pitch, power, color, yaw = mix(a.pitch, b.pitch), mix(a.power, b.power), colour(a.sun, b.sun), 236
    if b == skies[5] and a ~= b then
        -- First the sun goes down, then the moon comes from another side.
        if t < 0.5 then
            pitch, power, color = a.pitch + 10 * t, a.power * (1 - 2 * t), a.sun
        else
            pitch, power, color, yaw = b.pitch, b.power * (2 * t - 1), b.sun, 150
        end
    end
    self.sun:set("DirectionalLight", { color = color, intensity = power })
    self.sun:set_rotation(pitch, yaw, 0)
end

function World:change_sky(stage, seconds)
    self.sky = { from = self.sky.to, to = skies[stage], t = 0, seconds = seconds }
end

-- All windows and lamps of a stage, one after the other.
function World:light_up(stage, at_once)
    for i, entity in ipairs(maze.find_all("stage_" .. stage)) do
        local function on()
            if entity:has("ParticleEmitter3D") then
                entity:set("ParticleEmitter3D", { active = true })
                return
            end
            local model = string.gsub(entity:get("MeshRenderer", "model"), "models/", "")
            entity:set("MeshRenderer", { materials = lit_materials[model] })
            if entity:has_tag("lamp") then entity:find("light"):set("PointLight", { intensity = 7 }) end
        end
        if at_once then on() else maze.timer.after(0.4 + i * 0.16, on) end
    end
end

-- --- Stages -----------------------------------------------------------------------------

function World:reach(stage)
    Game.stage = stage
    maze.log.info("fire", stage, "burns")
    Game.hero:warm_up(Game.embers)
    Game.sound_here("chime_stage", 0.7)
    self:light_up(stage)
    self:change_sky(stage, 5)
    self:save_progress()
    maze.events.emit("stage", stage)
    local hints = {
        { "The yard is warm again, and the gate opens.", -4.6, 3.4, -5.6, 0, 1.8, -13.6 },
        { "The ice on the path cannot stand this heat.", 2.6, 3.2, -48.4, 7.4, 1.2, -55.5 },
        { "The lift has steam again. Stand on it!", 28.4, 7.0, -66.5, 35, 6.2, -76.4 },
        { "This fire is so bright that its light\nreaches far. Lead it to the big ice!", -6.4, 19.5, -93.6, -12.5, 15.6, -105.5 },
    }
    local h = hints[stage]
    if h then
        maze.timer.after(0.7, function() self:shot(h[2], h[3], h[4], h[5], h[6], h[7], 3.4, h[1]) end)
    end
end

-- The camera shows a place while everything waits.
function World:shot(x, y, z, tx, ty, tz, seconds, text)
    if Game.mode ~= "play" then return end
    Game.frozen = true
    self.shot_time = seconds
    Game.camera:show(x, y, z, tx, ty, tz, 0.9, 0.15)
    Game.hud:letterbox(true)
    if text then Game.hud:say(text, seconds + 1.2) end
end

function World:follow_shot(dt)
    if not self.shot_time then return end
    self.shot_time = self.shot_time - dt
    if self.shot_time > 0 then return end
    self.shot_time = nil
    Game.camera:follow(0.8)
    Game.hud:letterbox(false)
    Game.frozen = false
end

function World:show_bridge()
    self.bridge_down = true
    maze.log.info("the bridge comes down")
    self:shot(12.6, 4.6, -46.5, 5, 2.2, -36, 2.9, "The bridge is down. Now the wood!")
end

function World:check_plates()
    if self.mill_open then return end
    for _, plate in ipairs(maze.find_all("plate")) do
        if not plate:script().down then
            Game.hud:say("One plate is down. The door wants two.", 2.5)
            return
        end
    end
    self.mill_open = true
    maze.find("sign_4"):script().read = true
    maze.log.info("the mill is open")
    maze.events.emit("plates")
    self:shot(20.4, 6.2, -66.8, 22, 4.2, -74.4, 2.6, "The mill is open.")
end

function World:show_wall(x, y, z)
    self:shot(x + 5.5, y + 3.6, z + 9.5, x, y + 1.6, z, 3.9, "Hear it crack!")
end

function World:wall_gone() self.wall_open = true end

function World:coal_added(count, all)
    Game.sound_here("chime_small", 0.8, 0.8 + count * 0.12)
    if count < all then
        Game.hud:say(all - count == 1 and "One more basket." or "Two more baskets.", 2)
    else
        Game.hud:say("It is full. Take a deep breath, Fenn.", 3)
    end
end

function World:save_progress()
    local lanterns = {}
    for name in pairs(Game.lit_lanterns) do lanterns[#lanterns + 1] = name end
    table.sort(lanterns)
    maze.save.write("evening", { stage = Game.stage, time = Game.time, falls = Game.falls, lanterns = lanterns })
end

function World.read_progress()
    local s = maze.save.read("evening")
    if type(s) ~= "table" or type(s.stage) ~= "number" or s.stage < 1 or s.stage > 4 then return end
    return { stage = math.floor(s.stage), time = tonumber(s.time) or 0, falls = tonumber(s.falls) or 0, lanterns = type(s.lanterns) == "table" and s.lanterns or {} }
end

-- What to do next, and where: a text and a place.
function World:goal()
    local function at(name, height)
        local e = maze.find(name)
        if not e then return end
        local x, y, z = e:world_position()
        return x, y + height, z
    end
    local hero, stage = Game.hero, Game.stage + 1
    local carries = hero.carried and hero.carried:script().kind
    if stage <= 4 then
        local bowl = "brazier_" .. stage
        if maze.find(bowl):script().full then return "Breathe on the wood", at(bowl, 2) end
        if stage == 2 and not self.bridge_down then return "Cross the brook and lower the bridge", at("wheel_1", 2) end
        if stage == 3 and not self.mill_open then
            if carries == "crate" then return "Put the crate on a plate", at(maze.find("plate_1"):script().down and "plate_2" or "plate_1", 1) end
            if Exact.length(hero.x - 25, hero.z + 68) > 15 then return "Follow the path to the saw mill", at("brazier_3", 2.4) end
            return "Find crates for the two plates", at("shed_door", 3.2)
        end
        if stage == 4 and hero.y < 10 then return "Ride the lift to the ledge", at("lift", 1.6) end
        if carries == "wood" then return "Bring the wood to the fire bowl", at(bowl, 2) end
        if stage == 4 and hero.x > 2 then return "Cross the ledge. Mind the wind", at(bowl, 2) end
        return "Find firewood", at("firewood_" .. stage, 1.1)
    end
    if not self.wall_open then return "Turn the mirrors to the big ice", at("ice_wall", 3) end
    local coal = maze.find("furnace"):script().coal
    if coal >= 3 then return "Light the great furnace", -10, 22.4, -138 end
    if carries == "coal" then return "Feed the great furnace", -10, 22.4, -138 end
    if hero.z > -118 then return "Go up to the clock tower", -10, 24, -138 end
    local best, distance
    for i = 1, 3 do
        local e = maze.find("coal_" .. i)
        if e then
            local x, _, z = e:position()
            local d = Exact.length(x - hero.x, z - hero.z)
            if not best or d < distance then best, distance = "coal_" .. i, d end
        end
    end
    if not best then return "Feed the great furnace" end
    return string.format("Bring coal to the furnace: %d of 3", coal), at(best, 1.3)
end

-- --- Falls and cold ---------------------------------------------------------------------

-- Back to the last safe place. `free`: it costs no ember.
function World:rescue(free)
    if self.rescuing or Game.mode ~= "play" then return end
    self.rescuing, self.free_rescue = 0, free
    if not free then Game.falls = Game.falls + 1 end
    Game.frozen = true
    Game.hud:fade(1, 0.25)
    maze.log.info("fenn fell")
end

-- What Fenn carries goes back to where he found it.
function World:give_back()
    local hero = Game.hero
    local carried = hero.carried
    if not carried then return end
    local home = carried:script().home
    hero:let_go()
    carried:call("put_down", home[1], home[2] + 0.1, home[3], 0)
end

function World:rescue_step(dt)
    if not self.rescuing then return end
    local before = self.rescuing
    self.rescuing = before + dt
    local hero = Game.hero
    if before < 0.4 and self.rescuing >= 0.4 then
        self:give_back()
        hero:place(hero.safe_x, hero.safe_y + 0.02, hero.safe_z)
        Game.camera.hy = nil
        Game.hud:fade(0, 0.35)
    elseif self.rescuing >= 0.65 then
        self.rescuing = nil
        Game.frozen = false
        if not self.free_rescue and hero:lose_ember() then hero:animate("hurt", 0.4) end
    end
end

function World:go_cold()
    Game.mode = "cold"
    local h = Game.hero
    h:animate("cold", 9999)
    h.body:set("MeshRenderer", { materials = lit_materials.fenn_cold })
    Game.sound_here("cold", 0.9)
    maze.log.info("fenn went cold")
    -- From the front, with Fenn beside the menu.
    local fx, fz = Exact.forward(h.yaw)
    local x, y, z = h.x + fx * 3 + fz * 0.6, h.y + 1.3, h.z + fz * 3 - fx * 0.6
    if maze.physics.raycast(h.x, h.y + 0.8, h.z, x, y, z, { ignore = h.entity, layers = { "default" } }) then
        x, z = h.x - fx * 3 + fz * 0.6, h.z - fz * 3 - fx * 0.6
    end
    local sx, sz = z - h.z, h.x - x
    Game.camera:show(x, y, z, h.x + sx * 0.42, h.y + 0.75, h.z + sz * 0.42, 1.4, 0.1)
    maze.timer.after(1.9, function() Game.menu:cold() end)
end

-- On from the last fire. What was done stays done.
function World:again()
    local hero, p = Game.hero, places[Game.stage]
    self:give_back()
    hero:place(p[1], p[2], p[3], p[4])
    hero.pose, hero.hurt_time, hero.turning = 0, 1, nil
    hero:warm_up(Game.embers)
    hero.body:set("MeshRenderer", { materials = {} })
    maze.events.emit("again")
    Game.camera:behind(p[4])
    Game.camera.hy = nil
    Game.mode, Game.frozen = "play", false
    Game.camera:follow(0.01)
    Game.hud:letterbox(false)
    self.shot_time = nil
    Game.hud:show(true)
    maze.log.info("continued")
end

-- --- The end -----------------------------------------------------------------------------

function World:finale()
    Game.mode, Game.frozen = "ending", true
    Game.stage = 5
    self.end_time = 0
    maze.log.info("the furnace burns after", Game.clock(Game.time))
    maze.save.delete("evening")
    local best = maze.save.read("best")
    self.old_best = type(best) == "table" and tonumber(best.time) or nil
    self.is_best = not self.old_best or Game.time < self.old_best
    if self.is_best then maze.save.write("best", { time = Game.time, lanterns = Game.lanterns, falls = Game.falls }) end
    Game.hud:show(false)
    Game.hud:letterbox(true)
    Game.hud:say("", 0)
    Game.sound_here("chime_stage", 0.75)
    maze.audio.stop_music(1.5)
    local hero = Game.hero
    Game.camera:show(-5.2, 20.6, -131.2, -10, 21.0, -139.5, 1.2, 0.2)
    hero.yaw = Exact.yaw(5, 6)
    hero:animate("joy", 9999, { fade = 0.3 })
    for _, entity in ipairs(maze.find_all("shoveler")) do entity:call("wake_happy") end
end

function World:ending_step(dt)
    local before = self.end_time
    self.end_time = before + dt
    local function at(t) return before < t and self.end_time >= t end
    if at(1.2) then self:light_up(5) end
    if at(1.5) then maze.audio.play_music("music/at_home", { fade = 0.5, volume = 0.9, loop = false }) end
    if at(2.6) then
        self:change_sky(5, 6)
        Game.camera:show(-6.5, 21.4, -121, -10, 31, -147, 4.5, 0.25)
        Game.hud:say("And so the great furnace burned again.", 4)
    end
    for i = 0, 4 do
        if at(4 + i * 2.4) then
            maze.audio.play("sounds/" .. (i % 2 == 0 and "tower_bell" or "tower_bell_high"), { x = -10, y = 38, z = -145, volume = 0.65, min_distance = 30, max_distance = 400 })
        end
    end
    if at(5.6) then
        self.stars:set("MeshRenderer", { visible = true })
        self.aurora:set("MeshRenderer", { visible = true })
    end
    if at(8.5) then
        Game.camera:show(-13, 40, -127, 3, 6, -52, 5, 0.6)
        Game.hud:say("One window after the other woke up, down to the valley.", 4.5)
    end
    if at(14.5) then
        Game.camera:show(-7, 21.2, -119, -10, 40, -150, 5, 0.1)
        Game.hud:say("Upper Thaw was warm by nightfall.", 4.5)
    end
    if at(20.5) then
        maze.log.info("the evening is over")
        Game.menu:results(self.old_best, self.is_best, self.all_lanterns)
    end
end

return World

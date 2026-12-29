-- The game: title, countdown, the run against the clock, the finish. Everything happens here in each step, in one order.
local Car = require("scripts/car")
local Track = require("scripts/track")
local Stage = require("scripts/stage")
local Exact = require("scripts/exact")
local Game = require("scripts/game")
local Controls = require("scripts/controls")
local Driver = require("scripts/driver")
local View = require("scripts/view")
local Camera = require("scripts/camera")
local Hud = require("scripts/hud")
local Sound = require("scripts/sound")
local Egrets = require("scripts/egrets")
local Sky = require("scripts/sky")
local Menu = require("scripts/menu")

local Main = { runs_when_paused = true }
local idle = { steer = 0, throttle = 0, brake = 0, handbrake = true }
local hold = { steer = 0, throttle = 0, brake = 0, handbrake = true } -- the brake pedal would drive backwards

function Main:on_start()
    Game.reset()
    Game.race = self
    Game.load_settings()
    View.start()
    Camera.start()
    Hud.start()
    Sound.start()
    Egrets.start()
    self.car = Car.new(0, 0, 0, 1)
    self:place(Stage.start)
    self.time, self.steps = 0, 0
    self:read_best()
    self:look()
    Menu.start(self)
    self:title()
    maze.events.on("window:focus_lost", function() self.lost_focus = true end, self.entity)
end

-- Paint and time of day as chosen.
function Main:look()
    View.paint(Game.settings.bird)
    self.lamps = Sky.show(Game.settings.time)
    View.light(self.lamps)
end

function Main:read_best()
    local best = maze.save.read("best")
    self.best = nil
    if type(best) == "table" and tonumber(best.time) and type(best.splits) == "table" and #best.splits == #Stage.checkpoints and type(best.places) == "table" and #best.places % 6 == 0 then self.best = best end
end

function Main:place(s)
    local x, _, z, yaw = Track.at(s)
    self.car:put(x, z, yaw, math.floor(s / Track.spacing) + 1)
    self.car.events = {}
    View.jump(self.car)
    Camera.cut = true
end

-- --- Title --------------------------------------------------------------------------------

function Main:title()
    Game.mode = "title"
    maze.scene.set_paused(false)
    View.hide_ghost()
    View.clear_tracks()
    Hud.show(false)
    self:place(Stage.start + 60)
    Camera.film, Camera.film_time = nil, 0
    Menu.title()
    maze.audio.play_music("music/title", { fade = 1.5, volume = 0.8 })
end

-- --- The run ------------------------------------------------------------------------------

function Main:begin()
    Game.mode = "countdown"
    maze.scene.set_paused(false)
    Menu.close()
    View.clear_tracks()
    View.quiet()
    Egrets.reset()
    self:look()
    self:place(Stage.start - 1.5)
    self.time, self.steps, self.next_check, self.splits, self.places = 0, 0, 1, {}, {}
    self.count, self.waiting = 3.6, 4
    self.stuck, self.away, self.wrong, self.resets = 0, 0, 0, 0
    self.next_call, self.called, self.ghost_s, self.ghost_i = 1, nil, nil, 1
    Hud.show_call(nil)
    self.ghost = Game.settings.ghost and self.best and self.best.places or nil
    Hud.show(true)
    Hud.fade(0)
    Hud.best.set(self.best and "Best  " .. Game.clock(self.best.time) or "")
    Hud.split_time = 0
    Hud.note_time = 0
    maze.audio.play_music("music/drive", { fade = 2, volume = 0.45 })
    View.show_ghost(self.ghost, 0, self.car)
    maze.log.info("the run begins")
end

function Main:back_to_road(why)
    self.resets = self.resets + 1
    self:place(maze.math.clamp(self.car.s - 2, Stage.start, Stage.length - 6))
    self.stuck, self.away, self.wrong = 0, 0, 0
    self.held = 0.7
    Hud.say(why or "Back on the road", 1.6)
    Game.sound("reset", 0.5)
    maze.log.info(string.format("back on the road at %d m", math.floor(self.car.s)))
end

function Main:race_step(dt)
    local input = Controls.drive()
    self.steps = self.steps + 1
    self.time = self.steps * dt
    if self.held then
        self.held = self.held - dt
        input = hold
        if self.held <= 0 then self.held = nil end
    end
    if (self.steps - 1) % View.every == 0 then View.record(self.car, self.places) end
    self.input = input
    self.car:step(dt, input)
    self:check_way(dt, input)
    self:show_calls()
    if self.ghost then
        View.show_ghost(self.ghost, self.steps, self.car)
        -- Where is it on the way? For the line at the side.
        local k = self.steps // View.every * 6
        if self.steps % View.every == 0 and self.ghost[k + 3] then
            self.ghost_i, self.ghost_s = Track.follow(self.ghost_i, self.ghost[k + 1] / 100, self.ghost[k + 3] / 100)
        end
    end
end

-- Checkpoints, the finish, and help for those who are lost.
function Main:check_way(dt, input)
    local car = self.car
    local goal = Stage.checkpoints[self.next_check]
    if goal and car.s >= goal then
        self.splits[self.next_check] = self.time
        local before = self.best and self.best.splits[self.next_check]
        Hud.show_split(before and Game.difference(self.time - before) or Game.clock(self.time), before and self.time - before)
        Game.sound("check", 0.6, before and self.time > before and 0.8 or 1)
        maze.log.info(string.format("checkpoint %d after %.3f s", self.next_check, self.time))
        self.next_check = self.next_check + 1
    elseif not goal and car.s >= Stage.finish then
        self:finish()
        return
    end
    if Controls.pressed("reset") then
        self:back_to_road()
        return
    end
    local pace = math.sqrt(car.vx * car.vx + car.vz * car.vz)
    local side = math.abs(car.right)
    self.away = side > 34 and self.away + dt or 0
    self.stuck = (input.throttle > 0 or input.brake > 0) and pace < 0.9 and not self.held and self.stuck + dt or math.max(0, self.stuck - 2 * dt)
    local _, _, _, yaw = Track.at(car.s)
    local back = pace > 4 and math.abs(Exact.difference(yaw, Exact.yaw(car.vx, car.vz))) > 115 and side < 12
    self.wrong = back and self.wrong + dt or 0
    if self.away > 4 or side > 70 then
        self:back_to_road("Back on the road")
    elseif self.stuck > 4 then
        self:back_to_road("Pushed back on the road")
    elseif self.away > 0.5 then
        Hud.say("Away from the road:  " .. Controls.name("reset") .. "  brings you back", 0.6)
    elseif self.stuck > 1.6 then
        Hud.say(Controls.name("reset") .. ":  back on the road", 0.6)
    elseif self.wrong > 1.2 then
        Hud.say("Turn around!", 0.6)
    end
end

-- The next call of the co-driver, early enough for the speed.
function Main:show_calls()
    local calls, s = Stage.calls, self.car.s
    while calls[self.next_call] and calls[self.next_call].s < s - 3 do self.next_call = self.next_call + 1 end
    while self.next_call > 1 and calls[self.next_call - 1].s > s do self.next_call = self.next_call - 1 end
    local call = calls[self.next_call]
    if not Game.settings.calls or not call or call.s - s > math.max(70, self.car.speed * 3.4) then
        Hud.show_call(nil)
        return
    end
    if call ~= self.called then
        self.called = call
        Game.sound("call", 0.35, call.kind == "left" and 0.94 or call.kind == "right" and 1.12 or 1.3)
    end
    local after = calls[self.next_call + 1]
    if after and after.s - call.s > 90 then after = nil end
    Hud.show_call(call, after, math.floor(call.s - s))
end

function Main:finish()
    Game.mode = "finished"
    View.record(self.car, self.places)
    local old = self.best and self.best.time
    self.result = { time = self.time, old = old, new = not old or self.time < old, splits = self.splits, resets = self.resets }
    maze.log.info(string.format("finish after %.3f s, %d times back on the road", self.time, self.resets))
    if self.result.new then
        self.best = { time = self.time, splits = self.splits, places = self.places }
        local ok, why = maze.save.write("best", self.best)
        if not ok then maze.log.warn("the best time is not saved: " .. tostring(why)) end
        maze.log.info("a new best time")
    end
    Hud.show_call(nil)
    Hud.shout(self.result.new and "Best time!" or "Finish", 2.6, { 255, 206, 104, 255 })
    Game.sound("finish", 0.8)
    maze.audio.play_music("music/title", { fade = 2, volume = 0.8 })
    View.hide_ghost()
    self.after = 0
    Camera.film = nil
end

-- --- Every step ---------------------------------------------------------------------------

function Main:on_update(dt)
    Controls.update()
    Menu.update(dt)
    if maze.scene.paused() then
        Hud.update(dt, self)
        return
    end
    local car, mode = self.car, Game.mode
    self.input = idle
    if mode == "title" then
        if Menu.page ~= "garage" then self.input = Driver.drive(car, 0.85, 0) end
        car:step(dt, self.input)
        if car.s > Stage.finish + 10 then
            self:place(Stage.start + 20)
            Camera.film_time = 0
        end
    elseif mode == "countdown" then
        self.count = self.count - dt
        local number = math.ceil(self.count)
        -- The driver may already press the throttle; the brakes hold the car.
        local drive = Controls.drive()
        self.input = hold
        car:step(dt, hold)
        car.revs = car.revs + ((drive.throttle > 0 and 0.62 or 0.12) - car.revs) * 0.12
        if number ~= self.waiting and number <= 3 and number > 0 then
            Hud.shout(tostring(number), 0.9)
            Game.sound("count", 0.6)
        end
        self.waiting = number
        if self.count <= 0 then
            Game.mode = "race"
            Hud.shout("Go!", 0.9, { 150, 236, 140, 255 })
            Game.sound("count", 0.8, 1.6)
        end
    elseif mode == "race" then
        self:race_step(dt)
    elseif mode == "finished" then
        self.after = self.after + dt
        local drive = Driver.drive(car, 0.4, 0)
        drive.throttle, drive.brake, drive.handbrake = 0, car.speed > 1 and car.s < Stage.length - 60 and 0.5 or 1, false
        if car.speed < 0.6 then drive = idle end
        self.input = drive
        car:step(dt, drive)
        if self.after > 2.6 and not Menu.page then
            Hud.show(false)
            Menu.results(self.result)
        end
    end
    if mode == "race" or mode == "countdown" then
        if Controls.pressed("camera") then
            Game.settings.camera = Game.settings.camera % #Camera.names + 1
            Camera.cut = true
            Hud.say(Camera.names[Game.settings.camera], 1.2)
        end
        if Controls.pressed("lights") then View.light(not View.lit) end
        if not Menu.page and (Controls.pressed("pause") or self.lost_focus) then Menu.pause() end
    end
    self.lost_focus = nil
    View.update(car, self.input, dt)
    Egrets.update(car, dt)
    local loud = mode == "title" and 0.35 or 1
    Sound.update(car, self.input, loud)
    Sound.land(Game.settings.time, math.abs(car.speed))
    if mode ~= "title" then
        Sound.events(car)
        if car.events.hit then Camera.shake(maze.math.clamp(car.events.hit / 30, 0.02, 0.3)) end
        if car.events.landed then Camera.shake(maze.math.clamp(car.events.landed * 0.16, 0.03, 0.22)) end
    end
    for key in pairs(car.events) do car.events[key] = nil end
    Hud.update(dt, self)
end

function Main:on_late_update(dt)
    if maze.scene.paused() then return end
    if Game.mode == "title" then
        if Menu.page == "garage" then Camera.around(self.car, dt, 6.2, -1.5) else Camera.watch(self.car, dt) end
    elseif Game.mode == "finished" and self.after > 2.2 then
        if not self.turned then Camera.cut, self.turned = true, true end
        Camera.around(self.car, dt, 7, 0)
    else
        self.turned = nil
        Camera.follow(self.car, dt)
    end
end

return Main

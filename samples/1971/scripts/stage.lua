local Menu=require("scripts/menu")
local Profile=require("scripts/profile")
local Sound=require("scripts/sound")
local Weather=require("scripts/weather")
local Cast=require("scripts/cast")
local Mission=require("scripts/mission")
local Controller=require("scripts/controller")
local Film=require("scripts/film")
local Moment=require("scripts/moment")
local Display=require("scripts/display")
local Hud=require("scripts/hud")
local Stage={runs_when_paused=true,open=Menu.open,flash=Weather.flash}

function Stage:on_start()
    math.randomseed(1971)
    for _,id in ipairs({"player","hero","camera","signal","register","medicine","ferry"}) do self[id]=maze.find(id) end
    self.x,self.y,self.z=self.player:position()
    self.d=Display.new()
    Profile.load(self)
    Cast.start(self)
    Weather.start(self)
    Sound.start(self)
    Sound.music(self,.52)
    self.clock=0
    -- The first pictures also draw the river behind the painting. So the film starts at once, with everything on the card.
    self.warm=8
    Film.ready(self)
    self:open("main")
    maze.events.on("window:focus_lost",function()
        if not self.menu and not self.film then self:open("pause") end
    end)
end

function Stage:on_update(dt)
    local d=self.d
    d:begin()
    Sound.update(self,dt)
    if self.menu then
        if self.warm>0 then
            self.warm=self.warm-1
            if self.warm==0 and self.title then self.camera:set("Camera3D",{active=false}) end
        end
        Menu.frame(self,d)
    elseif self.film then
        self.clock=self.clock+dt
        Film.update(self,dt)
        require("scripts/body").update(self,dt)
        Weather.update(self,dt)
        if self.film then Hud.frame(self,d) end
    elseif maze.input.pressed("pause") then
        self:open("pause")
    else
        self.clock=self.clock+dt
        self.saved=self.saved-dt
        self.fade=math.max(0,(self.fade or 0)-dt*.9)
        self.x,self.y,self.z=self.player:position()
        if maze.input.pressed("debug") then self.debug=not self.debug end
        Cast.update(self,dt)
        Mission.update(self,dt)
        Moment.update(self,dt)
        if not self.menu and not self.film then
            Controller.move(self,dt)
            Weather.update(self,dt)
            Hud.frame(self,d)
        end
    end
    if self.leave and not self.menu then
        self.leave=self.leave-maze.time.step()
        d.fade=math.max(0,self.leave*2)
        d:painting(10)
        d.fade=1
        if self.leave<=0 then self.leave=nil end
    end
    d:finish()
end

function Stage:on_late_update(dt)
    if not self.menu and not self.film then
        Controller.camera(self,dt)
        Moment.camera(self,dt)
    end
end

return Stage

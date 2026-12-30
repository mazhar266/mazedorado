local Sound=require("scripts/sound")
local N=require("scripts/navigation")
local Weather=require("scripts/weather")
local Film={}

function Film.start(g,id)
    g.film,g.elapsed=id,0
    Weather.settle(g)
    g.player:set_velocity(0,0,0)
    g.hero:play("idle")
    Sound.stop(g)
    Sound.music(g,.43)
    Sound.say(g,id=="arrival" and {"rafiq1"} or {"amina6","rafiq6"})
    g.camera:set("Camera3D",{fov=41})
    if id=="departure" then
        g.signal:set("MeshRenderer",{visible=true})
        g.signal:add("PointLight",{range=7,intensity=11,color={255,158,73}})
        Sound.effect(g,"boat",.65)
    end
end

function Film.update(g,dt)
    local arrival=g.film=="arrival"
    local total=arrival and 14 or 18
    g.elapsed=g.elapsed+dt
    local t=g.elapsed
    if t>=total or (t>.22 and maze.input.pressed("skip")) then
        g.film=nil
        Weather.settle(g)
        Sound.stop(g)
        if arrival then
            g.theme=.07
            g.teacher.body:play_overlay("wave",{restart=true})
            maze.log.info("on the path")
        else
            g.progress.complete=true
            maze.save.write("ferry",g.progress)
            g:open("end")
            maze.log.info("all aboard")
        end
        return
    end
    local function frame(x,y,z,u,h,v)
        g.camera:set_position(x,y,z)
        g.camera:look_at(u,h,v)
    end
    if arrival then
        if t<6 then frame(12-t*.89,3.8-.31*t,69-t*.64,0,1.53,53)
        elseif t<10 then frame(-5+t*.18,1.82,32,0,1.3,36)
        else frame(3.2-(t-10)*.6,2.4,39,0,1.4,17) end
    elseif t<6 then
        frame(-6.3+.23*t,2.52,51.9+.15*t,0,1.02,52.3)
    else
        local x=(t-6)*1.01
        local z=57+.094*(t-6)^2
        local deck=N.water-.04+.025*math.sin(1.7*t)
        g.ferry:set_position(x,deck,z)
        deck=deck+.19
        g.hero:set_position(x-2.7,deck,z)
        g.hero:set_rotation(0,180,0)
        g.ally.body:set_position(x-3.59,deck+.05,z)
        g.ally.body:set_rotation(0,60,0)
        g.teacher.body:set_position(x+2.68,deck,z)
        g.teacher.body:set_rotation(0,90,0)
        for i,a in ipairs(g.people) do
            a.body:set_position(x+(math.floor((i-1)/2)-1)*1.12,deck,z+(i%2==0 and .3 or -.3))
            N.pose(a,"crouch")
        end
        if t<11 then frame(x+7.7,2.26,z-4.9,x+1.6,1,z)
        else frame(-3,2+(t-11)*.24,50,x,1,z) end
    end
    g.fade=math.max(0,1-math.min(t,total-t))
end

-- The landing in the first light, for the main menu: a slow walk of the camera that never ends.
function Film.vista(g,dt)
    if g.view~="vista" then
        g.view="vista"
        Weather.settle(g)
        g.camera:set("Camera3D",{focus_distance=0})
    end
    g.drift=(g.drift or 0)+dt
    local t=g.drift
    local a=math.sin(t*.045)
    g.camera:set_position(-4.6+1.5*a,1.5+.18*math.sin(t*.07),36.6-.6*a)
    g.camera:look_at(3.4+.7*a,1.25,57)
    g.camera:set("Camera3D",{fov=46})
end

return Film

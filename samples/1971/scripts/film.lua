local Sound=require("scripts/sound")
local N=require("scripts/navigation")
local Weather=require("scripts/weather")
local Film={}
local M=maze.math

local function ease(a,b,t)
    t=M.clamp((t-a)/(b-a),0,1)
    return t*t*(3-2*t)
end

-- One picture of a film: where the camera stands, what it looks at, the lens, and what is sharp.
local function look(g,x,y,z,u,h,v,fov,focus,stop)
    g.camera:set_position(x,y,z)
    g.camera:look_at(u,h,v)
    g.camera:set("Camera3D",{fov=fov,focus_distance=focus or 0,f_stop=stop or 2.4})
end

local function far(x,y,z,u,h,v)
    return math.sqrt((x-u)^2+(y-h)^2+(z-v)^2)
end

local function ferry(g,x,z,t)
    local y=maze.water.height(x,N.water,z) or N.water
    y=y-.04+.02*math.sin(1.7*t)
    g.ferry:set_position(x,y,z)
    g.ferry:set_rotation(1.1*math.sin(t*1.3),0,.5*math.sin(t*.9))
    return y+.19
end

-- Arrival, 14 seconds: the boat comes in, Rafiq walks up the landing, and the camera takes its place behind him.
local function arrival(g,t)
    if t<5.6 then
        local k=ease(-2.5,6.4,t)
        local x,z=-8.4*(1-k),57+5.2*(1-k)^1.4
        local deck=ferry(g,x,z,t)
        g.hero:set_position(x+3.35,deck+.06,z+.1)
        g.hero:set_rotation(0,-62,0)
        g.hero:play("idle")
        local cx,cy,cz=8.6-.3*t,.7+.05*t,61.4-.3*t
        look(g,cx,cy,cz,x+1.1,1.16,z+.7,36,far(cx,cy,cz,x+3.35,1.3,z),2)
    elseif t<9.8 then
        ferry(g,0,57,t)
        local z=54.3-(t-5.6)*1.42
        g.hero:set_position(-.35,N.ground(-.35,z)+.01,z)
        g.hero:set_rotation(0,0,0)
        g.hero:stop_animation(.3)                                       -- body.lua gives the legs the speed of the way
        local cx,cy,cz=1.35-.09*(t-5.6),1.02+.03*(t-5.6),44.2-(t-5.6)*.34
        look(g,cx,cy,cz,-.3,1.36,z,33,far(cx,cy,cz,-.35,1.45,z),1.6)
    else
        ferry(g,0,57,t)
        local k=ease(9.8,13.2,t)
        local z=40.6-4.6*k
        g.hero:set_position(0,N.ground(0,z)+.01,z)
        g.hero:set_rotation(0,0,0)
        g.hero:stop_animation(.3)
        -- Ends exactly where the camera of the game begins.
        local e=ease(9.8,14,t)
        look(g,M.lerp(-2.5,.62,e),M.lerp(3.7,2.13,e),M.lerp(46.4,39.08,e),M.lerp(.2,.62,e),M.lerp(1.5,1.64,e),M.lerp(24,36,e),M.lerp(44,56,e))
    end
end

-- Departure, 18 seconds: the lamp and the register, the boat leaves, and the river takes it. Each of the two lines has
-- its own pictures.
local function departure(g,t)
    -- As on every film set, a soft light beside the camera keeps faces clear before a bright sky.
    if t<8 then g.fill:set_position(1.6,2.5,56.3)
    elseif t<12.7 then
        local x,_,z=g.ferry:position()
        g.fill:set_position(x+3.6,2.3,z+3.1)
    else g.fill:set("PointLight",{intensity=0}) end
    if t<8 then
        ferry(g,0,57,t)
        N.pose(g.teacher,"idle")
        g.hero:set_position(.66,.01,54.5)
        g.hero:set_rotation(0,98,0)
        g.teacher.body:set_position(-.52,.01,54.32)
        g.teacher.body:set_rotation(0,-86,0)
        for i,a in ipairs(g.people) do
            local x=i%2==0 and .9 or -1.2
            a.body:set_position(x,.01,52.3-1.05*math.floor((i-1)/2))
            a.body:set_rotation(0,180-x*14,0)
            N.pose(a,"idle")
        end
        g.ally.body:set_position(-1.45,.01,53.1)
        g.ally.body:set_rotation(0,170,0)
        -- Over his shoulder to her face, the lamp between them, the evening behind.
        local cx,cy,cz=2.05-.05*t,1.5-.012*t,55.75-.02*t
        look(g,cx,cy,cz,-.36,1.2,54.42,36-.4*t,far(cx,cy,cz,-.52,1.42,54.32),1.5)
        return
    end
    local s=t-8
    local x,z=-(.35*s+.075*s*s),57+.055*s*s
    local deck=ferry(g,x,z,t)
    g.hero:set_position(x-2.7,deck,z)
    g.hero:set_rotation(0,70,0)
    g.ally.body:set_position(x-3.6,deck+.05,z)
    g.ally.body:set_rotation(0,45,0)
    g.teacher.body:set_position(x+2.55,deck,z)
    g.teacher.body:set_rotation(0,78,0)
    N.pose(g.teacher,"idle")
    for i,a in ipairs(g.people) do
        a.body:set_position(x+(math.floor((i-1)/2)-1)*1.12,deck,z+(i%2==0 and .3 or -.3))
        a.body:set_rotation(0,i%2==0 and 200 or -20,0)
        N.pose(a,"boat")
    end
    if t<12.7 then
        local cx,cy,cz=x+4.6-.25*s,1.02+.05*s,z+5-.12*s
        look(g,cx,cy,cz,x+.45,.62,z,38,far(cx,cy,cz,x+1.4,1,z),2)
    else
        local k=t-12.7
        local cx,cy,cz=1.75+.05*k,.82+.2*k+.03*k*k,52.6-.1*k
        look(g,cx,cy,cz,x*.8-.4,.72+.1*k,z+1,45-.5*k,far(cx,cy,cz,x,1,z),3.2)
    end
end

function Film.start(g,id)
    g.film,g.elapsed=id,0
    Weather.settle(g)
    g.player:set_velocity(0,0,0)
    g.hero:play("idle")
    g.hero:set("MeshRenderer",{visible=true})
    Sound.stop(g)
    Sound.music(g,.43)
    Sound.say(g,id=="arrival" and {"rafiq1"} or {"amina6","rafiq6"})
    if id=="departure" then
        g.signal:set("MeshRenderer",{visible=true})
        g.signal:add("PointLight",{range=9,intensity=16,color={255,158,73},cast_shadows=true})
        g.fill=maze.create({components={Transform={position={1.6,2.5,56.3}},PointLight={range=7,intensity=7,color={255,232,208}}}})
        Sound.effect(g,"boat",.65)
    end
end

function Film.update(g,dt)
    local first=g.film=="arrival"
    local total=first and 14 or 18
    g.elapsed=g.elapsed+dt
    local t=g.elapsed
    if t>=total or (t>.22 and maze.input.pressed("skip")) then
        g.film,g.cam=nil,nil
        g.ferry:set_rotation(0,0,0)
        if first then g.ferry:set_position(0,N.water-.04,57) end
        g.camera:set("Camera3D",{focus_distance=0})
        if g.fill then g.fill:destroy() g.fill=nil end
        Weather.settle(g)
        Sound.stop(g)
        if first then
            g.theme=.07
            if t<total then g.fade=1 else g.fade=0 end                  -- a skipped film ends with a short dissolve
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
    if first then arrival(g,t) else departure(g,t) end
    g.fade=math.max(0,1-t/1.4,first and 0 or 1-(total-t)/1.6)
end

-- The landing in the first light, for the main menu: a slow walk of the camera that never ends.
function Film.vista(g,dt)
    if g.view~="vista" then
        g.view="vista"
        Weather.settle(g)
    end
    g.drift=(g.drift or 0)+dt
    local t=g.drift
    local a=math.sin(t*.045)
    look(g,-4.6+1.5*a,1.5+.18*math.sin(t*.07),36.6-.6*a,3.4+.7*a,1.25,57,46,19,2)
end

return Film

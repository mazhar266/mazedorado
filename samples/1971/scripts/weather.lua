local Sound=require("scripts/sound")
local Life=require("scripts/life")
local W={}
local M=maze.math

-- The light of the story. Each beat asks for a sky; the weather moves there slowly.
local plain={1,1,1}
local evening={1.08,1.06,1.04}
-- top, edge: the sky above and at the horizon, before it the clouds: how much they cover, how dark their thick parts are.
local function sky(rain,sun,color,more)
    local s={rain=rain,sun=sun,color=color,exposure=.05,ambient=.95,fog=.0085,light=1.1,forward=.6,warm=0,rich=1,contrast=1.08,gamma=plain,gain=plain,lamps=1,tall=-44,turn=-128,
        top={122,146,168},edge={196,206,208},cloud={204,211,218},cover=.9,thick=.62,haze={176,188,190}}
    for k,v in pairs(more) do s[k]=v end
    return s
end
local open=sky(.3,3.4,{255,232,198},{fog=.0072,light=.9,warm=.05,rich=1.03,tall=-41,turn=-132,top={104,138,170},edge={206,212,208},cover=.74,thick=.5,cloud={226,226,222}})
local grey=sky(.62,1.7,{214,222,230},{exposure=.24,ambient=1.12,fog=.0105,warm=-.1,rich=.95,lamps=1.25,cover=.96,thick=.74})
local dark=sky(1,.8,{200,212,226},{exposure=.14,fog=.0145,light=1.3,warm=-.2,rich=.88,ambient=1,lamps=1.6,tall=-52,turn=-120,cover=1,thick=.9,cloud={176,188,200},top={92,108,124},edge={164,176,182}})
local gold=sky(.08,5.2,{255,196,128},{exposure=-.6,ambient=1.1,light=.8,forward=.5,warm=.26,rich=1.1,contrast=1,gamma=evening,gain={1,.96,.88},lamps=1.9,tall=-15,turn=-112,
    cover=.66,thick=.5,cloud={236,206,176},top={112,132,156},edge={240,204,160},haze={196,184,166}})
local dusk=sky(.03,4.4,{255,176,108},{exposure=-.62,ambient=.95,fog=.0095,light=.85,forward=.5,warm=.3,rich=1.1,contrast=1.02,gamma=evening,gain={1,.95,.86},lamps=2.6,tall=-9.5,turn=-108,
    cover=.6,thick=.55,cloud={230,184,150},top={92,108,140},edge={244,186,130},haze={198,176,156}})
local dawn=sky(0,4,{255,206,150},{exposure=-.12,ambient=.8,fog=.0125,light=1,warm=.18,rich=1.06,contrast=1.04,lamps=1.6,tall=-11,turn=-206,cover=.62,thick=.45,cloud={232,210,190},top={116,140,166},edge={236,212,182},haze={190,186,178}})
local skies={open,open,grey,grey,open,grey,grey,dark,dark,grey,gold}

function W.sky(g)
    if g.film=="departure" or g.menu=="end" then return dusk end
    if g.vista then return dawn end
    if g.film=="arrival" or not g.index then return open end
    return skies[g.index] or grey
end

local function tone(c)
    return {math.floor(c[1]+.5),math.floor(c[2]+.5),math.floor(c[3]+.5)}
end

-- Goes from the present air a step k (1: at once) towards a sky.
local function go(s,to,k)
    for name,v in pairs(to) do
        if type(v)=="table" then
            local a=s[name] or {}
            for i=1,3 do a[i]=M.lerp(a[i] or v[i],v[i],k) end
            s[name]=a
        else s[name]=M.lerp(s[name] or v,v,k) end
    end
end

local function show(g,now)
    local s=g.air
    -- Holes in the clouds: now and then the sun comes through, and goes again.
    local gap=(1-s.cover)*1.6*math.sin((g.clock or 0)*.13)*math.sin((g.clock or 0)*.047+1)
    g.sun:set("DirectionalLight",{intensity=s.sun*M.clamp(1+gap,.55,1.5),color=tone(s.color)})
    g.sky:set("Environment",{fog_density=s.fog,fog_light=s.light,fog_forward=s.forward,exposure=s.exposure,ambient_intensity=s.ambient,temperature=s.warm,
        saturation=s.rich,contrast=s.contrast,gamma=s.gamma,gain=s.gain,
        clouds=s.cover,cloud_darkness=s.thick,cloud_color=tone(s.cloud),fog_color=tone(s.haze)})
    g.painted=(g.painted or 0)-.08
    if now or g.painted<=0 and math.abs(s.edge[3]-(g.edge or 0))>3 then  -- a new sky costs a little, so not in every picture
        g.painted,g.edge=1.5,s.edge[3]
        g.sky:set("Environment",{sky_color=tone(s.top),horizon_color=tone(s.edge),ground_color=tone(s.haze)})
    end
    g.climate:set("Weather",{rain=g.rain,wetness=.38+.5*g.rain,puddles=.66+.3*g.rain,wind_speed=2+3.4*g.rain})
    if math.abs((g.lit or 0)-s.lamps)>.03 then                       -- lamps are brighter the darker the day
        g.lit=s.lamps
        for _,lamp in ipairs(g.lamps) do lamp.body:set("PointLight",{intensity=lamp.power*s.lamps,range=4.5+2.2*s.lamps}) end
    end
end

function W.start(g)
    g.storm,g.sun,g.sky,g.climate,g.bolt=maze.find("rain"),maze.find("sun"),maze.find("sky"),maze.find("weather"),maze.find("flash")
    g.rain,g.thunder,g.weather,g.near_rain=.46,26,0,0
    g.air,g.lamps,g.eaves,g.glows={},{},{},{}
    for _,e in ipairs(maze.find_all("lamp")) do table.insert(g.lamps,{body=e,power=e:get("PointLight","intensity")}) end
    for tag,list in pairs({drops=g.eaves,firefly=g.glows}) do
        for _,e in ipairs(maze.find_all(tag)) do
            local x,_,z=e:position()
            table.insert(list,{body=e,x=x,z=z,rate=0})
        end
    end
    Life.start(g)
    W.settle(g)
    g.flare=maze.create({components={Transform={},ParticleEmitter3D={
        rate=0,burst=13,gravity=3,speed=1.9,spread=80,blend="additive",size_start=.18,size_end=.02,
        color_start={255,179,73},lifetime=.096,intensity=5}}})
end

-- At once, for a new chapter or a film.
function W.settle(g)
    local to=W.sky(g)
    go(g.air,to,1)
    -- The sun turns only at a cut: each other angle would draw every shadow again.
    g.sun:set_rotation(to.tall,to.turn,0)
    g.near_rain=0
    show(g,true)
end

-- Drops from the roofs and fireflies live only around the camera.
local function around(list,x,z,reach,rate)
    for _,e in ipairs(list) do
        local want=(e.x-x)^2+(e.z-z)^2<reach*reach and rate or 0
        if math.abs(want-e.rate)>rate*.2 or (want==0)~=(e.rate==0) then
            e.rate=want
            e.body:set("ParticleEmitter3D",{rate=want})
        end
    end
end

function W.flash(g,body)
    local x,y,z=body:node_position("muzzle")
    if x then
        g.flare:set_position(x,y,z)
        g.flare:set("ParticleEmitter3D",{trigger=g.flare:get("ParticleEmitter3D","trigger")+1})
    end
end

function W.update(g,dt)
    local t=g.clock
    Life.update(g,dt)
    g.weather,g.thunder=g.weather-dt,g.thunder-dt
    if g.thunder<0 then
        g.thunder=29+math.random()*24
        g.strike=math.random()*.5+.5
        Sound.effect(g,"thunder",.44)
    end
    -- Two flickers far away, some time before the sound of the next one
    local bolt=0
    if g.thunder<1.6 and g.rain>.35 then
        local k=1.6-g.thunder
        bolt=(k<.09 and 1 or k>.17 and k<.24 and .7 or k>=.24 and k<.6 and .7*(1-(k-.24)/.36) or 0)*(g.strike or .7)*2.4
    end
    if bolt~=g.lightning then
        g.lightning=bolt
        g.bolt:set("DirectionalLight",{intensity=bolt})
    end
    if g.weather>0 then return end
    g.weather=.08
    local s=g.air
    go(s,W.sky(g),.017)
    local x,y,z=g.camera:position()
    local roof=maze.physics.raycast(g.x,g.y+1,g.z,g.x,g.y+4,g.z,{ignore=g.player})
    g.inside=roof~=nil and roof.entity:name()=="roof"
    g.rain=M.clamp(s.rain+.22*math.sin(t*.091)*(s.rain>.2 and 1 or .2),0,1)
    g.storm:set_position(x,y+5,z)
    g.storm:set("ParticleEmitter3D",{rate=g.inside and 0 or g.rain*3600})
    g.near_rain=g.near_rain-.08
    if g.near_rain<=0 then
        g.near_rain=.6
        around(g.eaves,x,z,26,math.floor(6+34*g.rain))
        around(g.glows,x,z,34,s.lamps>1.8 and 5 or 0)
    end
    show(g)
end

return W

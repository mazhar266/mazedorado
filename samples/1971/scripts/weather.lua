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
local open=sky(.3,3.2,{255,234,204},{lamps=.62,exposure=.18,ambient=1.18,fog=.0074,light=.9,warm=.04,rich=1.03,tall=-41,turn=-132,top={118,140,160},edge={204,210,208},cover=.84,thick=.54,cloud={222,223,220}})
local grey=sky(.62,1.8,{218,224,230},{exposure=.5,ambient=1.42,fog=.0092,warm=-.07,rich=.98,lamps=.74,cover=.96,thick=.7})
local dark=sky(1,.95,{204,214,226},{contrast=1.14,exposure=.7,ambient=1.55,fog=.0112,light=1.2,warm=-.15,rich=.93,lamps=1.9,tall=-52,turn=-120,cover=1,thick=.86,cloud={186,197,207},top={100,116,132},edge={174,185,190}})
local gold=sky(.08,5,{255,212,160},{exposure=-.26,ambient=1.28,light=.78,forward=.5,warm=.19,rich=1.08,contrast=1.04,gamma=evening,gain={1,.985,.95},lamps=1.9,tall=-15,turn=-112,
    cover=.66,thick=.5,cloud={228,210,192},top={118,140,166},edge={234,210,178},haze={190,190,182}})
-- Dusk: only the sun and what it touches is orange; the shade stays cool, so that clothes and river keep their own colours.
local dusk=sky(.03,4.1,{255,204,156},{exposure=-.02,ambient=1.28,fog=.0085,light=.75,forward=.5,warm=.17,rich=1.1,contrast=1.1,gamma=evening,gain={1,.975,.92},lamps=2.4,tall=-9.5,turn=-108,
    cover=.6,thick=.55,cloud={224,203,192},top={98,126,170},edge={236,198,160},haze={174,180,190}})
local dawn=sky(0,4,{255,206,150},{exposure=-.12,ambient=.8,fog=.0125,light=1,warm=.18,rich=1.06,contrast=1.04,lamps=1.6,tall=-11,turn=-206,cover=.62,thick=.45,cloud={232,210,190},top={116,140,166},edge={236,212,182},haze={190,186,178}})
-- From one beat to the next it only grows darker until the bridge, and lighter from there on: one line through the story.
local function between(a,b,k)
    local s={}
    for name,v in pairs(a) do
        local w=b[name]
        if type(v)=="table" then s[name]={M.lerp(v[1],w[1],k),M.lerp(v[2],w[2],k),M.lerp(v[3],w[3],k)}
        else s[name]=M.lerp(v,w,k) end
    end
    return s
end
local skies={open,open,between(open,grey,.35),between(open,grey,.7),between(open,grey,.85),grey,between(grey,dark,.4),dark,dark,between(dark,grey,.75),gold}

function W.sky(g)
    if g.film=="departure" or g.menu=="end" then return dusk end
    if g.vista then return dawn end
    if g.film=="arrival" or not g.index then return open end
    return skies[g.index] or grey
end

-- Under a roof the eye opens: how much brighter the picture and the light from all sides become there.
local room={exposure=.62,ambient=1.15}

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
    local open_eye=g.adapted or 0
    g.sky:set("Environment",{fog_density=s.fog,fog_light=s.light,fog_forward=s.forward,
        exposure=s.exposure+room.exposure*open_eye,ambient_intensity=s.ambient*M.lerp(1,room.ambient,open_eye),temperature=s.warm,
        saturation=s.rich,contrast=s.contrast,gamma=s.gamma,gain=s.gain,
        clouds=s.cover,cloud_darkness=s.thick,cloud_color=tone(s.cloud),fog_color=tone(s.haze)})
    g.painted=(g.painted or 0)-.08
    if now or g.painted<=0 and math.abs(s.edge[3]-(g.edge or 0))>3 then  -- a new sky costs a little, so not in every picture
        g.painted,g.edge=1.5,s.edge[3]
        g.sky:set("Environment",{sky_color=tone(s.top),horizon_color=tone(s.edge),ground_color=tone(s.haze)})
    end
    g.climate:set("Weather",{rain=g.rain,wetness=.34+.42*g.rain,puddles=.66+.3*g.rain,wind_speed=2+3.4*g.rain})
    if math.abs((g.lit or 0)-s.lamps)>.03 then                       -- lamps are brighter the darker the day
        g.lit=s.lamps
        for _,lamp in ipairs(g.lamps) do lamp.body:set("PointLight",{intensity=lamp.power*s.lamps,range=6.5+2.4*s.lamps}) end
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
    g.near_rain,g.adapted=0,0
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
    go(s,W.sky(g),.0045)                                              -- half of the way in twelve seconds
    local x,y,z=g.camera:position()
    local roof=maze.physics.raycast(g.x,g.y+1,g.z,g.x,g.y+4,g.z,{ignore=g.player})
    g.inside=roof~=nil and roof.entity:name()=="roof"
    -- The camera may still stand outside of the door; then the eye opens a little less, or the yard would turn white.
    local above=g.inside and not g.film and maze.physics.raycast(x,y,z,x,y+4,z,{ignore=g.player})
    local open_eye=above and (above.entity:name()=="roof" and 1 or .85) or g.inside and not g.film and .85 or g.moment and g.moment.shade and .55 or 0
    g.adapted=M.approach(g.adapted or 0,open_eye,.08*1.8)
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

-- A soft light from beside the camera, as every film set has: faces stay clear before a bright yard or an evening sky.
-- c: where the camera is, t: whom it looks at, k: how strong it is there. Without c it goes out.
function W.soft(g,cx,cy,cz,tx,ty,tz,k)
    if not cx then
        if g.soft then g.soft:destroy() g.soft=nil end
        return
    end
    if not g.soft then g.soft=maze.create({components={Transform={},PointLight={range=4,intensity=0,color={255,238,218}}}}) end
    local x,y,z=tx+(cx-tx)*.3,ty+(cy-ty)*.3+.45,tz+(cz-tz)*.3           -- nearer to the face than to whoever listens
    local far=(x-tx)^2+(y-ty)^2+(z-tz)^2
    g.soft:set_position(x,y,z)
    g.soft:set("PointLight",{intensity=k*far,range=2.4*math.sqrt(far)+1.5})
end

return W

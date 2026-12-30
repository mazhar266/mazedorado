local Sound=require("scripts/sound")
local W={}
local M=maze.math

-- The light of the story. Each beat asks for a sky; the weather moves there slowly.
-- rain, light of the sun, its colour, exposure, fog, warmth, colour, height of the sun
local grey={rain=.62,sun=1.5,color={214,222,230},exposure=.05,fog=.0105,warm=-.1,rich=.94,tall=-46,turn=-128,ambient=.95}
local open={rain=.3,sun=3.6,color={255,232,198},exposure=.05,fog=.0075,warm=.06,rich=1.04,tall=-36,turn=-132,ambient=.95}
local dark={rain=1,sun=.7,color={200,212,226},exposure=-.02,fog=.0145,warm=-.2,rich=.86,tall=-52,turn=-120,ambient=.88}
local gold={rain=.1,sun=5.2,color={255,196,128},exposure=.0,fog=.0085,warm=.26,rich=1.1,tall=-15,turn=-112,ambient=.8}
local dusk={rain=.04,sun=2.6,color={255,164,104},exposure=.12,fog=.0095,warm=.3,rich=1.08,tall=-6.5,turn=-104,ambient=.66}
local dawn={rain=.0,sun=4.2,color={255,206,150},exposure=.0,fog=.0125,warm=.2,rich=1.06,tall=-11,turn=-206,ambient=.72}
local skies={open,open,grey,grey,open,grey,grey,dark,dark,grey,gold}

function W.sky(g)
    if g.film=="departure" or g.menu=="end" then return dusk end
    if g.vista then return dawn end
    if g.film=="arrival" or not g.index then return open end
    return skies[g.index] or grey
end

local function show(g)
    local s=g.air
    g.sun:set("DirectionalLight",{intensity=s.sun,color={math.floor(s.r+.5),math.floor(s.g+.5),math.floor(s.b+.5)}})
    g.sky:set("Environment",{fog_density=s.fog,exposure=s.exposure,ambient_intensity=s.ambient,temperature=s.warm,saturation=s.rich})
    g.climate:set("Weather",{rain=g.rain,wetness=.55+.45*g.rain,puddles=.62+.3*g.rain,wind_speed=2+3.4*g.rain})
end

function W.start(g)
    g.storm,g.sun,g.sky,g.climate,g.bolt=maze.find("rain"),maze.find("sun"),maze.find("sky"),maze.find("weather"),maze.find("flash")
    g.rain,g.thunder,g.weather=.46,26,0
    g.air={}
    W.settle(g)
    g.flare=maze.create({components={Transform={},ParticleEmitter3D={
        rate=0,burst=13,gravity=3,speed=1.9,spread=80,blend="additive",size_start=.18,size_end=.02,
        color_start={255,179,73},lifetime=.096,intensity=5}}})
end

-- At once, for a new chapter or a film.
function W.settle(g)
    local to=W.sky(g)
    local s=g.air
    for k,v in pairs(to) do if k~="color" then s[k]=v end end
    s.r,s.g,s.b=to.color[1],to.color[2],to.color[3]
    -- The sun turns only at a cut: each other angle would draw every shadow again.
    g.sun:set_rotation(s.tall,s.turn,0)
    show(g)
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
    local to,s=W.sky(g),g.air
    for k,v in pairs(to) do if k~="color" then s[k]=M.damp(s[k],v,.22,.08) end end
    s.r,s.g,s.b=M.damp(s.r,to.color[1],.22,.08),M.damp(s.g,to.color[2],.22,.08),M.damp(s.b,to.color[3],.22,.08)
    local x,y,z=g.camera:position()
    local roof=maze.physics.raycast(g.x,g.y+1,g.z,g.x,g.y+4,g.z,{ignore=g.player})
    g.inside=roof~=nil and roof.entity:name()=="roof"
    g.rain=M.clamp(s.rain+.22*math.sin(t*.091)*(s.rain>.2 and 1 or .2),0,1)
    g.storm:set_position(x,y+5,z)
    g.storm:set("ParticleEmitter3D",{rate=g.inside and 0 or g.rain*3600})
    show(g)
end

return W

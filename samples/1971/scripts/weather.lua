local Sound=require("scripts/sound")
local W={}

function W.start(g)
    g.storm,g.sun,g.sky=maze.find("rain"),maze.find("sun"),maze.find("sky")
    g.rain,g.thunder,g.weather= .46,26,0
    g.plants={}
    for _,e in ipairs(maze.find_all("wind")) do
        local _,angle=e:rotation()
        table.insert(g.plants,{e,angle})
    end
    g.flare=maze.create({components={Transform={},ParticleEmitter3D={
        rate=0,burst=13,gravity=3,speed=1.9,spread=80,blend="additive",size_start=.18,size_end=.02,
        color_start={255,179,73},lifetime=.096,intensity=5}}})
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
        Sound.effect(g,"thunder",.44)
    end
    if g.weather>0 then return end
    g.weather=.08
    local x,y,z=g.camera:position()
    local roof=maze.physics.raycast(g.x,g.y+1,g.z,g.x,g.y+4,g.z,{ignore=g.player})
    g.inside=roof and roof.entity:name()=="roof"
    g.rain=.57+.39*math.sin(t*.091)
    g.storm:set_position(x,y+5,z)
    g.storm:set("ParticleEmitter3D",{rate=g.inside and 0 or 770+g.rain*3050})
    g.sun:set("DirectionalLight",{intensity=g.thunder<.16 and 5 or 2.98-1.6*g.rain})
    g.sky:set("Environment",{fog_density=.011+.012*g.rain})
    for i,p in ipairs(g.plants) do p[1]:set_rotation(0,p[2],4*math.sin(t*2+i)) end
end

return W

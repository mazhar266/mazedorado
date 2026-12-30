local P = {}
local defaults={lang=1,music=6,effects=7,voice=10,level=2,shake=4,sensitivity=5,size=2,quality=2}
local keys={"interact","focus","cover","prone","reload","swap","shoulder"}
-- Every step sets all that it needs, so that no value of another step stays.
-- detail_distance: how far plants and small things are drawn; it also moves the levels of detail.
-- still_shadows: the shadows of what stands still are drawn again only after so many metres; those of leaves then do not sway.
-- A smaller picture with "temporal" gets most of its details back from the pictures before; at full size it calms thin leaves.
local settings={
    {quality="low",wind_shadows=false,still_shadows=2,render_scale=.63,anti_aliasing="fast",upscaling="simple",texture_detail=.5,shadow_size=1024,shadow_cascades=2,shadow_distance=26,local_shadow_size=0,bloom=0,
        detail_distance=.5,volumetric_fog=0,reflections=0,contact_shadows=false,depth_of_field=0,motion_blur=false,ambient_occlusion=false},
    {quality="medium",wind_shadows=false,still_shadows=2,render_scale=.62,anti_aliasing="temporal",upscaling="temporal",texture_detail=.5,shadow_size=1024,shadow_cascades=2,shadow_distance=30,local_shadow_size=0,bloom=.038,
        detail_distance=.62,volumetric_fog=1,reflections=1,contact_shadows=false,depth_of_field=1,motion_blur=false,ambient_occlusion=true},
    {quality="high",wind_shadows=false,still_shadows=1,render_scale=.8,anti_aliasing="temporal",upscaling="temporal",texture_detail=1,shadow_size=1536,shadow_cascades=3,shadow_distance=56,local_shadow_size=1024,bloom=.05,
        detail_distance=1,volumetric_fog=2,reflections=2,contact_shadows=true,depth_of_field=2,motion_blur=true,ambient_occlusion=true},
    {quality="ultra",wind_shadows=true,still_shadows=0,render_scale=1,anti_aliasing="temporal",upscaling="temporal",texture_detail=1,shadow_size=2048,shadow_cascades=4,shadow_distance=80,local_shadow_size=2048,bloom=.06,
        detail_distance=1.3,volumetric_fog=3,reflections=3,contact_shadows=true,depth_of_field=3,motion_blur=true,ambient_occlusion=true},
    {quality="ultra",wind_shadows=true,still_shadows=0,render_scale=1.25,anti_aliasing="temporal",upscaling="temporal",texture_detail=1,shadow_size=3072,shadow_cascades=4,shadow_distance=100,local_shadow_size=4096,bloom=.066,
        detail_distance=1.7,volumetric_fog=3,reflections=3,contact_shadows=true,depth_of_field=3,motion_blur=true,ambient_occlusion=true}
}
P.keys=keys
P.labels={interact="E",focus="F",cover="C",prone="Z",reload="R",swap="Q",shoulder="V"}

function P.apply(g)
    maze.graphics.set(settings[g.opt.quality])
end

function P.load(g)
    local settings=maze.save.read("options") or {}
    g.opt,g.bind={},{}
    local low={lang=1,level=1,sensitivity=1,quality=1}
    local high={lang=2,level=3,size=3,quality=5}
    for k,value in pairs(defaults) do
        local n=math.tointeger(settings[k])
        g.opt[k]=n and maze.math.clamp(n,low[k] or 0,high[k] or 10) or value
    end
    local used={}
    for _,key in ipairs(keys) do
        local binding=settings[key] or key
        if not P.labels[binding] or used[binding] then
            for _,k in ipairs(keys) do g.bind[k]=k end
            break
        end
        g.bind[key],used[binding]=binding,true
    end
    g.progress=maze.save.read("ferry") or {chapter=0,unlocked=1}
    local p=g.progress
    local count=#require("scripts/story").checkpoints
    p.chapter=maze.math.clamp(math.tointeger(p.chapter) or 0,0,count)
    p.unlocked=maze.math.clamp(math.tointeger(p.unlocked) or 1,math.max(1,p.chapter),count)
    P.apply(g)
end

function P.settings(g)
    local data={}
    for k,v in pairs(g.opt) do data[k]=v end
    for k,v in pairs(g.bind) do data[k]=v end
    maze.save.write("options",data)
end

function P.save(g,chapter)
    local p=g.progress
    p.chapter,p.unlocked=chapter,math.max(p.unlocked,chapter)
    p.letter=g.letter
    local ok,message=maze.save.write("ferry",p)
    if not ok then maze.log.warn(message) end
    g.saved=ok and 3 or 0
    maze.log.info("checkpoint",chapter)
end

return P

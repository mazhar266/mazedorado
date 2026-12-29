local P = {}
local defaults={lang=1,music=6,effects=7,voice=10,level=2,shake=4,sensitivity=5,size=2,quality=2}
local keys={"interact","focus","cover","prone","reload","swap","shoulder"}
local settings={
    {"low",.63,1024,2,32,0}, {"medium",.8,1024,2,42,.038},
    {"high",1,1536,3,54,.05}, {"high",1,2048,4,70,.064}, {"high",1.25,2304,4,85,.073}
}
P.keys=keys
P.labels={interact="E",focus="F",cover="C",prone="Z",reload="R",swap="Q",shoulder="V"}

function P.apply(g)
    local p=settings[g.opt.quality]
    maze.graphics.set({quality=p[1],render_scale=p[2],shadow_size=p[3],shadow_cascades=p[4],
        shadow_distance=p[5],bloom=p[6],local_shadow_size=0})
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

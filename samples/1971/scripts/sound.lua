local Sound = {}

function Sound.start(g)
    g.loops = {}
    for _, name in ipairs({"rain","birds","insects","wind","river"}) do
        g.loops[name] = maze.audio.play("sounds/"..name,{loop=true,volume=0})
    end
    g.queue = {}
end

function Sound.music(g,level)
    g.theme = level
    if g.music then maze.audio.stop(g.music) end
    g.music = maze.audio.play("sounds/crossing",{volume=level*g.opt.music/10,loop=true})
end

function Sound.effect(g,id,level,x,z)
    local opts = {volume=level*g.opt.effects/10,pitch=.93+.14*math.random()}
    if x then
        opts.x,opts.y,opts.z,opts.min_distance,opts.max_distance = x,1,z,8,66
        if maze.physics.raycast(x,1,z,g.x,1.4,g.z,{ignore=g.player}) then opts.volume=opts.volume*.36 end
    end
    maze.audio.play("sounds/"..id,opts)
end

function Sound.stop(g)
    if g.voice then maze.audio.stop(g.voice) end
    g.voice,g.line,g.queue = nil,nil,{}
end

function Sound.say(g,lines)
    for _,id in ipairs(lines or {}) do table.insert(g.queue,id) end
end

function Sound.update(g,dt)
    local v = g.opt.effects/10
    local quiet = g.menu and .22 or 1
    maze.audio.set_volume(g.loops.wind,.15*v*quiet)
    maze.audio.set_volume(g.loops.birds,.28*v*quiet*(1-g.rain*.7))
    maze.audio.set_volume(g.loops.insects,.11*v*quiet)
    maze.audio.set_volume(g.loops.river,.47*v*quiet*maze.math.clamp((g.z-17)/34,0,1))
    maze.audio.set_volume(g.loops.rain,(.14+.26*g.rain)*v*quiet*(g.inside and .34 or 1))
    maze.audio.set_volume(g.music,g.theme*g.opt.music/10*(g.line and .27 or 1))
    if g.menu then
        if g.line then
            maze.audio.stop(g.voice)
            table.insert(g.queue,1,g.line)
            g.voice,g.line=nil,nil
        end
        return
    end
    if g.line then maze.audio.set_volume(g.voice,g.opt.voice/10) end
    if g.line then
        g.speech = g.speech-dt
        if g.speech<=0 then g.line=nil end
    end
    if not g.line and #g.queue>0 then
        g.line,g.speech = table.remove(g.queue,1),8
        g.voice = maze.audio.play("sounds/"..g.line,{volume=g.opt.voice/10})
    end
end

return Sound

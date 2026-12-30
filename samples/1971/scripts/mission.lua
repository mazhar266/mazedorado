local story=require("scripts/story")
local Cast=require("scripts/cast")
local C=require("scripts/controller")
local N=require("scripts/navigation")
local Film=require("scripts/film")
local Sound=require("scripts/sound")
local Profile=require("scripts/profile")
local Weather=require("scripts/weather")
local Moment=require("scripts/moment")
local Mission={}

function Mission.stage(g,index)
    g.index,g.node,g.beat=index,1,story.beats[index]
    g.hero:set("MeshRenderer",{visible=true})
    g.register:set("MeshRenderer",{visible=index<=2})
    g.medicine:set("MeshRenderer",{visible=index<=6})
    g.signal:set("MeshRenderer",{visible=false})
    if g.signal:has("PointLight") then g.signal:remove("PointLight") end
    for i,checkpoint in ipairs(story.checkpoints) do
        if index==checkpoint[1] then
            Profile.save(g,i)
            g.pack={24,20}
            g.hp=100
        end
    end
    Cast.stage(g)
    maze.log.info("objective",index,math.floor(maze.time.now()*60+.5))
end

function Mission.load(g,chapter,opening)
    g:open(nil)
    g.view,g.told,g.moment,g.back=nil,nil,nil,nil
    Weather.soft(g)
    Sound.stop(g)
    g.letter=not opening and g.progress.letter or false
    local cp=story.checkpoints[chapter]
    g.x,g.y,g.z,g.yaw,g.facing=cp[2],N.ground(cp[2],cp[3])+.03,cp[3],cp[4],cp[4]
    g.player:set_position(g.x,g.y,g.z)
    g.hero:set_position(g.x,g.y,g.z)
    g.hero:set_rotation(0,g.yaw,0)
    g.ferry:set_position(0,N.water-.04,57)
    g.film,g.clock,g.height,g.hold=nil,0,nil,nil
    N.place(g.ally,g.x-2,opening and 14 or g.z+1,180)
    C.ready(g)
    Mission.stage(g,cp[1])
    if opening then Film.start(g,"arrival") else
        g.theme=.07
        maze.log.info("resumed chapter",chapter)
    end
    Weather.settle(g)
end

function Mission.update(g,dt)
    if g.hp<=0 then g:open("lost") maze.log.info("return to checkpoint") return end
    local path=g.beat.path
    local node=path[g.node]
    while g.node<#path and N.distance(g.x,g.z,node[1],node[2])<1.6 do
        g.node=g.node+1
        node=path[g.node]
    end
    local dest=path[#path]
    g.tx,g.tz=node[1],node[2]
    g.last=g.node==#path
    g.nearLetter=not g.letter and N.distance(g.x,g.z,-9,6)<2.33
    g.reached=N.distance(g.x,g.z,dest[1],dest[2])<2.22
    g.waiting=false
    for _,a in ipairs(g.escort) do
        if N.distance(a.x,a.z,dest[1],dest[2])>8 then g.waiting=true end
    end
    if g.straggler then
        g.tx,g.tz,g.last=g.straggler.x,g.straggler.z,false
    elseif g.reached and g.threats>0 then
        for _,a in ipairs(g.guards) do
            if a.active and a.hp>0 then g.tx,g.tz,g.last=a.x,a.z,false break end
        end
    end
    g.distance=N.distance(g.x,g.z,g.tx,g.tz)
    if g.debug and math.floor(maze.time.now()*60+.5)%600==0 then
        maze.log.info("route",g.index,math.floor(g.x),math.floor(g.z),g.threats,g.straggler and "catch" or "moving")
    end
    if not maze.input.pressed(g.bind.interact) then return end
    if g.nearLetter then
        g.letter=true
        maze.log.info("letter recovered")
        Profile.save(g,g.progress.chapter)
        g:open("letter")
    elseif g.reached and g.threats==0 and not g.waiting then
        g.hero:play_overlay("interact",{restart=true})
        Sound.effect(g,"cloth",.7)
        Sound.say(g,g.beat.lines)
        if g.index==#story.beats then Film.start(g,"departure")
        else
            Mission.stage(g,g.index+1)
            Moment.start(g)
        end
    end
end

return Mission

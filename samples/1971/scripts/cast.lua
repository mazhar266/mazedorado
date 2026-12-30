local N = require("scripts/navigation")
local Sound = require("scripts/sound")
local story = require("scripts/story")
local Body = require("scripts/body")
local Cast = {}

local function actor(name)
    local body = maze.find(name)
    local x,_,z = body:position()
    return {body=body,x=x,z=z,yaw=180}
end

local function home(i)
    return (i%2==0 and 1 or -1)*(1.6+math.floor((i-1)/2)*1.32),8
end

function Cast.start(g)
    g.ally,g.teacher = actor("ally"),actor("teacher")
    g.people,g.guards={},{}
    for i=1,6 do g.people[i]=actor("guest"..i) end
    for i=1,3 do g.guards[i]=actor("guard"..i) end
    Body.start(g)
end

function Cast.stage(g)
    g.escort = {}
    local group = g.beat.escort
    for i,a in ipairs(g.people) do
        local family = math.ceil(i/2)
        local at = 3+family*2+(family==3 and 1 or 0)
        if g.index>at then
            local x,z=home(i)
            N.place(a,x,z,180)
        else
            local path = story.beats[at-1].path
            local target = path[#path]
            N.place(a,target[1]+(i%2==0 and 1.42 or -.71),target[2]-1,180)
        end
        N.pose(a,"idle")
        if group==family or group==4 then table.insert(g.escort,a) end
    end
    N.place(g.teacher,.78,10,180)
    N.pose(g.teacher,"idle")
    if group==4 then table.insert(g.escort,g.teacher) end
    for i,a in ipairs(g.escort) do a.node,a.delay=1,(i-1)*.52 end
    g.straggler=nil
    local patrol = story.patrols[g.index] or {}
    for i,a in ipairs(g.guards) do
        local p=patrol[i]
        Body.visible(a,p~=nil)
        a.path,a.active,a.state,a.hp=p,p~=nil,"patrol",2
        a.node,a.wait,a.cool,a.think,a.seen,a.alert=3,0,2+i*.33,i*.04,false,0
        if p then
            N.place(a,p[1],p[2],N.heading(p[3]-p[1],p[4]-p[2]))
            N.pose(a,"idle")
        end
    end
    g.ally.cool=4
end

function Cast.hit(g,a)
    a.hp=a.hp-1
    Body.hit(a)
    Sound.effect(g,"hit",.65,a.x,a.z)
    a.cool,a.wait=1.5,0
    a.state=a.hp<=0 and "withdraw" or "cover"
end

local function patrol(g,a,dt)
    local p=a.path
    if a.state=="withdraw" then
        if N.walk(g,a,p[7],p[8],dt,3.8,true) then
            Body.visible(a,false)
            a.active=false
        end
        return
    end
    a.d=N.distance(g.x,g.z,a.x,a.z)
    a.think,a.alert,a.cool=a.think-dt,a.alert-dt,a.cool-dt
    if a.d>74 then N.pose(a,"idle") return end
    if a.think<=0 then
        a.think=.17
        local angle = math.rad(a.yaw-N.heading(g.x-a.x,g.z-a.z))
        local detect = g.prone and 11 or g.low and 17 or 29
        a.seen = a.d<detect and (math.cos(angle)>-.23 or a.d<12 or a.alert>0)
            and N.clear(g,a.x,a.z,g.x,g.z,1.37,g.y+g.eye)
        if a.seen or (g.shot>.05 and a.d<42) then
            a.u,a.v,a.alert=g.x,g.z,5
        end
    end
    if a.state=="cover" then
        a.wait=a.wait+dt
        if a.wait>2.4 or N.walk(g,a,p[5],p[6],dt,3,true) then
            a.state,a.wait="duck",1.24
        end
    elseif a.state=="duck" and a.wait>0 then
        a.wait=a.wait-dt
        N.pose(a,"cover")
    elseif a.seen then
        a.state="watch"
        N.place(a,a.x,a.z,N.heading(g.x-a.x,g.z-a.z))
        N.pose(a,"aim")
        Body.point(a,g.x,g.y+g.eye*.82,g.z)
        if a.cool<=0 and N.clear(g,a.x,a.z,g.x,g.z,1.37,g.eye+g.y) then
            a.cool=({3.4,2.4,1.65})[g.opt.level]
            Body.fire(a)
            Sound.effect(g,"report",.74,a.x,a.z)
            g:flash(a.body)
            if not g.protected then
                g.hp=math.max(0,g.hp-({7,14,24})[g.opt.level])
                g.hurt,g.safe=.5,0
                Body.hit(g.hero_body)
                Sound.effect(g,"hit",.64)
            end
        end
    elseif a.alert>0 then
        a.state="search"
        N.walk(g,a,a.u,a.v,dt,1.42,true)
    else
        a.state="patrol"
        if N.walk(g,a,p[a.node],p[a.node+1],dt,1.22,true) then a.node=4-a.node end
    end
end

function Cast.update(g,dt)
    g.threats=0
    local danger
    for _,a in ipairs(g.guards) do
        if a.active then
            patrol(g,a,dt)
            if a.hp>0 then
                g.threats=g.threats+1
                if a.seen then danger=a end
            end
        end
    end
    local ally=g.ally
    ally.cool=ally.cool-dt
    if g.index>=4 then
        if danger and N.distance(ally.x,ally.z,danger.x,danger.z)<26
            and N.clear(g,ally.x,ally.z,danger.x,danger.z) then
            N.place(ally,ally.x,ally.z,N.heading(danger.x-ally.x,danger.z-ally.z))
            N.pose(ally,"aim")
            Body.point(ally,danger.x,(danger.y or 0)+1.2,danger.z)
            if ally.cool<0 then
                ally.cool=5.1
                Body.fire(ally)
                Sound.effect(g,"report",.48,ally.x,ally.z)
                g:flash(ally.body)
                Cast.hit(g,danger)
            end
        elseif N.distance(ally.x,ally.z,g.x,g.z)>3.4 then
            N.walk(g,ally,g.x-1.6,g.z+1,dt,3.45,true)
        else N.pose(ally,"idle") end
    end
    local catchDistance = g.straggler and 12 or 22
    g.straggler=nil
    for i,a in ipairs(g.escort) do
        local d=N.distance(a.x,a.z,g.x,g.z)
        a.delay=a.delay-dt
        local node=g.beat.path[a.node]
        if d>catchDistance then g.straggler=a end
        local ahead=a.node>g.node or (a.node==g.node and node and
            N.distance(a.x,a.z,node[1],node[2])<N.distance(g.x,g.z,node[1],node[2]))
        if node and (not ahead or d<3) and d<25 and a.delay<=0 and not danger then
            local prev=g.beat.path[a.node-1]
            local start=g.index==10 and 84 or g.index==5 and 94 or g.index==7 and -87 or 0
            local alongX=math.abs(node[1]-(prev and prev[1] or start))>5
            local lane=(i%2==0 and .64 or -.64)
            local u,v=node[1]+(alongX and 0 or lane),node[2]+(alongX and lane or 0)
            if g.index==11 and a.node==2 then v=v-1-i*.65 end
            if N.walk(g,a,u,v,dt,d>5 and 3.22 or 2.15,false) then a.node=a.node+1 end
        elseif danger then N.pose(a,"crouch")
        else N.pose(a,"idle") end
    end
    Body.update(g,dt)
end

return Cast

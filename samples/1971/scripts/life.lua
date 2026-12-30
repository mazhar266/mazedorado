-- What moves without being asked: a flock of egrets that crosses the sky now and then, and the boats on the water.
-- Nothing here takes numbers from math.random, so that recorded games stay as they are.
local N=require("scripts/navigation")
local Life={}

local function some(n)
    local v=math.sin(n*12.9898)*43758.5453
    return v-math.floor(v)
end

function Life.start(g)
    g.flock={time=0,wait=5,count=0,birds={}}
    for i=1,6 do
        local b={}
        for _,part in ipairs({"body","left","right"}) do b[part]=maze.find("egret_"..part..i) end
        if b.body and b.left and b.right then table.insert(g.flock.birds,b) end
    end
    -- Hens look for food around the place where they stand in the scene; the ducks of the pond swim in a loose row.
    g.hens,g.ducks={},{}
    for i,e in ipairs(maze.find_all("hen")) do
        local x,y,z=e:position()
        local legs=maze.find("hen_legs"..(e:name():match("%d+") or ""))
        table.insert(g.hens,{body=e,legs=legs,x=x,z=z,pace=4.5+3.5*some(i),seed=i*7.3})
    end
    for i=1,6 do g.ducks[i]=maze.find("duck"..i) end
    g.boats={}
    for _,e in ipairs(maze.find_all("afloat")) do
        local x,y,z=e:position()
        local _,yaw=e:rotation()
        table.insert(g.boats,{body=e,x=x,y=y,z=z,yaw=yaw})
    end
end

local function show(f,on)
    if f.shown==on then return end
    f.shown=on
    for _,b in ipairs(f.birds) do
        for _,part in ipairs({"body","left","right"}) do b[part]:set("MeshRenderer",{visible=on}) end
    end
end

local function fly(g,x,z,dt)
    local f=g.flock
    f.time=f.time+dt
    if f.wait then
        show(f,false)
        if f.time<f.wait then return end
        -- They come from one side and pass in front of the clouds, not above the camera.
        f.count,f.time,f.wait=f.count+1,0,nil
        local a=some(f.count)*math.pi*2
        local off=(some(f.count+.5)>.5 and 1 or -1)*(16+34*some(f.count+.3))
        f.dx,f.dz=math.cos(a),math.sin(a)
        f.x,f.z=x-f.dx*120-f.dz*off,z-f.dz*120+f.dx*off
        f.y=15+9*some(f.count+.7)
        show(f,true)
    end
    local s=f.time*8.2
    if s>240 then f.time,f.wait=0,9+20*some(f.count+.9) return end
    local yaw=math.deg(math.atan(-f.dx,-f.dz))
    for i,b in ipairs(f.birds) do
        local row=math.floor(i/2)
        local side=i%2==0 and 1 or -1
        local back=row*2.1+.5*math.sin(f.time*.6+i)
        local wide=side*row*1.8+.4*math.sin(f.time*.43+i*2)
        local px,pz=f.x+f.dx*(s-back)-f.dz*wide,f.z+f.dz*(s-back)+f.dx*wide
        local beat=math.sin(f.time*11.5+i*.9)
        local glide=maze.math.clamp(1.6*math.sin(f.time*.8+i*.35)+1.1,.12,1)
        local py=f.y+row*.25+.35*math.sin(f.time*.7+i)-.05*beat*glide
        b.body:set_position(px,py,pz)
        b.body:set_rotation(0,yaw,0)
        b.left:set_position(px,py+.03,pz)
        b.left:set_rotation(0,yaw,-6-34*beat*glide)
        b.right:set_position(px,py+.03,pz)
        b.right:set_rotation(0,yaw,6+34*beat*glide)
    end
end

-- Hens: a few pecks, some steps to the next place, again. All of it follows from the time alone.
local function peck(h,t,x,z)
    if (h.x-x)^2+(h.z-z)^2>1600 then return end
    local n=t/h.pace+h.seed
    local step,part=math.floor(n),n-math.floor(n)
    local function spot(k) return h.x+1.5*(some(h.seed+k*3.1)-.5),h.z+1.5*(some(h.seed+k*5.7+.4)-.5) end
    local ax,az=spot(step)
    local bx,bz=spot(step+1)
    local cx,cz=spot(step-1)
    local yaw=N.heading(ax-cx,az-cz)
    local k=maze.math.clamp((part-.68)/.32,0,1)
    local pitch,hop=0,0
    if k>0 then                                                      -- walk, the head nods
        local turn=maze.math.clamp((part-.68)/.05,0,1)
        yaw=yaw+((N.heading(bx-ax,bz-az)-yaw+180)%360-180)*turn
        pitch,hop=4*math.sin(t*16),.006*math.abs(math.sin(t*16))
    else
        local beat=(part*h.pace*1.15+some(h.seed+step))%2.1           -- two quick pecks, then it looks up
        if beat<.9 then pitch=-62*math.sin(beat/.9*math.pi*2)^2 end
    end
    local px,pz=ax+(bx-ax)*k,az+(bz-az)*k
    local y=N.ground(px,pz)
    h.body:set_position(px,y+.15+hop,pz)
    h.body:set_rotation(pitch,yaw,0)
    if h.legs then
        h.legs:set_position(px,y,pz)
        h.legs:set_rotation(0,yaw,0)
    end
end

local function swim(ducks,t,x,z)
    if #ducks==0 or (x+66)^2+(z+80)^2>4200 then return end
    for i,duck in ipairs(ducks) do
        local a=t*.055-i*.2-.12*some(i)
        local rx,rz=6.4+.7*math.sin(a*3)+.35*math.sin(i*2.1),7.2+.8*math.sin(a*2+1)+.35*math.cos(i*1.7)
        local px,pz=-69+rx*math.cos(a),-83+rz*math.sin(a)
        local yaw=N.heading(-rx*math.sin(a),rz*math.cos(a))
        duck:set_position(px,(maze.water.height(px,N.water,pz) or N.water)+.004*math.sin(t*2.2+i),pz)
        duck:set_rotation(1.5*math.sin(t*2.6+i),yaw+5*math.sin(t*.7+i*2),0)
    end
end

function Life.update(g,dt)
    local x,_,z=g.camera:position()
    if #g.flock.birds>0 then fly(g,x,z,dt) end
    local t=g.clock or 0
    for _,h in ipairs(g.hens) do peck(h,t,x,z) end
    swim(g.ducks,t,x,z)
    for i,b in ipairs(g.boats) do
        if (b.x-x)^2+(b.z-z)^2<8100 then
            local h=maze.water.height(b.x,b.y,b.z)
            if h then
                b.body:set_position(b.x,h-.03,b.z)
                b.body:set_rotation(.7*math.sin(t*1.1+i),b.yaw+1.2*math.sin(t*.21+i*2),1.3*math.sin(t*.9+i*1.7))
            end
        end
    end
end

return Life

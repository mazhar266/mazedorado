-- What moves without being asked: a flock of egrets that crosses the sky now and then, and the boats on the water.
-- Nothing here takes numbers from math.random, so that recorded games stay as they are.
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

function Life.update(g,dt)
    local x,_,z=g.camera:position()
    if #g.flock.birds>0 then fly(g,x,z,dt) end
    local t=g.clock or 0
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

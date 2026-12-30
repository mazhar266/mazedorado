-- While people talk to each other, the camera comes closer. It is only a view: time goes on, nothing waits for it, and any
-- key of the player ends it. Who holds a key while the talk begins never sees it.
local N=require("scripts/navigation")
local Weather=require("scripts/weather")
local Moment={}
local input,M=maze.input,maze.math

-- first: the key that began the talk is still new in this step, so it does not end it.
local function busy(g,first)
    if math.abs(input.axis("x"))+math.abs(input.axis("z"))>.2 or math.abs(input.axis("look_x"))+math.abs(input.axis("look_y"))>.3 then return true end
    local mx,my=input.mouse_motion()
    if math.abs(mx)+math.abs(my)>14 then return true end
    for _,action in ipairs({"interact","focus","cover","prone","reload","swap","shoulder"}) do
        if not (first and action=="interact") and input.pressed(g.bind[action]) then return true end
    end
    return input.down("aim") or input.down("fire") or input.pressed("jump")
end

function Moment.start(g)
    if g.threats==0 and not g.wet and not g.prone and #g.queue>0 then g.moment={time=0,quiet=0} end
end

local function stop(g)
    local x,y,z=g.camera:position()
    local p,q=g.camera:rotation()
    g.back={x=x,y=y,z=z,pitch=p,yaw=q,left=.5}
    g.moment=nil
    Weather.soft(g)
end

-- A place beside the listener's shoulder from which the face of the speaker can be seen.
local function shoulder(g,a,b,side)
    local d=math.max(N.distance(a.x,a.z,b.x,b.z),.1)
    local dx,dz=(b.x-a.x)/d,(b.z-a.z)/d
    local x,z=a.x-dx*.62-dz*.46*side,a.z-dz*.62+dx*.46*side
    local y=(a.y or g.y)+1.58
    if maze.physics.raycast(x,y,z,b.x,y-.1,b.z,{ignore=g.player}) then return end
    return x,y,z
end

function Moment.update(g,dt)
    local m=g.moment
    if not m then return end
    m.time=m.time+dt
    m.quiet=g.line and 0 or m.quiet+dt
    if busy(g,not m.line) or g.threats>0 or m.quiet>.7 or m.time>40 then stop(g) return end
    if g.line==m.line then return end
    -- A new line is a cut to the one who speaks.
    m.line,m.since=g.line,0
    if not g.line then return end
    local hero={x=g.x,y=g.y,z=g.z}
    local amina=g.teacher
    local near=N.distance(g.x,g.z,amina.x,amina.z)<5
    if near then
        g.facing=N.heading(amina.x-g.x,amina.z-g.z)
        g.yaw=g.facing
        amina.yaw=N.heading(g.x-amina.x,g.z-amina.z)
        amina.body:set_rotation(0,amina.yaw,0)
    end
    local speaks=g.line:sub(1,1)=="a" and amina or hero
    local listens=speaks==amina and hero or amina
    m.x=nil
    if near then
        for _,side in ipairs({speaks==amina and 1 or -1,speaks==amina and -1 or 1}) do
            m.x,m.y,m.z=shoulder(g,listens,speaks,side)
            if m.x then break end
        end
    elseif speaks==hero then                                         -- alone: from the front, a little to the side
        for _,turn in ipairs({28,-28,55,-55}) do
            local dx,dz=M.ground_move(0,1,g.facing+turn)
            local x,y,z=g.x+dx*1.5,g.y+1.42,g.z+dz*1.5
            if not maze.physics.raycast(g.x,y,g.z,x,y,z,{ignore=g.player}) then m.x,m.y,m.z=x,y,z break end
        end
    end
    if not m.x then stop(g) return end
    -- A house in the shade behind the speaker fills the picture; there the eye opens, as it does in a room.
    local d=math.max(N.distance(m.x,m.z,speaks.x,speaks.z),.1)
    local dx,dz=(speaks.x-m.x)/d,(speaks.z-m.z)/d
    m.shade=maze.physics.raycast(speaks.x+dx,g.y+1.9,speaks.z+dz,speaks.x+dx*13,g.y+1.9,speaks.z+dz*13,{ignore=g.player})~=nil
    g.adapted=m.shade and .55 or 0
    m.u,m.h,m.v=speaks.x,(speaks.y or g.y)+(speaks==amina and 1.4 or 1.5),speaks.z
end

function Moment.camera(g,dt)
    local m=g.moment
    if m and m.x then
        m.since=m.since+dt
        local k=.05*m.since/(1+.12*m.since)                              -- a slow step towards the face
        local x,y,z=M.lerp(m.x,m.u,k),m.y,M.lerp(m.z,m.v,k)
        g.hero:set("MeshRenderer",{visible=true})
        g.camera:set_position(x,y,z)
        g.camera:look_at(m.u,m.h,m.v)
        Weather.soft(g,x,y,z,m.u,m.h,m.v,1)
        g.camera:set("Camera3D",{fov=34,focus_distance=math.sqrt((x-m.u)^2+(y-m.h)^2+(z-m.v)^2),f_stop=1.6})
        return
    end
    local b=g.back
    if b then                                                        -- back behind the player
        b.left=b.left-dt
        if b.left<=0 then g.back=nil return end
        local k=b.left/.5
        k=k*k*(3-2*k)
        local x,y,z=g.camera:position()
        local p,q=g.camera:rotation()
        g.camera:set_position(M.lerp(x,b.x,k),M.lerp(y,b.y,k),M.lerp(z,b.z,k))
        g.camera:set_rotation(M.lerp(p,b.pitch,k),q+((b.yaw-q+180)%360-180)*k,0)
    end
end

return Moment

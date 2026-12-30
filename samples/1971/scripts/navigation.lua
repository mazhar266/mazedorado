local N = {water=-.34}
local floors={layers={"ground"}}

-- Height of the land, of a floor or of a deck. People who are moved by scripts stand on it.
function N.ground(x,z)
    local hit=maze.physics.raycast(x,2.3,z,x,-4,z,floors)
    return hit and hit.y or 0
end

function N.distance(x,z,u,v)
    return math.sqrt((x-u)^2+(z-v)^2)
end

function N.heading(dx,dz)
    return math.deg(math.atan(-dx,-dz))
end

function N.clear(g,x,z,u,v,y,h)
    return not maze.physics.raycast(x,y or 1.36,z,u,h or 1.3,v,{ignore=g.player})
end

function N.pose(a,clip,speed)
    if a.clip~=clip or a.speed~=speed then
        a.clip,a.speed=clip,speed
        a.body:play(clip,{fade=.16,speed=speed or 1,loop=clip~="down"})
    end
end

function N.place(a,x,z,yaw)
    local y=N.ground(x,z)
    if a.y and N.distance(x,z,a.x,a.z)<1 then y=maze.math.approach(a.y,y,.045) end
    a.x,a.y,a.z,a.yaw = x,y,z,yaw
    a.body:set_position(x,y,z)
    a.body:set_rotation(0,yaw,0)
end

-- Steer the last few metres around a blocked segment. Long routes follow the
-- authored lane graph, in order, even when the player cuts through the fields.
function N.walk(g,a,u,v,dt,speed,steer)
    local d = N.distance(a.x,a.z,u,v)
    if d<.16 then N.pose(a,"idle") return true end
    local x,z = (u-a.x)/d,(v-a.z)/d
    if steer then
        local reach = math.min(d,.72)
        for _,turn in ipairs({0,1,-1,1.56,-1.56}) do
            local dx,dz = math.cos(turn)*x-math.sin(turn)*z,math.sin(turn)*x+math.cos(turn)*z
            if N.clear(g,a.x,a.z,a.x+reach*dx,a.z+reach*dz,.56,.56) then
                x,z=dx,dz
                break
            end
        end
    end
    local step = math.min(d,dt*speed)
    N.place(a,a.x+x*step,a.z+z*step,maze.math.approach_angle(a.yaw,N.heading(x,z),dt*330))
    N.pose(a,speed>2.45 and "run" or "walk",speed>2.45 and 1 or .98)
end

return N

local N = require("scripts/navigation")
local Sound = require("scripts/sound")
local Cast = require("scripts/cast")
local C = {}
local input,M = maze.input,maze.math

local function target(g,focus)
    local best,measure
    for _,a in ipairs(g.guards) do
        if a.active and a.hp>0 then
            local d=N.distance(g.x,g.z,a.x,a.z)
            if d<(focus and 25 or 46) and N.clear(g,g.x,g.z,a.x,a.z,g.eye+g.y,1.21) then
                local x,y=maze.camera.to_screen(a.x,1.21,a.z)
                local delta=x and N.distance(x,y,640,360) or 9999
                -- The projected target silhouette gets larger at close range.
                if focus or delta<17+305/(d+2) then
                    local score=focus and d or delta
                    if not best or score<measure then best,measure=a,score end
                end
            end
        end
    end
    return best
end

function C.ready(g)
    g.weapon,g.ammo,g.pack=1,{6,10},{24,20}
    g.hp,g.stamina,g.safe=100,100,0
    g.shot,g.cool,g.hurt,g.confirm,g.reload,g.swing,g.step=0,0,0,0,0,0,0
    g.low,g.prone,g.exhausted,g.vault=false,false,false,0
    g.eye,g.zoom,g.side,g.shoulder,g.pitch=1.48,0,1,1,-9
    g.player:set("CharacterController3D",{height=1.78})
    g.player:set_velocity(0,0,0)
    g.hero:set("MeshRenderer",{model="models/rafiq"})
    g.hero:stop_overlay()
    g.hero:play("idle")
end

local function fight(g,dt,locked)
    local n=g.weapon
    local max=n==1 and 6 or 10
    for _,key in ipairs({"confirm","hurt","cool","shot","swing","vault"}) do
        g[key]=math.max(0,g[key]-dt)
    end
    g.safe=g.safe+dt
    if g.safe>9 and g.hp>0 then g.hp=math.min(100,g.hp+4*dt) end
    if g.reload>0 then
        g.reload=math.max(0,g.reload-dt)
        if g.reload==0 then
            local amount=math.min(max-g.ammo[n],g.pack[n])
            g.ammo[n],g.pack[n]=g.ammo[n]+amount,g.pack[n]-amount
        end
    elseif g.cool<=0 and not g.wet then
        if input.pressed(g.bind.swap) then
            g.weapon,g.cool=3-n,.56
            g.hero:set("MeshRenderer",{model=n==1 and "models/carbine" or "models/rafiq"})
            g.hero:play_overlay("switch",{restart=true})
            Sound.effect(g,"cloth",.7)
        elseif (input.pressed(g.bind.reload) or g.ammo[n]==0) and g.ammo[n]<max and g.pack[n]>0 then
            g.reload=1.7
            g.hero:play_overlay("reload",{restart=true})
            Sound.effect(g,"action",.72)
        elseif input.down("fire") and (locked or not input.down(g.bind.focus)) and g.ammo[n]>0 and not g.protected then
            local a=locked or target(g,false)
            g.cool,g.shot,g.ammo[n]=n==1 and .57 or .3,.16,g.ammo[n]-1
            g.hero:play_overlay("fire",{restart=true})
            Sound.effect(g,"report",.52)
            g:flash(g.hero)
            if a then
                Cast.hit(g,a)
                g.confirm=.22
            end
        end
    end
end

function C.move(g,dt)
    local mx,my=input.mouse_motion()
    local sens=g.opt.sensitivity*.032
    local focus=input.down(g.bind.focus)
    local locked=focus and target(g,true) or nil
    g.aim=input.down("aim") or locked~=nil
    if input.pressed(g.bind.shoulder) then g.shoulder=-g.shoulder end
    if input.pressed(g.bind.cover) then g.low,g.prone=not g.low,false end
    if input.pressed(g.bind.prone) then g.prone,g.low=not g.prone,false end
    -- Deep water carries the player. The land below decides where that is.
    g.depth=N.water-N.ground(g.x,g.z)
    g.wet=g.depth>(g.wet and .72 or .86) and g.y<N.water+.45
    local eye=g.wet and .24 or g.prone and .39 or g.low and (g.aim and 1.32 or .92) or 1.48
    g.eye=M.damp(g.eye,eye,17,dt)
    local height=g.prone and .65 or g.low and 1.16 or 1.78
    if g.height~=height then
        g.player:set("CharacterController3D",{height=height})
        g.height=height
    end
    local amount=(g.aim and .53 or 1)
    g.yaw=g.yaw-(mx*sens+input.axis("look_x")*dt*144)*amount
    g.pitch=M.clamp(g.pitch-(my*sens+input.axis("look_y")*dt*101)*amount,-60,54)
    local tx,tz=g.tx,g.tz
    if locked then tx,tz=locked.x,locked.z end
    local dist=N.distance(g.x,g.z,tx,tz)
    if focus then
        local angle=N.heading(tx-g.x,tz-g.z)
        if dist>.26 then g.yaw=M.approach_angle(g.yaw,angle,dt*325) end
        g.pitch=M.damp(g.pitch,locked and -2 or -8,12,dt)
    end
    local x,z=M.ground_move(input.axis("x"),-input.axis("z"),g.yaw)
    if focus and input.axis("z")<-.05 then
        if (locked and (g.ammo[g.weapon]+g.pack[g.weapon]>0)) or (g.last and dist<1.38) or dist<.4 then x,z=0,0
        else x,z=(tx-g.x)/dist,(tz-g.z)/dist end
    end
    local moving=math.abs(x)+math.abs(z)>.035
    local sprint=moving and input.down("run") and not (g.low or g.prone or g.aim or g.exhausted or g.wet)
    g.stamina=M.clamp(g.stamina+dt*(sprint and -19 or 8),0,100)
    if g.stamina==0 then g.exhausted=true elseif g.stamina>30 then g.exhausted=false end
    local speed=g.wet and 1.47 or g.prone and .75 or g.low and 1.17 or sprint and 4.38 or g.aim and 1.4 or 2.06
    local _,vy=g.player:velocity()
    local grounded=g.player:on_ground()
    local fx,fz=M.ground_move(0,1,g.yaw)
    local barrier=maze.physics.raycast(g.x,g.y+.6,g.z,g.x+fx*1.35,g.y+.6,g.z+fz*1.35,{ignore=g.player})
    g.near=barrier and barrier.entity:name()=="sandbags"
    g.protected=g.near and (g.low or g.prone) and not g.aim
    if grounded and input.pressed("jump") and not g.wet then
        g.low,g.prone=false,false
        vy=g.near and 7 or 5.2
        if g.near then g.vault=.65 end
        Sound.effect(g,"cloth",.56)
    end
    if g.vault>0 then speed,x,z=4.2,fx,fz end
    if g.wet then vy=(N.water+.2-g.y)*5+18*dt end
    g.player:set_velocity(x*speed,vy,z*speed)
    local yaw=moving and not g.aim and not input.down("fire") and N.heading(x,z) or g.yaw
    g.facing=M.approach_angle(g.facing,yaw,dt*460)
    local clip="idle"
    if g.wet then clip="swim"
    elseif g.vault>0 then clip="vault"
    elseif not grounded then clip="jump"
    elseif g.prone then clip=moving and "crawl" or "prone"
    elseif g.low and not g.aim then clip=moving and "sneak" or g.protected and "cover" or "crouch"
    elseif sprint then clip="sprint"
    elseif moving then clip=g.aim and "walk" or "run"
    elseif g.aim then clip="aim" end
    g.hero:play(clip,{fade=.14,speed=clip=="run" and .85 or 1})
    if moving and grounded then
        g.step=g.step+dt*speed
        if g.step>.92 then
            g.step=0
            local wood=(g.z>49 and math.abs(g.x)<2) or g.inside
            local path=math.min(math.abs(g.z-10),math.abs(g.x),math.abs(g.x-94),
                math.abs(g.x+90),math.abs(g.x+45),math.abs(g.z+55))<3
            Sound.effect(g,(g.wet or g.depth>.02) and "splash" or wood and "wood" or path and "mud" or "step",.37)
            if sprint then Sound.effect(g,"cloth",.21) end
        end
    end
    fight(g,dt,locked)
    g.lock=locked
end

function C.camera(g,dt)
    local x,y,z=g.player:position()
    local damp=M.damp
    g.zoom=damp(g.zoom,g.aim and 1 or 0,13,dt)
    g.side=damp(g.side,g.shoulder,12,dt)
    g.hero:set_position(x,y-(g.wet and .44 or 0),z)
    g.hero:set_rotation(0,g.facing,0)
    local yaw,pitch=g.yaw,g.pitch+g.shot*g.opt.shake*.62
    local dist=3.12-1.42*g.zoom
    local rx,rz=M.ground_move(1,0,yaw)
    local offset=g.side*(.62-.13*g.zoom)
    local pivot=y+g.eye+.16
    local cx,cy,cz=M.orbit(x+rx*offset,pivot,z+rz*offset,yaw,pitch,dist)
    local hit=maze.physics.sphere_cast(x,pivot,z,cx,cy,cz,.146,{ignore=g.player})
    local ratio=hit and M.clamp((hit.distance-.045)/dist,0,1) or 1
    cx,cy,cz=M.lerp(x,cx,ratio),M.lerp(pivot,cy,ratio),M.lerp(z,cz,ratio)
    g.hero:set("MeshRenderer",{visible=ratio*dist>.71})
    g.camera:set_position(cx,cy,cz)
    g.camera:set_rotation(pitch,yaw,0)
    g.camera:set("Camera3D",{fov=56-g.zoom*16})
    if g.lock then g.camera:look_at(g.lock.x,1.21,g.lock.z) end
end

return C

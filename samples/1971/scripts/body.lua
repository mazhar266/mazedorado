-- How people move and look: the rules only say what somebody does, this file finds the motion for it.
local B = {}
local M = maze.math

-- Clips that show the steps themselves: the engine picks and mixes them from the real speed of the feet.
local steps = {idle="stand",walk="stand",run="stand",sprint="stand",aim="aim",cover="cover",prone="prone",crawl="prone",sneak="low"}
-- Frightened people do not all do the same. In the boat they sit.
local fear = {"crouch","crouch2","crouch3"}
local seats = {"sit_ground","crouch3","sit_ground"}

-- The face that goes with a line; who listens shows half of it.
local feel = {
    rafiq2={"smile",.4},rafiq3={"worry",.35},rafiq4={"smile",.3},rafiq5={"smile",.4},rafiq6={"smile",.5},
    amina1={"smile",.2},amina2={"worry",.5},amina3={"worry",.35},amina4={"worry",.5},amina5={"smile",.4},amina6={"smile",.5}
}

-- Own chance, so that the numbers of the game stay the same with and without it.
local seed = 1971
local function chance(a,b)
    seed = (seed*1103515245+12345)%2147483648
    return a+(b-a)*(seed/2147483648)
end

local function stance(body,name)
    if body:stance()~=name then body:set_stance(name,.28) end
end

local function free(a)
    if a.shown then a.body:stop_animation(.3) end
    a.shown = nil
end

local function show(a,clip,options)
    options = options or {}
    options.fade = options.fade or .3
    a.body:play(clip,options)
    a.shown = clip
end

local function mood(a,shape,weight,seconds)
    if a.mood==shape and a.much==weight then return end
    if a.mood and a.mood~=shape then a.body:set_expression(a.mood,0,.5) end
    a.mood,a.much = shape,weight
    if shape then a.body:set_expression(shape,weight,seconds or .5) end
end

function B.start(g)
    g.gun = maze.find("hero_rifle")
    g.speaker,g.spoken = nil,nil
    local all = {{body=g.hero,hero=true},g.ally,g.teacher}
    g.hero_body = all[1]
    for _,a in ipairs(g.people) do table.insert(all,a) end
    for _,a in ipairs(g.guards) do table.insert(all,a) end
    for i,a in ipairs(all) do
        a.number,a.eyes,a.calm = i,chance(0,.5),chance(4,9)
    end
    g.everybody = all
    for i,a in ipairs(g.guards) do a.gun = maze.find("guard"..i.."_rifle") end
    g.book,g.gift = maze.find("teacher_holds"),maze.find("hero_holds")
    g.giving,g.had,g.filmed = nil,nil,nil
    g.child = maze.find("child")
end

-- A person of the game does `clip`; `speed` belongs to steps that the engine measures itself.
function B.pose(a,clip)
    if a.clip==clip and clip~="aim" then return end
    local before = a.clip
    a.clip = clip
    local way = steps[clip]
    local armed = a.hp or a.cool
    if clip=="crouch" then
        if armed then stance(a.body,"low") free(a)
        else show(a,fear[(a.number or 1)%#fear+1],{fade=.35}) end
        return
    elseif clip=="boat" then show(a,seats[(a.number or 1)%#seats+1],{fade=.1}) return
    elseif not way or (not armed and way~="stand") then show(a,clip,{loop=clip~="down"}) return end
    free(a)
    if armed then stance(a.body,way) end
    if before=="aim" and clip~="aim" and armed then a.body:stop_aiming(.3) end
    if a.calm then a.calm = chance(5,11) end
end

function B.visible(a,shown)
    a.body:set("MeshRenderer",{visible=shown})
    if a.gun then a.gun:set("MeshRenderer",{visible=shown}) end
end

-- Points the rifle of a guard or of the companion at a place.
function B.point(a,x,y,z) a.body:aim_at(x,y,z,{weight=1,seconds=.12}) end

-- A movement of the upper body, once. B.update gives the arms back when it is over.
local function once(a,clip,fade)
    a.body:play_overlay(clip,{restart=true,fade=fade})
    a.over,a.over_time = clip,0
end

local function finish(a,dt)
    local clip = a.body:get("Animator","overlay")
    if clip=="" then a.over=nil return end
    if a.over~=clip then a.over,a.over_time = clip,0 end                  -- begun by somebody else, as by a film
    a.over_time = a.over_time+dt
    if a.over_time>=(a.body:animation_length(clip) or 0)-.12 then
        a.body:stop_overlay()
        a.over = nil
    end
end

function B.fire(a) once(a,"fire",.06) end

function B.hit(a)
    once(a,"hit",.06)
    a.body:set_expression("fear",.8,.05)
    a.startled = 1.1
end

-- The rules may send somebody forward and back in turn, when two ways round a thing are equally short. Nobody trembles:
-- the body stands between the last two places, and the legs follow the mean speed.
local function steady(g,a,dt)
    local x,z,yaw = a.x,a.z,a.yaw
    if not x then return end
    local u,v = (x-(a.last_x or x))/dt,(z-(a.last_z or z))/dt
    if u*u+v*v>64 then u,v = 0,0 end                                      -- was put somewhere else
    local share = math.min(1,dt*9)
    local vx,vz = (a.vx or 0)+(u-(a.vx or 0))*share,(a.vz or 0)+(v-(a.vz or 0))*share
    if vx*vx+vz*vz<.0004 then vx,vz = 0,0 end
    if vx~=0 or vz~=0 or a.vx~=0 or a.vz~=0 then a.body:set_movement(vx,vz) end
    a.vx,a.vz = vx,vz
    local turn = ((a.last_yaw or yaw)-yaw+180)%360-180
    if u~=0 or v~=0 or turn~=0 or a.between then
        a.between = u~=0 or v~=0 or turn~=0
        a.body:set_position(x-u*dt*.5,a.y,z-v*dt*.5)
        a.body:set_rotation(0,yaw+turn*.5,0)
    end
    a.last_x,a.last_z,a.last_yaw = x,z,yaw
end

-- The hero. `clip` is what the rules call it.
function B.hero(g,clip,dt,grounded,vx,vz)
    local a = g.hero_body
    a.clip = clip
    g.hero:set("FootIK",{on_ground=grounded and not g.wet})
    local armed = g.aim or g.shot>0 or maze.input.down("fire")
    if clip=="jump" then
        if a.shown~="fall" and a.shown~="jump" then show(a,"jump",{loop=false,fade=.12}) a.air=0 end
        a.air = (a.air or 0)+dt
        if a.air>.62 and a.shown=="jump" then show(a,"fall",{fade=.25}) end
    elseif clip=="vault" then
        if a.shown~="vault" then show(a,"vault",{loop=false,fade=.1}) end
    elseif clip=="swim" then
        if a.shown~="swim" then show(a,"swim",{fade=.4}) end
    else
        if not a.shown and g.hero:get("Animator","animation")~="" then a.shown="film" end
        if a.shown=="jump" or a.shown=="fall" then
            -- Bends the knees when he comes down, only if he does not run on.
            if (a.air or 0)>.45 and vx*vx+vz*vz<1 then g.hero:play("land",{loop=false,hold=false,fade=.08}) a.shown=nil a.land=.5
            else free(a) end
            a.air=0
        elseif not a.land then free(a) end
        if a.land then a.land=a.land-dt if a.land<=0 or vx*vx+vz*vz>1 then a.land=nil a.shown="land" free(a) end end
        local low = g.low and (armed and "low_aim" or clip=="cover" and "cover" or "low")
        stance(g.hero,g.prone and "prone" or low or armed and "aim" or "stand")
        g.hero:set_movement(vx,vz)
    end
    if armed and not g.wet and g.vault<=0 and g.reload<=0 then
        local yaw = (g.yaw-g.facing+180)%360-180
        if g.lock then g.hero:aim_at(g.lock.x,(g.lock.y or 0)+1.25,g.lock.z,{seconds=.09})
        else g.hero:aim(M.clamp(yaw,-75,75),g.pitch+3,{seconds=.06}) end
        a.pointing = true
    elseif a.pointing then
        g.hero:stop_aiming(.25)
        a.pointing = nil
    end
    -- The other rifle appears while both hands are low.
    if g.swap then
        g.swap = g.swap-dt
        if g.swap<=0 then
            g.gun:set("MeshRenderer",{model=g.weapon==2 and "models/people_carbine" or "models/people_rifle"})
            g.swap = nil
        end
    end
end

function B.switch(g)
    once(g.hero_body,"switch",.1)
    g.swap = .24
end

function B.reload(g)
    once(g.hero_body,"reload",.12)
    g.gun:play("reload",{loop=false,restart=true})
end

function B.ready(g)
    g.swap = nil
    g.gun:set("MeshRenderer",{model="models/people_rifle"})
    g.hero:stop_overlay()
    g.hero_body.shown = "ready"
    free(g.hero_body)
    stance(g.hero,"stand")
end

local function near(a,x,z) return (a.x-x)^2+(a.z-z)^2 end
local function has_register(g) return (g.index or 1)>=4 and (not g.film or g.film=="departure") end

-- Eyes and heads, a few times per second for each person; mouths follow the voices.
function B.update(g,dt)
    if g.line~=g.spoken then
        g.spoken = g.line
        if g.speaker then
            if g.speaker.shown=="talk" then free(g.speaker) end
            g.speaker = nil
        end
        if g.line and g.voice then
            g.speaker = g.line:sub(1,5)=="amina" and g.teacher or g.hero_body
            g.speaker.body:speak(g.voice)
            local face = feel[g.line]
            if face then
                local other = g.speaker==g.teacher and g.hero_body or g.teacher
                mood(g.speaker,face[1],face[2],.4)
                if near(g.teacher,g.x,g.z)<49 then mood(other,face[1],face[2]*.5,.8) end
            end
            if g.speaker==g.teacher and g.teacher.clip=="idle" and not g.teacher.shown and not has_register(g) then show(g.teacher,"talk",{fade=.5}) end
        elseif not g.line then mood(g.hero_body) end
    end
    if g.speaker==g.teacher and g.teacher.shown=="talk" and g.teacher.clip~="idle" then g.teacher.shown="talk" free(g.teacher) end
    -- Rafiq brings the register, their hands meet, and from then on Amina reads the names out of it.
    local teacher = g.teacher
    if g.index==4 and g.had==3 and not g.film and near(teacher,g.x,g.z)<9 then
        g.giving = 0
        once(teacher,"receive",.15)
    end
    g.had = g.index
    if g.giving then
        g.giving = g.giving+dt
        if g.giving>=.56 then g.giving = nil end
    end
    g.gift:set("MeshRenderer",{visible=g.giving~=nil and g.giving>.14})
    if teacher.clip=="idle" and not teacher.shown and has_register(g) and not g.giving then show(teacher,"read",{fade=.45}) end
    g.book:set("MeshRenderer",{visible=teacher.shown=="read" and not g.giving and teacher.body:get("MeshRenderer","visible")})
    -- The boat carries them: their legs stand still, although the way they make is long. Nobody aims at the farewell.
    local leaving = g.film=="departure"
    if leaving~=(g.leaving or false) then
        g.leaving = leaving
        for _,a in ipairs(g.everybody) do
            if not a.hero and leaving then a.body:set_movement(0,0) a.vx,a.vz = 0,0 end
        end
    end
    -- The long lenses of the films show people large from afar: the simpler models come much later there.
    local film = g.film~=nil
    if film~=(g.filmed or false) then
        g.filmed = film
        local far = film and {26,48,0} or {8,22,0}
        for _,a in ipairs(g.everybody) do a.body:set("MeshRenderer",{lod_distances=far}) end
        if g.child then g.child:set("MeshRenderer",{lod_distances=far}) end
    end
    -- A film moves the hero itself. If it plays no clip, his legs take the speed of his way.
    if g.film then
        local x,_,z = g.hero:position()
        local vx,vz = (x-(g.film_x or x))/dt,(z-(g.film_z or z))/dt
        if vx*vx+vz*vz>25 then vx,vz = 0,0 end                                 -- another picture
        g.hero:set_movement(vx,vz)
        g.film_x,g.film_z = x,z
    else g.film_x,g.film_z = nil,nil end
    if leaving and g.ally.clip~="idle" then
        B.pose(g.ally,"idle")
        g.ally.body:stop_aiming(.2)
    end
    local danger
    for _,a in ipairs(g.guards) do if a.active and a.seen then danger=a end end
    for _,a in ipairs(g.everybody) do
        finish(a,dt)
        if not a.hero and not g.film then steady(g,a,dt) end
        if a.startled then
            a.startled = a.startled-dt
            if a.startled<=0 then a.startled,a.much=nil,nil a.body:set_expression("fear",0,.4) end
        end
        a.eyes = a.eyes-dt
        if a.eyes<=0 then
            a.eyes = chance(.35,.8)
            local target
            if leaving then
                -- The village stays behind. She calls the names out of the register and looks at one after the other.
                if a==g.ally and g.elapsed>8 then a.body:watch(-1,1.3,46,{seconds=.6,weight=.8}) a.looks="bank"
                elseif a==teacher and g.elapsed>8 then target = g.people[1+math.floor(g.elapsed/1.7)%#g.people]
                else target = a==teacher and g.hero_body or teacher end
            elseif a.hero then
                if g.line and near(g.teacher,g.x,g.z)<49 then target=g.teacher end
                if not target and not g.film then
                    local fx,fz = M.ground_move(0,1,g.yaw)
                    a.body:watch(g.x+fx*6,g.y+1.5+6*math.tan(math.rad(M.clamp(g.pitch+6,-35,35))),g.z+fz*6,{seconds=.3,weight=.8})
                end
            elseif a.hp then target = a.seen and g.hero_body
            elseif danger then target = danger
            elseif a.x and near(a,g.x,g.z)<30 then target = (g.speaker==g.teacher and a~=g.teacher) and g.teacher or g.hero_body
            elseif a==g.ally then target = g.straggler end
            if target and target~=a then
                if a.looks~=target then a.body:watch(target.body,{node="head",y=.06,seconds=a.hero and .3 or chance(.25,.5),weight=.9}) end
                a.looks = target
            elseif not a.hero and a.looks and not leaving then a.body:stop_watching(.6) a.looks=nil
            elseif a.hero then a.looks=nil end
            if not a.hero and not a.hp and not (a==teacher and g.line) then
                if leaving then mood(a,"smile",.35,1.5) else mood(a,danger and "fear" or "worry",danger and .8 or .25) end
            end
        end
        -- Somebody who stands for a while shifts the weight, looks around or folds the arms.
        if a.clip=="idle" and not a.shown and not a.hero and a.calm then
            a.calm = a.calm-dt
            if a.calm<0 then
                a.calm = chance(7,15)
                if not danger then a.body:play((a.hp or a==g.ally or chance(0,1)<.6) and "idle2" or "idle3",{loop=false,hold=false,fade=.6}) end
            end
        end
    end
    g.gun:set("MeshRenderer",{visible=g.hero:get("MeshRenderer","visible")})
    -- The child stays at the mother's side.
    if g.child then
        local mother = g.people[5]
        local mx,my,mz = mother.body:position()
        local _,yaw = mother.body:rotation()
        local rx,rz = M.ground_move(1,0,yaw)
        local x,_,z = g.child:position()
        local u,v = mx+rx*.52,mz+rz*.52
        local far = math.sqrt((u-x)^2+(v-z)^2)
        local step = far>4 and far or math.min(far,dt*math.max(far*3,.4))
        if far>.02 then x,z = x+(u-x)/far*step,z+(v-z)/far*step end
        g.child:set_position(x,my,z)
        g.child:set_rotation(0,yaw,0)
        local clip = (mother.shown and (mother.clip=="boat" or mother.clip=="crouch")) and mother.shown or nil
        if g.child_clip~=clip then
            g.child_clip = clip
            if clip then g.child:play(clip=="sit_ground" and clip or "crouch",{fade=.3}) else g.child:stop_animation(.3) end
        end
    end
end

return B

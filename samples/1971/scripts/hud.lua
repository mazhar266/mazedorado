local story=require("scripts/story")
local P=require("scripts/profile")
local M=maze.math
local H={}

-- Things come when they are needed and leave again.
local function show(g,name,wanted,dt,fast)
    g.seen=g.seen or {}
    g.seen[name]=M.approach(g.seen[name] or 0,wanted and 1 or 0,dt*(fast or 2.2))
    return g.seen[name]
end

local function subtitle(g,d,lang)
    if not g.line or g.opt.size==0 then return end
    local speaker=g.line:sub(1,1)=="a" and (lang==1 and "আমিনা" or "Amina") or (lang==1 and "রফিক" or "Rafiq")
    local size=17+g.opt.size*3.5
    d.fade=1
    local words=story.dialogue[g.line][lang]
    local _,breaks=words:gsub("\n","")
    -- In a film the words stand inside the picture, above the black bar.
    local below=g.film and math.max(34,(d.h-d.w/2.2)/2)*(g.bars or 1)+12 or 50
    local y=720-below-(breaks+1)*size*.72
    d:pin(.5,1)
    d:shade(640,y-size*.5,1120,150+size*1.6,.78)
    d:label(640,y-(breaks+1)*size*.72-size*.6,speaker,15+g.opt.size,d.gold,"center","bold")
    d:label(640,y,words,size,d.ivory,"center")
end

local function film(g,d,t)
    -- The bars reach to the edges of every window.
    local bar=math.max(34,(d.h-d.w/2.2)/2)*(g.bars or 1)
    d:pin(0,0)
    d:box(d.w/2,bar/2-1,d.w+4,bar+2,{3,5,5},1)
    d:box(d.w/2,d.h-bar/2+1,d.w+4,bar+2,{3,5,5},1)
    if g.film=="arrival" then
        d.fade=M.clamp(math.min((g.elapsed-1.7)*2,(5.5-g.elapsed)*2),0,1)  -- gone before the cut
        if d.fade>0 then
            local x,y=d.w*.27,bar+(d.h-2*bar)*.3
            d:shade(x,y+36,820,380,.3)
            d:label(x,y,t("শালুকদিয়া","Shalukdia"),46,d.ivory,"center",g.opt.lang==1 and "heavy" or "serif")
            d:picture(x,y+46,340,42,"ui_ornament",d.gold,5)
            d:label(x,y+82,t("আগস্ট ১৯৭১","August 1971"),23,d.ivory,"center","bold")
        end
        d.fade=1
    end
    if g.elapsed and g.elapsed>2 then
        d:pin(1,1)
        d.fade=.75
        local skip=t("এড়িয়ে যান","Skip")
        local x=1254-d.width(skip,15)
        d:label(x,694,skip,15,d.faint)
        d:key(x-62,694,"Enter","skip",5,26)
        d.fade=1
    end
    d:cover({0,0,0,math.floor(255*(g.fade or 0))},9)
end

local function map(g,d,lang,t)
    local ink={56,46,34}
    local x0,y0=140,40
    local s,mx,mz=2.2,x0+661,y0+411.6
    d.fade=1
    d:cover({5,9,9,176},6)
    d:pin(.5,.5)
    d:picture(640,360,1000,640,"chart",nil,7)
    d:label(x0+176,y0+78,t("শালুকদিয়া","Shalukdia"),31,ink,"center",lang==1 and "heavy" or "serif",8)
    d:picture(x0+176,y0+112,250,32,"ui_ornament",{126,64,42},8)
    d:label(x0+50,y0+152,t("এখন","Now"),16,{140,66,42},nil,"bold",8)
    d:label(x0+50,y0+180,g.beat.title[lang],19,ink,nil,"bold",8,1,280)
    -- Amina's list: who has answered.
    d:label(x0+50,y0+246,t("আমিনার তালিকা","Amina’s list"),16,{140,66,42},nil,"bold",8)
    local names={t("পুবের খেতের পরিবার","The family in the fields"),t("সেবাকেন্দ্রের কর্মীরা","The people of the clinic"),t("স্টেশনের পরিবার","The family by the station")}
    for i,name in ipairs(names) do
        local done=g.index>(({5,7,10})[i])
        d:label(x0+82,y0+252+i*31,name,18,ink,nil,nil,8,done and 1 or .75)
        d:box(x0+60,y0+252+i*31,13,13,{56,46,34,done and 220 or 90},8,45)
        if done then d:box(x0+60,y0+252+i*31,6,6,{238,222,186},9,45) end
    end
    d:label(x0+50,y0+412,g.letter and t("চিঠি পেয়েছেন","Letter recovered") or
        t("ঐচ্ছিক  /  স্কুলের পশ্চিমে চিঠি খুঁজুন","Optional   /   Find a letter west of the school"),17,ink,nil,"bold",8,.9,280)
    for _,k in ipairs({{0,540,"Shift",t("দৌড়","Run")},{130,540,"Space",t("লাফ","Jump")},{0,566,"Esc",t("বিরতি ও নিয়ন্ত্রণ","Pause and controls")}}) do
        d:label(x0+50+k[1],y0+k[2],k[3],15,ink,nil,"bold",8,.8)
        d:label(x0+100+k[1],y0+k[2],k[4],15,ink,nil,nil,8,.8)
    end
    local function place(u,v,name,align,dx,dy)
        d:label(mx+u*s+(dx or 0),mz+v*s+(dy or 0),name,16,ink,align or "center","bold",8)
    end
    place(0,2,t("স্কুল","School"),"center",0,-28)
    place(58,-22,t("ধানখেত","Fields"))
    place(-90,-64,t("সেবাকেন্দ্র","Clinic"),"right",12,-25)
    place(-90,-150,t("হাট","Market"),"center",0,-25)
    place(84,-151,t("রেলস্টেশন","Station"),"center",0,-25)
    place(0,-140,t("সেতু","Bridge"),"left",20,-13)
    place(-69,-83,t("পুকুর","Pond"),"center",4,-10)
    place(24,60,t("ঘাট","Landing"),"center",0,-2)
    d:label(x0+956,y0+28,t("উ","N"),15,ink,"center","bold",8)
    -- The way, as a row of strokes in red pencil
    local dx,dz=(g.tx-g.x)*s,(g.tz-g.z)*s
    local length=math.max(1,math.sqrt(dx*dx+dz*dz))
    local turn=math.deg(math.atan(dz,dx))
    for i=1,math.floor(length/11) do
        local k=i*11/length
        if k<.97 then d:box(mx+g.x*s+dx*k,mz+g.z*s+dz*k,6,2.2,{166,48,30,215},8,turn) end
    end
    d:picture(mx+g.tx*s,mz+g.tz*s,38,38,"ui_way",{176,52,32},9)
    d:box(mx+g.x*s,mz+g.z*s,12,12,{40,32,26},9,45)
    d:box(mx+g.x*s,mz+g.z*s,7,7,{232,206,150},10,45)
end

function H.frame(g,d)
    local lang=g.opt.lang
    local dt=maze.time.step()
    local function t(a,b) return lang==1 and a or b end
    local function key(action) return P.labels[g.bind[action]] end
    if g.film then
        film(g,d,t)
        subtitle(g,d,lang)
        return
    end
    if g.told~=g.index then g.told,g.fresh=g.index,0 end
    g.fresh=(g.fresh or 0)+dt
    local open=maze.input.down("map")
    local close=g.moment~=nil                                      -- a closer camera for a moment: only words
    -- What to do, large at first and then quiet
    d:pin(0,0)
    d.fade=show(g,"task",not close and not open,dt)
    if d.fade>0 then
        local loud=M.clamp(1-(g.fresh-8)/2,0,1)
        d:shade(230,76,520,140,.34+.2*loud,true)
        d:box(43,74,2,46,d.gold,3)
        d:label(58,57,d.number(string.format("%02d",g.index),lang).." / "..d.number(11,lang).."      "..t("শেষ নৌকা","THE LAST FERRY"),14,d.gold,nil,"bold",5)
        d:label(58,85,g.beat.title[lang],20+2*loud,{255,253,246},nil,"bold",5)
    end
    d.fade=show(g,"saved",g.saved>0,dt)
    if d.fade>0 then
        d:pin(1,0)
        d:shade(1132,64,330,150,.42)
        d:picture(1132,48,170,21,"ui_ornament",d.gold,4)
        d:label(1132,74,t("সংরক্ষিত","Checkpoint saved"),16,d.ivory,"center","bold")
    end
    -- The way
    d:pin(0,0)
    d.fade=show(g,"way",not close and not open and not g.aim and g.distance>2.2,dt,4)
    if d.fade>0 then
        local x,y=maze.camera.to_screen(g.tx,(g.ty or 0)+1.92,g.tz)
        if x and x>70 and x<d.w-70 and y>120 and y<d.h-150 then
            local k=M.clamp(1.15-g.distance*.004,.8,1.1)
            d:shade(x,y+14,190,120,.3)
            d:picture(x,y+1,48*k,48*k,"ui_way",d.dark,2,0,.85)
            d:picture(x,y,38*k,38*k,"ui_way",{255,208,112},3)
            d:label(x,y+27,d.number(math.floor(g.distance+.5),lang)..t(" মি"," m"),16,{255,253,246},"center","bold",5)
        else
            local rx,rz=M.ground_move(1,0,g.yaw)
            local right=((g.tx-g.x)*rx+(g.tz-g.z)*rz)>0
            x=right and d.w-52 or 52
            d:shade(x,d.h*.46+14,190,120,.3)
            d:picture(x,d.h*.46+1,37,42,"ui_arrow",d.dark,2,right and 0 or 180,.85)
            d:picture(x,d.h*.46,28,32,"ui_arrow",{255,208,112},3,right and 0 or 180)
            d:label(x,d.h*.46+30,d.number(math.floor(g.distance+.5),lang)..t(" মি"," m"),16,{255,253,246},"center","bold",5)
        end
    end
    -- What can be done here
    local items
    if g.nearLetter then items={{key("interact"),t("চিঠি পড়ুন","Read the letter"),"interact"}}
    elseif g.straggler then items={{nil,t("সঙ্গীদের কাছে ফিরে যান","Return to the group")}}
    elseif g.reached then
        if g.threats>0 then items={{nil,t("টহল দল সরান","Drive the patrol back"),nil,d.gold}}
        elseif g.waiting then items={{nil,t("সবার জন্য অপেক্ষা করুন","Wait for the group")}}
        else items={{key("interact"),g.beat.action[lang],"interact"}} end
    elseif g.near then items={{key("cover"),t("আড়াল","Cover"),"cover"},{"Space",t("টপকান","Vault"),"jump"}}
    elseif g.index==1 and g.fresh<16 then items={{"WASD",t("হাঁটুন","Move")},{key("focus"),t("পথ দেখুন","Focus")},{"Tab",t("মানচিত্র","Map")}}
    elseif g.threats>0 and g.fresh>3 and g.fresh<18 then
        items={{key("focus"),t("লক্ষ্য স্থির করুন","Focus")},{"RMB",t("তাক","Aim")},{"LMB",t("গুলি","Fire")}} end
    if items and not close and not open then
        d.fade=1
        d:pin(.5,1)
        d:prompt(640,g.line and g.opt.size>0 and 520 or 604,items)
    end
    -- Strength and breath, only while they matter
    d.fade=show(g,"body",not close and (g.hp<99.5 or g.stamina<99 or g.threats>0),dt)
    if d.fade>0 and not open then
        d:pin(0,1)
        d:shade(128,668,330,64,.4)
        d:box(140,664,190,3,{255,255,255,60},2)
        d:box(45+.95*g.hp,664,1.9*g.hp,3,g.hp<35 and d.red or d.ivory,3)
        d:box(140,673,190,2,{255,255,255,40},2)
        d:box(45+.95*g.stamina,673,1.9*g.stamina,2,g.exhausted and d.red or d.gold,3)
    end
    d.fade=show(g,"weapon",g.threats>0 or g.aim or g.reload>0 or g.shot>0,dt)
    if d.fade>0 and not open then
        d:pin(1,1)
        d:shade(1160,656,300,92,.42)
        local weapon=g.weapon==1 and t("রাইফেল","Rifle") or t("কারবাইন","Carbine")
        d:label(1236,640,g.reload>0 and t("ভর্তি হচ্ছে","Reloading") or weapon,14,d.gold,"right","bold")
        d:label(1236,666,d.number(string.format("%02d",g.ammo[g.weapon]),lang).."  ·  "..d.number(string.format("%02d",g.pack[g.weapon]),lang),22,d.ivory,"right","bold")
    end
    if g.aim or g.shot>0 then
        d.fade=1
        d:pin(.5,.5)
        d:picture(640,360,30,30,"ui_sight",g.confirm>0 and d.red or d.ivory,4,0,.85)
    end
    if g.hurt>0 or g.hp<35 then
        d.fade=1
        d:cover({150,26,16,math.floor(255*math.max(g.hurt*1.5,(35-g.hp)/60))},3,"ui_edge")
    end
    d.fade=1
    if open then map(g,d,lang,t) end
    if g.fade and g.fade>0 then d:cover({0,0,0,math.floor(255*g.fade)},9) end
    if not open then subtitle(g,d,lang) end
    if g.debug then
        d:pin(0,0)
        d:label(d.w/2,26,string.format("%.1f / %.1f / %.1f    %.1f fps",g.x,g.y,g.z,maze.time.fps()),15,d.gold,"center")
        for _,a in ipairs(g.guards) do
            if a.active then
                local u,v=maze.camera.to_screen(a.x,2,a.z)
                if u then d:label(u,v,a.state,15,d.red,"center","bold") end
            end
        end
        for i,node in ipairs(g.beat.path) do
            local u,v=maze.camera.to_screen(node[1],1,node[2])
            if u then d:label(u,v,"#"..i,16,d.gold) end
        end
    end
end

return H

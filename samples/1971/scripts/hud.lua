local story=require("scripts/story")
local P=require("scripts/profile")
local H={}

function H.frame(g,d)
    local lang=g.opt.lang
    local function t(a,b) return lang==1 and a or b end
    local function key(action) return P.labels[g.bind[action]] end
    if g.film then
        d:box(640,36,1280,72,{4,8,7},1)
        d:box(640,684,1280,72,{4,8,7},1)
        if g.film=="arrival" and g.elapsed<6 then
            d:label(76,123,t("শালুকদিয়া  /  আগস্ট ১৯৭১","Shalukdia   /   August 1971"),26,d.ivory,nil,"bold")
        end
        d:label(1210,680,t("Enter   এড়িয়ে যান","Enter   Skip"),17,d.faint,"right")
        d:box(640,360,1280,720,{0,0,0,math.floor(255*(g.fade or 0))},9)
    else
        local x,y=maze.camera.to_screen(g.tx,1.92,g.tz)
        if not x or x<66 or x>1214 or y<114 or y>567 then
            local rx,rz=maze.math.ground_move(1,0,g.yaw)
            x=((g.tx-g.x)*rx+(g.tz-g.z)*rz)>0 and 1214 or 66
            y=328
            d:label(x,295,x<640 and "‹" or "›",32,d.gold,"center")
        end
        if g.distance>2.2 and not g.aim then
            d:box(x,y,16,16,d.shadow,2,45)
            d:box(x,y,9,9,d.gold,3,45)
            d:box(x,y+24,63,22,d.shadow)
            d:label(x,y+24,math.floor(g.distance+.5).." m",15,d.ivory,"center","bold")
        end
        d:box(224,68,368,70,d.shadow)
        d:box(42,68,4,70,d.gold,3)
        d:label(60,52,string.format("%02d   /   11      ",g.index)..t("শেষ নৌকা","THE LAST FERRY"),15,d.gold,nil,"bold")
        d:label(60,81,g.beat.title[lang],21,d.ivory,nil,"bold")
        if g.saved>0 then d:label(1220,49,t("সংরক্ষিত","Checkpoint saved"),17,d.ivory,"right") end
        local prompt
        if g.nearLetter then prompt=key("interact").."    "..t("চিঠি পড়ুন","Read the letter")
        elseif g.straggler then prompt=t("সঙ্গীদের কাছে ফিরে যান","Return to the group")
        elseif g.reached then
            if g.threats>0 then prompt=t("টহল দল সরান","Drive the patrol back")
            elseif g.waiting then prompt=t("সবার জন্য অপেক্ষা করুন","Wait for the group")
            else prompt=key("interact").."    "..g.beat.action[lang] end
        elseif g.near then prompt=key("cover").."   "..t("আড়াল","Cover").."    Space   "..t("টপকান","Vault")
        elseif g.index==1 then prompt="WASD    "..t("হাঁটুন","Move").."      "..key("focus").."    "..t("পথ দেখুন","Focus").."      Tab    "..t("মানচিত্র","Map") end
        if prompt then
            d:box(640,513,450,45)
            d:label(640,513,prompt,20,d.ivory,"center","bold")
        end
        if g.threats>0 then
            d:box(223,127,366,33)
            d:label(58,127,key("focus").."    "..t("লক্ষ্য স্থির করুন     LMB   গুলি","Focus      LMB   Fire      RMB   Aim"),17,d.gold)
        end
        if g.aim or g.shot>0 then
            local color=g.confirm>0 and d.red or d.ivory
            for i=-1,1,2 do
                d:box(640+10*i,360,9,2,color)
                d:box(640,360+10*i,2,9,color)
            end
        end
        if g.hurt>0 then
            for _,u in ipairs({4,1276}) do d:box(u,360,9,720,d.red) end
        end
        d:box(149,662,206,25)
        d:box(54+.94*g.hp,659,1.88*g.hp,5,g.hp<35 and d.red or d.ivory,3)
        d:box(54+.94*g.stamina,667,1.88*g.stamina,3,d.gold,3)
        d:box(1149,645,163,61)
        local weapon=g.weapon==1 and t("রাইফেল","RIFLE") or t("কারবাইন","CARBINE")
        d:label(1212,632,g.reload>0 and t("ভর্তি হচ্ছে","RELOADING") or weapon,15,d.gold,"right","bold")
        d:label(1212,655,string.format("%02d    /    %02d",g.ammo[g.weapon],g.pack[g.weapon]),22,d.ivory,"right","bold")
        if maze.input.down("map") then
            local ink={45,45,33}
            d:box(640,360,1280,720,{5,11,11,188},6)
            d:draw("Sprite",640,360,{texture="images/chart",pivot={.5,.5},size={976,572}},7)
            d:label(202,123,t("শালুকদিয়া","Shalukdia"),27,ink,nil,"bold",8)
            d:label(1017,198,t("উ","N"),17,ink,"center","bold",8)
            d:label(1074,123,g.beat.title[lang],22,ink,"right","bold",8)
            local function dot(u,v,label,color)
                local px,py=646+u*2.52,431+v*1.54
                if label~="" then
                    d:box(px+56,py-13,94,24,{232,216,180,221},8)
                    d:label(px+56,py-13,label,17,ink,"center","bold",9)
                    d:box(px,py,10,10,ink,8,45)
                else
                    d:box(px,py,18,18,ink,9,45)
                    d:box(px,py,13,13,color,10,45)
                end
            end
            dot(0,10,t("স্কুল","School"))
            dot(94,10,t("ধানখেত","Fields"))
            dot(-90,-55,t("সেবাকেন্দ্র","Clinic"))
            dot(-90,-140,t("হাট","Market"))
            dot(84,-140,t("রেলস্টেশন","Station"))
            dot(0,55,t("ঘাট","Landing"))
            local dx,dz=(g.tx-g.x)*2.52,(g.tz-g.z)*1.54
            local ticks=math.max(1,math.ceil(math.sqrt(dx*dx+dz*dz)/8))
            for i=1,ticks-1 do
                d:box(646+g.x*2.52+dx*i/ticks,431+g.z*1.54+dz*i/ticks,4,4,{151,52,29},8)
            end
            dot(g.x,g.z,"",d.red)
            dot(g.tx,g.tz,"",d.gold)
            d:label(201,574,g.letter and t("চিঠি পেয়েছেন","Letter recovered") or
                t("ঐচ্ছিক  /  স্কুলের পশ্চিমে চিঠি খুঁজুন","Optional   /   Find a letter west of the school"),19,ink,nil,"bold",8)
            d:label(201,607,"Shift   "..t("দৌড়","Run").."      Space   "..t("লাফ","Jump").."      Esc   "..t("বিরতি ও নিয়ন্ত্রণ","Pause and controls"),18,ink,nil,nil,8)
        end
        if g.debug then
            d:label(634,29,string.format("%.1f / %.1f    %.1f fps",g.x,g.z,maze.time.fps()),17,d.gold,"center")
            for _,a in ipairs(g.guards) do
                if a.active then
                    local u,v=maze.camera.to_screen(a.x,2,a.z)
                    if u then d:label(u,v,a.state,17,d.red,"center","bold") end
                end
            end
            for i,node in ipairs(g.beat.path) do
                local u,v=maze.camera.to_screen(node[1],1,node[2])
                if u then d:label(u,v,"#"..i,19,d.gold) end
            end
        end
    end
    if g.line and g.opt.size>0 then
        local speaker=g.line:sub(1,1)=="a" and t("আমিনা","Amina") or t("রফিক","Rafiq")
        local size=16+g.opt.size*4
        d:box(640,592,856,104,{4,10,9,222})
        d:label(640,559,speaker,17,d.gold,"center","bold")
        d:label(640,603,story.dialogue[g.line][lang],size,d.ivory,"center")
    end
end

return H

local story=require("scripts/story")
local Mission=require("scripts/mission")
local P=require("scripts/profile")
local Sound=require("scripts/sound")
local Menu={}
local settings={
    {"lang","ভাষা","Language",1,2,{"বাংলা","English"}},
    {"level","কঠিনতা","Difficulty",1,3,{"গল্প","সাধারণ","কঠিন"},{"Story","Standard","Hard"}},
    {"quality","দৃশ্যমানতা","Graphics",1,5,{"নিম্ন","মাঝারি","উচ্চ","অতি উচ্চ","চলচ্চিত্র"},{"Low","Medium","High","Ultra","Cinematic"}},
    {"sensitivity","ক্যামেরার গতি","Look sensitivity",1,10},
    {"shake","ক্যামেরার ঝাঁকুনি","Camera shake",0,10},
    {"size","সাবটাইটেল","Subtitles",0,3,{"বন্ধ","ছোট","মাঝারি","বড়"},{"Off","Small","Medium","Large"}},
    {"music","সংগীত","Music",0,10},{"voice","কণ্ঠ","Dialogue",0,10},{"effects","পরিবেশ","Effects",0,10}
}
local actions={{"কাজ","Interact"},{"দিকনির্দেশ","Focus"},{"আড়াল","Crouch"},{"শুয়ে পড়া","Prone"},
               {"আবার ভর্তি","Reload"},{"অস্ত্র বদল","Switch"},{"কাঁধ বদল","Shoulder"}}

function Menu.open(g,page)
    g.menu,g.selection,g.lastMouse=page,1,nil
    if page=="main" then g.parent="main" g.theme=.52 end
    if page=="pause" or page=="lost" or page=="letter" then g.parent="pause" end
    if page=="end" then g.parent="main" g.theme=.52 end
    -- The main menu and its pages show the painting; without a camera the world behind it is not drawn.
    local before=g.title
    g.title=page~=nil and g.parent=="main"
    if g.title and not before then g.rise=0 end
    if before and not g.title then g.leave,g.fade=.5,1.5 end          -- it fades to black before anything else is seen
    g.camera:set("Camera3D",{active=not g.title or g.warm>0})
    maze.scene.set_paused(page~=nil)
    maze.input.capture_mouse(page==nil)
end

local function change(g,i,step)
    if g.menu=="controls" then
        local key=P.keys[i]
        local nextKey=P.keys[1+(i-1+step)%#P.keys]
        g.bind[key],g.bind[nextKey]=g.bind[nextKey],g.bind[key]
    else
        local s=settings[i]
        g.opt[s[1]]=s[4]+(g.opt[s[1]]-s[4]+step)%(s[5]-s[4]+1)
        if s[1]=="quality" then P.apply(g) end
    end
    P.settings(g)
end

local function activate(g,id,i)
    if id=="resume" then g:open(nil)
    elseif id=="quit" then maze.quit()
    elseif id=="back" then g:open(g.menu=="controls" and "settings" or g.parent)
    elseif id=="new" then Mission.load(g,1,true)
    elseif id=="load" then Mission.load(g,g.progress.chapter,false)
    elseif id=="chapter" then Mission.load(g,i,false)
    elseif id=="change" then change(g,i,1)
    else g:open(id) end
end

local function pages(g,d,t)
    if g.menu=="archive" then
        return t("ইতিহাস","Historical archive"),{
            t("১৯৭০ সালের নির্বাচনে আওয়ামী লীগ সংখ্যাগরিষ্ঠতা পায়।","The Awami League won a majority in the 1970 election."),
            t("ক্ষমতা হস্তান্তর আটকে যায়।","The transfer of power stalled."),
            t("২৫ মার্চ রাতে পাকিস্তানি সামরিক বাহিনী অভিযান শুরু করে।","On 25 March 1971, the Pakistan Army began a crackdown."),
            t("মুক্তিযুদ্ধে সামরিক ও বেসামরিক মানুষ অংশ নেন।","Civilians and service members joined the liberation struggle."),
            t("লক্ষ লক্ষ মানুষ সীমান্ত পেরিয়ে ভারতে আশ্রয় নেন।","Millions crossed into India to seek refuge."),
            t("১৬ ডিসেম্বর বাংলাদেশ বিজয় অর্জন করে।","Bangladesh marked victory on 16 December."),
            "",
            t("শালুকদিয়া ও এই গল্পের সব চরিত্র কাল্পনিক।","Shalukdia and the people in this story are fictional."),
            "Banglapedia    /    UNHCR    /    HISTORICAL_REFERENCES.md"}
    elseif g.menu=="credits" then
        return t("নির্মাণ","Credits"),{
            "MAZEDORADO     /     1971",t("গল্প ও চরিত্র কাল্পনিক","An original story set in a fictional village"),
            "Poly Haven     /     ambientCG     /     CC0", "Rob Tuytel, Rico Cilliers, Dimitrios Savva, Lennart Demes and contributors",
            "MakeHuman     /     Mesh2Motion     /     CC0",
            "TinyWorlds     /     OpenGameArt     /     CC0","Noto fonts     /     SIL Open Font License",
            t("কণ্ঠ ও সংগীত","Voices and music").."     /     OpenAI Sound",
            t("প্রচ্ছদ","Key art").."     /     OpenAI ImageGen","ASSET_LICENSES.md"}
    elseif g.menu=="letter" then
        return t("ভেজা চিঠি","A damp letter"),{
            t("আপা,","Apa,"),"",
            t("তালাটা খুলে রেখেছি। বৃষ্টি ঢুকলে বেঞ্চগুলো সরিয়ে রেখো।","I left the door unlocked. Move the benches if the rain gets in."),
            t("তোমার ছাতাটা নিয়ে যাচ্ছি।","I’m borrowing your umbrella."),
            t("বাচ্চাদের বলো তাদের স্লেটগুলো আলমারিতেই আছে।","Tell the children their slates are still in the cupboard."),"",
            t("ইতি, মাহমুদ","Mahmud")}
    end
end

function Menu.frame(g,d)
    local page=g.menu
    local t=function(a,b) return g.opt.lang==1 and a or b end
    local entries={}
    local function row(id,label,value) table.insert(entries,{id,label,value}) end
    local main=page=="main"
    local title,lines=pages(g,d,t)
    if main then
        if g.progress.chapter>0 then row("load",t("চালিয়ে যান","Continue")) end
        row("new",t("নতুন খেলা","New game"))
        row("chapters",t("অধ্যায়","Chapter select"))
        row("settings",t("সেটিংস","Settings"))
        row("archive",t("ইতিহাস","Historical archive"))
        row("credits",t("নির্মাণ","Credits"))
        row("quit",t("প্রস্থান","Quit"))
    elseif page=="pause" or page=="lost" then
        title=page=="lost" and t("পথ থেমে গেল","The road fell silent") or t("বিরতি","Paused")
        if page=="pause" then row("resume",t("ফিরে যান","Resume")) end
        row("load",t("চেকপয়েন্ট থেকে শুরু","Restart checkpoint"))
        row("settings",t("সেটিংস","Settings"))
        row("main",t("মূল মেনু","Main menu"))
    elseif page=="end" then
        title=t("সবাই সাড়া দিল","Everyone answered")
        lines={t("তিনটি পরিবারের সবাই নৌকায় উঠেছেন।","All three households boarded the ferry."),
            g.letter and t("মাহমুদের চিঠি সঙ্গে আছে।","Mahmud’s letter is safe in the register.") or ""}
        row("main",t("মূল মেনু","Main menu"))
        row("credits",t("নির্মাণ","Credits"))
    elseif page=="settings" then
        title=t("সেটিংস","Settings")
        for _,s in ipairs(settings) do
            local val=g.opt[s[1]]
            local options=s[g.opt.lang+5] or s[6]
            row("change",t(s[2],s[3]),options and options[val-s[4]+1] or d.number(val,g.opt.lang))
        end
        row("controls",t("নিয়ন্ত্রণ","Controls"))
    elseif page=="controls" then
        title=t("নিয়ন্ত্রণ","Controls")
        for i,key in ipairs(P.keys) do row("change",actions[i][g.opt.lang],P.labels[g.bind[key]]) end
        d:pin(0,.5)
        d:label(112,576,t("বাম বা ডান চেপে পাশের বোতামের সঙ্গে বদলান","Left or right swaps adjacent bindings."),17,d.gold)
    elseif page=="chapters" then
        title=t("শেষ নৌকা","The last ferry")
        for i=1,g.progress.unlocked do
            local cp=story.checkpoints[i]
            row("chapter",d.number(string.format("%02d",i),g.opt.lang).."     "..t(cp[5],cp[6]))
        end
    end
    if page=="letter" then row("resume",t("চিঠি রাখুন","Keep letter"))
    elseif not main and page~="pause" and page~="end" and page~="lost" then row("back",t("ফিরুন","Back")) end
    d:pin(0,0)
    if g.title then
        local cut=d:painting(-4)                                      -- its left side is dark enough for a short list of words
        local dark=main and math.min(.9,cut/300) or (lines or cut>0) and .9 or .55
        if dark>0 then d:picture(d.w*.36,d.h/2,d.w*.76,d.h*2.4,"ui_side",{4,9,10},1,0,dark) end
        if page=="archive" and cut>0 then d:shade(500,d.h/2-60,1150,620,.6) end  -- its long lines reach into the bright sky
        g.rise=math.min(1,g.rise+maze.time.step()*1.8)
        if g.rise<1 then d:cover({0,0,0,math.floor(255*(1-g.rise))},12) end
    else
        d:cover({5,10,11,150},1)
        d:picture(d.w*.36,d.h/2,d.w*.76,d.h*1.5,"ui_side",{4,9,10},1,0,.95)
        d:picture(d.w*.36,d.h/2,d.w*.76,d.h*1.5,"ui_side",{4,9,10},1,0,.6)
    end
    d:pin(0,.5)
    if main then
        d:label(100,108,t("মুক্তিযুদ্ধ   /   বাংলাদেশ","LIBERATION   /   BANGLADESH"),17,d.gold,nil,"bold")
        d:label(92,190,"1971",132,d.ivory,nil,"serif")
        d:label(102,268,t("শেষ নৌকা","The Last Ferry"),27,d.ivory,nil,g.opt.lang==1 and "heavy" or "serif")
        d:picture(232,303,270,34,"ui_ornament",d.gold,4,0,.9)
    else
        d:label(100,92,title,38,d.ivory,nil,g.opt.lang==1 and "heavy" or "serif")
        d:picture(214,132,240,30,"ui_ornament",d.gold,4,0,.8)
        for i,s in ipairs(lines or {}) do d:label(102,152+i*37,s,20,i==1 and d.gold or d.ivory) end
    end
    if page=="settings" or page=="controls" then d:shade(575,360,560,760,.62) end        -- behind the values
    local y0=main and 351 or lines and 205+#lines*37 or 181
    local step=page=="settings" and 40 or main and 39 or 44
    local input=maze.input
    local mx,my=input.mouse_screen()
    my=my-(d.h-720)/2
    local click=input.pressed("click")
    local over
    for i,row in ipairs(entries) do
        local y=y0+(i-1)*step
        if mx>=86 and mx<=(row[3] and 690 or 485) and math.abs(my-y)<step/2 then
            over=i
            if click or (g.lastMouse and (g.lastMouse~=mx or g.lastY~=my)) then g.selection=i end
        end
        local selected=g.selection==i
        if selected then
            d:picture(290,y,440,step*1.25,"ui_shade",d.gold,2,0,.13)
            d:box(93,y,6,6,d.gold,4,45)
        end
        d:label(112,y,row[2],selected and 22.5 or 21.5,selected and d.ivory or d.faint,nil,selected and "bold" or "ui",5,selected and 1 or .82)
        if row[3] then
            d:label(575,y,row[3],20,selected and d.gold or d.ivory,"center",selected and "bold" or "ui",5)
            if selected then
                d:picture(478,y,13,15,"ui_arrow",d.gold,5,180)
                d:picture(672,y,13,15,"ui_arrow",d.gold,5)
            end
        end
    end
    d:pin(0,1)
    d.fade=.8
    local u=100
    for _,k in ipairs({{"L",t("English","বাংলা")},{"W",nil},{"S",t("নির্বাচন","Navigate")},{"Enter",t("নিশ্চিত","Select"),"start"}}) do
        u=u+d:key(u,674,k[1],k[3],5,27)+8
        if k[2] then
            d:label(u,674,k[2],15,d.faint)
            u=u+d.width(k[2],15)+30
        end
    end
    d.fade=1
    g.lastMouse,g.lastY=mx,my
    local i=g.selection
    local id=entries[i][1]
    if input.pressed("language") or (click and mx<215 and maze.input.mouse_screen()<215 and select(2,maze.input.mouse_screen())>d.h-70) then
        g.opt.lang=3-g.opt.lang
        P.settings(g)
    elseif input.pressed("back") then
        if page=="pause" or page=="letter" then g:open(nil)
        elseif page~="main" and page~="lost" then activate(g,"back",i) end
    elseif input.pressed("up") or input.pressed("down") then
        g.selection=1+(i-1+(input.pressed("up") and -1 or 1))%#entries
        Sound.effect(g,"select",.37)
    elseif id=="change" and (input.pressed("left") or input.pressed("right")) then
        change(g,i,input.pressed("left") and -1 or 1)
    elseif input.pressed("start") or (click and over) then
        Sound.effect(g,"select",.61)
        activate(g,id,i)
    end
end

return Menu

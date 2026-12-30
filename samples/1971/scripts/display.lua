-- Reuse screen entities between frames and between menus. Places are those of a screen of 1280 x 720 units; `pin` says
-- with which edge they move when the window has another shape.
local D = {}
D.__index=D
D.ivory={247,240,220}
D.gold={238,190,110}
D.faint={206,208,194}
D.red={208,78,54}
D.dark={6,10,10}
local center={.5,.5}
local digits={"০","১","২","৩","৪","৫","৬","৭","৮","৯"}

function D.new()
    return setmetatable({pool={Text={},Shape={},Sprite={}},fade=1,anchor={0,0}},D)
end

function D:begin()
    self.count={Text=0,Shape=0,Sprite=0}
    self.fade=1
    self.w,self.h=maze.camera.screen_size()
    self:pin(0,0)
end

function D:pin(x,y)
    self.anchor={x,y}
end

-- A colour with the present fade. `a`: 0 to 1 on top of it.
function D:tone(c,a)
    return {c[1],c[2],c[3],math.floor(maze.math.clamp((c[4] or 255)*(a or 1)*self.fade,0,255)+.5)}
end

function D:draw(kind,x,y,style,layer,angle)
    local n=self.count[kind]+1
    self.count[kind]=n
    local e=self.pool[kind][n]
    style.space,style.visible,style.layer,style.anchor="screen",true,layer,self.anchor
    if not e then
        e=maze.create({components={Transform={},[kind]=style}})
        self.pool[kind][n]=e
    else e:set(kind,style) end
    e:set_position(x,y,0)
    e:set_rotation(0,0,angle or 0)
end

function D:finish()
    for k,p in pairs(self.pool) do
        for i=self.count[k]+1,#p do p[i]:set(k,{visible=false}) end
    end
end

local pivots={center={.5,.5},right={1,.5},left={0,.5}}

function D:label(x,y,text,size,color,align,font,layer,alpha,wrap)
    align=align or "left"
    local function write(u,v,c,l)
        self:draw("Text",u,v,{text=text,font="fonts/"..(font or "ui"),size=size,pivot=pivots[align],align=align,
            wrap_width=wrap or 0,color=c},l)
    end
    layer=layer or 5
    -- A soft edge instead of a box keeps letters clear before a bright sky. While letters fade it goes first,
    -- otherwise only the edge would be seen, like a relief.
    if layer<8 then
        local a=(alpha or 1)*self.fade
        local o=math.max(1,math.min(1.8,size*.055))
        write(x+o,y+o,self:tone(D.dark,.9*a),layer-1)
        write(x-o*.7,y-o*.4,self:tone(D.dark,.5*a),layer-1)
    end
    write(x,y,self:tone(color or D.ivory,alpha),layer)
end

function D:box(x,y,w,h,color,layer,angle)
    self:draw("Shape",x,y,{size={math.max(.5,w),h},color=self:tone(color or D.dark),filled=true,shape="rect",pivot=center},layer or 2,angle)
end

function D:picture(x,y,w,h,name,color,layer,angle,alpha)
    self:draw("Sprite",x,y,{texture="images/"..name,pivot=center,size={w,h},color=self:tone(color or {255,255,255},alpha)},layer or 3,angle)
end

-- Darkness behind words: all around, or from the left side.
function D:shade(x,y,w,h,alpha,side)
    self:picture(x,y,w,h,side and "ui_side" or "ui_shade",D.dark,1,0,alpha or .55)
end

-- The painting of the title page, always as high as the window and with the man at its right edge whole. A higher window
-- cuts only leaves at the left; a wider one goes on in the dark colour of that edge.
function D:painting(layer)
    local old,edge=self.anchor,{7,18,19}
    local wide=1280*self.h/720
    self:pin(0,0)
    self:box(self.w/2,self.h/2,self.w+4,self.h+4,edge,layer)
    self:picture(self.w-wide/2,self.h/2,wide,self.h,"landing",nil,layer+1)
    if wide<self.w then self:picture(self.w-wide+150,self.h/2,302,self.h*3,"ui_side",edge,layer+2) end
    self.anchor=old
    return math.max(0,wide-self.w)
end

-- Covers the whole window, whatever its shape.
function D:cover(color,layer,texture)
    local old=self.anchor
    self:pin(0,0)
    if texture then
        local k=math.max(self.w/1280,self.h/720)
        self:picture(self.w/2,self.h/2,1280*k,720*k,texture,color,layer)
    else self:box(self.w/2,self.h/2,self.w+4,self.h+4,color,layer) end
    self.anchor=old
end

local pads={interact="ui_pad_north",cover="ui_pad_east",reload="ui_pad_west",jump="ui_pad_south",start="ui_pad_south",skip="ui_pad_south"}
local mice={LMB="ui_mouse_left",RMB="ui_mouse_right"}

-- A key as the player sees it. Gives back how wide it is.
function D:key(x,y,label,action,layer,size)
    size=size or 34
    layer=layer or 5
    local pad=action and pads[action] and maze.input.gamepad_connected() and pads[action]
    local picture=pad or mice[label]
    if picture then
        self:picture(x+size/2,y,size*1.06,size*1.06,picture,D.ivory,layer)
        return size
    end
    local wide=#label>1
    local w=wide and size*2.06 or size
    self:picture(x+w/2,y,w,size,wide and "ui_key_wide" or "ui_key",D.ivory,layer,0,.92)
    self:label(x+w/2,y-.5,label,size*(#label>4 and .39 or .5),D.ivory,"center","bold",layer+1)
    return w
end

-- About how wide a text is. Letters of Bangla with their signs are broader than Latin ones (measured with these fonts).
function D.width(text,size)
    local n=maze.text.length(text)
    if not text:find("[\224-\225]") then return n*size*.55 end
    local _,spaces=text:gsub(" ","")
    return ((n-spaces)*.87+spaces*.26)*size
end

-- Keys and what they do, in one line around x.
function D:prompt(x,y,items,size,layer)
    size=size or 20
    local total=0
    for _,p in ipairs(items) do
        p.w=p[1] and ((mice[p[1]] or #p[1]==1) and size*1.7 or size*3.5) or 0
        p.t=D.width(p[2],size)
        total=total+p.w+p.t+(p[1] and size*.6 or 0)
    end
    total=total+(#items-1)*size*1.7
    self:shade(x,y,total*1.35+130,size*4,.6)
    local u=x-total/2
    for _,p in ipairs(items) do
        if p[1] then u=u+self:key(u,y,p[1],p[3],layer,size*1.7)+size*.6 end
        self:label(u,y,p[2],size,p[4] or D.ivory,nil,"bold",layer)
        u=u+p.t+size*1.7
    end
end

function D.number(n,lang)
    local s=tostring(n)
    if lang~=1 then return s end
    return (s:gsub("%d",function(c) return digits[tonumber(c)+1] end))
end

return D

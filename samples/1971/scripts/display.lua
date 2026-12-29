-- Reuse screen entities between frames and between menus.
local D = {}
D.__index=D
D.ivory={247,238,211}
D.gold={242,189,102}
D.shadow={9,19,19,213}
D.faint={193,201,183}
D.red={198,68,46}
local center={.5,.5}
local left={0,.5}

function D.new()
    return setmetatable({pool={Text={},Shape={},Sprite={}}},D)
end

function D:begin()
    self.count={Text=0,Shape=0,Sprite=0}
end

function D:draw(kind,x,y,style,layer,angle)
    local n=self.count[kind]+1
    self.count[kind]=n
    local e=self.pool[kind][n]
    style.space,style.visible,style.layer="screen",true,layer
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

function D:label(x,y,text,size,color,align,font,layer)
    self:draw("Text",x,y,{text=text,font="fonts/"..(font or "ui"),size=size,
        pivot=align=="center" and center or align=="right" and {1,.5} or left,
        align=align or "left",color=color or D.ivory},layer or 5)
end

function D:box(x,y,w,h,color,layer,angle,outline)
    self:draw("Shape",x,y,{size={math.max(1,w),h},color=color or D.shadow,
        filled=not outline,shape="rect",pivot=center},layer or 2,angle)
end

function D:background()
    self:draw("Sprite",640,360,{texture="images/landing",pivot=center,size={1280,720}},0)
end

return D

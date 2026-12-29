"""Bake Shalukdia and its manifest. Run after generating models and audio."""
from geometry import ROOT, Mesh, materials, np, save, json, plank
from characters import cast
import math
import random
import struct
from functools import lru_cache

rng = random.Random(197108)
entities = []
f = rng.uniform


def add(name, xyz=None, yaw=0, scale=1, tags=None, **components):
    obj = {"name":name,"components":components}
    if xyz is not None:
        transform = {"position":[round(a,3) for a in xyz]}
        if yaw: transform["rotation"] = [0,round(yaw,2),0]
        if scale!=1:
            transform["scale"] = [round(a,3) for a in (scale if isinstance(scale,list) else [scale]*3)]
        components["Transform"] = transform
    if tags: obj["tags"] = tags
    entities.append(obj)
    return obj


@lru_cache(None)
def slots(model):
    raw = (ROOT/"models"/(model+".glb")).read_bytes()
    meta = json.loads(raw[20:20+struct.unpack_from("<I",raw,12)[0]])
    return ["materials/"+m["name"] for m in meta["materials"]]


def prop(model,x,z,y=0,yaw=0,scale=1,name=None,tags=None,distance=110,shadow=True,**kw):
    renderer = dict(model="models/"+model,materials=slots(model),draw_distance=distance,cast_shadows=shadow)
    return add(name or model,(x,y,z),yaw,scale,tags,MeshRenderer=renderer,**kw)


def block(x,z,w,d,h,y=0,name="wall"):
    add(name,(x,y+h/2,z),Collider3D={"size":[w,h,d]})


def terrain():
    # The raised paths lie on the walkable monsoon floodplain. Water cuts
    # through a lowered bed at the pond, the rail culvert and the south bank.
    m = Mesh()
    xs,zs = np.meshgrid(np.arange(-160,162,2),np.arange(56,-202,-2))
    pond = ((xs+69)/15)**2+((zs+83)/17)**2
    bank = np.maximum(0,(zs-48-.47*np.sin(xs*.41)))
    creek = np.minimum(7-abs(xs),26-abs(zs+140))
    h = -.049-.009*np.cos(xs*zs*.01)-np.maximum.reduce([0*xs,1-pond,bank,creek]).clip(0,1.3)
    m.grid("field",np.stack([xs,h,zs],axis=2),np.stack([xs/5,zs/5],axis=2))
    save("land",m)
    prop("land",0,0,distance=0,shadow=False)
    m = Mesh()
    for x,z,w,d in [(0,145,520,199),(-69,-83,31,35),(0,-140,16,54)]:
        plank(m,(w,.02,d),(x,-.21,z),"water",uv=3)
    save("river",m)
    prop("river",0,0,distance=0,shadow=False)
    block(0,-62,320,262,1,-1,"plain")
    for x in (-128,128): block(x,-56,1,242,5)
    for z in (-170,62): block(0,z,260,1,5)
    roads = [(0,29,6,43),(0,10,205,5),(-45,-23,5,67),(-68,-55,50,5),
             (-90,-108,5,67),(2,-140,190,4),(94,-64,5,154),
             (0,6,17,13),(94,5,17,12),(-90,-58,16,12),
             (-90,-143,28,12),(86,-144,20,10),(-95,-55,10,5),(-97.5,-65,5,21),(-94,-75,11,7)]
    m = Mesh()
    for i,(x,z,w,d) in enumerate(roads):
        vert = d>w
        length,width = (d,w) if vert else (w,d)
        grid,uv = [],[]
        for t in np.linspace(-length/2,length/2,int(length)+1):
            row,coord = [],[]
            for a in np.linspace(-1,1,5):
                s = a*(width*.5+f(-.28,.6))+.41*math.sin(t*.38)
                u,v = (s,-t) if vert else (t,s)
                row.append([x+u,.001*i-.018,z+v])
                coord.append([u/3.5,v/3.5])
            grid.append(row)
            uv.append(coord)
        m.grid("mud",grid,uv)
        for _ in range(round(length/6)):
            u,v = f(-length/2,length/2),f(-width*.39,width*.39)
            a,b = (x+v,z+u) if vert else (x+u,z+v)
            r = f(.49,1.67)
            angles = np.linspace(0,math.tau,18)
            rim = [(a+math.cos(t)*r*f(.72,1.21),.001,b+math.sin(t)*r*.46*f(.6,1.3)) for t in angles]
            for p,q in zip(rim,rim[1:]):
                m.add("puddle",[(a,.001,b),q,p],uv=[(a,b),(q[0],q[2]),(p[0],p[2])])
    save("paths",m)
    prop("paths",0,0,distance=0,shadow=False)
    return roads


def lamp(x,z,y=.76):
    prop("lantern",x,z,y,distance=48)
    add("light",(x,y+.32,z),PointLight=dict(color=[255,158,78],range=5,intensity=4))


buildings = []
def house(model,x,z,w,d):
    buildings.append((x,z,w+3,d+4))
    prop(model,x,z)
    if model=="mosque":
        block(x,z,w,d,4)
        return
    block(x,z-d/2,w,.17,3)
    block(x,z+.6,w+.34,d+1.58,.125)
    block(x,z,w,d,.18,2.77,"roof")
    for s in (-1,1):
        block(x+s*w/2,z,.17,d,3)
        block(x+s*(w/4+.48),z+d/2,w/2-.96,.17,3)
        if model in ("school","clinic","station","market"):
            for t in (-1.6,.64): block(x+s*2.4,z+t,2,.56,.91)
    block(x,z+d/2+1.45,w,.22,.59,2.29,"roof")


def village():
    house("school",0,0,13,7)
    house("home",85,-1,7,5)
    house("clinic",-90,-64,9,6)
    house("market",-90,-150,8,5)
    house("station",84,-151,11,6)
    house("mosque",-27,-3,10,8)
    for x,z in [(-14,0),(-12,23),(15,17),(14,-1),(-32,22),(-56,0),(-67,2),(71,0),
                (106,0),(87,23),(-106,-61),(-102,-89),(-82,-103),(-109,-149),(-72,-151),
                (-96,-127),(45,-150),(108,-149),(81,-113),(105,-66),(85,-44),(104,-44),
                (-36,-59),(-35,-29),(-111,23),(36,24)]:
        if rng.random()<.54: house("hut",x,z,6,4)
        else: house("home",x,z,7,5)
        prop("fence",x-3,z+5.9)
        prop("crate",x+3.1,z+4.4)
    for x in (-102,-96,-84,-77,-70,66,74):
        prop("stall",x,-144)
        block(x,-144,4,1.26,.9)
    for x,z in [(3.2,6),(-3.9,6),(-9,6),(4.5,31),(-4,39),(88,6),(-87,-58),(-82,-137),
                (-95,-137),(87,-144),(-74,-66),(16,47),(-12,46)]:
        prop("crate",x,z)
        block(x,z,.89,.7,.76)
        if x!=-9: lamp(x,z)
    for x,z,angle in [(26,12,90),(46,7,90),(57,13,90),(68,7,90),(-45,-19,0),
                      (-47,-32,0),(-69,-52,90),(-79,-58,90),(-92,-105,0),(-88,-119,0),
                      (-92,-133,0),(-61,-137,90),(-29,-143,90),(24,-137,90),(54,-143,90),
                      (67,-137,90),(92,-86,0),(96,-61,0),(28,7,90),(-4,21,0)]:
        if x==-45: x=-43
        prop("bags",x,z,yaw=angle)
        block(x,z,.81 if angle else 2.26,2.26 if angle else .81,1.01,name="sandbags")
    for x,z in [(-7,17),(12,23),(74,4),(-104,-56),(-12,39),(-58,5),(21,-147)]:
        prop("line",x,z,yaw=13,distance=53)
    for x,z,a in [(6,19,14),(-6,37,-16),(79,-145,-71),(-98,-136,-44),(-36,-49,55)]:
        prop("cart",x,z,yaw=a,distance=69)
        block(x,z,2,2.6,1.23)
    for x,z in [(36,4),(-83,-131),(75,-151),(80,-60)]:
        prop("wreck",x,z,distance=65)
        block(x,z,4,2.4,1.26)
    prop("book",0,1.72,.88,name="register")
    prop("crate",0,1.72,.1)
    block(0,1.72,.87,.7,.85)
    prop("medicine",-87,-58,.77)
    prop("book",-9,6,.76,yaw=24,name="letter")
    prop("jetty",0,52)
    prop("boat",0,57,-.15,name="ferry")
    prop("lantern",0,55,.03,name="signal")
    for i in range(-10,11):
        prop("track",i*12,-140)
        block(i*12,-140,12,2.24,.23)
    prop("truss",0,-140)
    for s in (-1,1): block(0,-140+2.6*s,15,.22,2.7)
    for x,z in [(-17,58),(14,54),(26,62),(-35,87),(-72,-83),(43,91),(-61,55),(85,60)]:
        prop("boat",x,z,-.19,yaw=f(-72,72))


def grow(roads):
    def space(x,z,margin):
        return z<48 and not any(abs(x-u)<w*.5+margin and abs(z-v)<d*.5+margin
                                 for u,v,w,d in buildings+roads+[(-69,-83,32,36),(0,-140,16,54)])
    for x,z in [(-6,28),(6,34),(-9,14),(9,2),(-5,42),(8,46),(-16,42),(16,36)]:
        prop("palm",x,z,scale=f(.86,1.34),yaw=f(-180,180))
        block(x,z,.4,.4,4)
    for i in range(610):
        x,z = f(-144,144),f(-187,49)
        if not space(x,z,1.2): continue
        model = rng.choice(["mango","palm","banana","mango","bamboo"])
        prop(model,x,z,scale=f(.67,1.4),yaw=f(-180,180),distance=95 if model!="banana" else 60)
        block(x,z,.51,.51,3)
    for i in range(1050):
        x,z = f(-121,121),f(-165,49)
        if not space(x,z,0): continue
        crop = "paddy" if x>-20 else "jute"
        if abs(x)<17 and z>-10 or min(abs(z-10),abs(z+140),abs(x+90),abs(x-94))<6: crop="grass"
        prop(crop,x,z,scale=[2.18,1,2.18],yaw=f(-18,18),shadow=False,distance=49)
    for u,v,w,d in roads[:7]:
        for side in (-1,1):
            for i in range(int(max(w,d)/3.2)):
                x,z = (u+side*(w*.5+1.02),v-d*.5+i*3.2) if w<d else (u-w*.5+i*3.2,v+side*(d*.5+1.02))
                if not space(x,z,-.5): continue
                prop("grass",x,z,yaw=f(-174,174),scale=f(.88,1.48),shadow=False,distance=34,
                     tags=["wind"] if i%4==0 else None)
    for x in range(23,88,4):
        for z in range(-13,36,4):
            if space(x,z,.8): prop("paddy",x,z,shadow=False,distance=56,yaw=f(-18,18))


def actor(model,key,x,z,yaw=180):
    h,w = cast[model][-2:]
    prop(model,x,z,.01,yaw,[w,h,w],key,distance=74,Animator={"animation":"idle","overlay_node":"torso"})


def scene():
    materials()
    add("sky",Environment=dict(sky="texture",sky_texture="images/overcast_soil_puresky",
        sky_intensity=1.1,ambient_intensity=.8,exposure=-.25,tone_mapping="aces",
        fog_start=7,fog_density=.018,fog_color=[163,177,177]))
    sun = add("sun",(0,20,0),DirectionalLight=dict(intensity=2.1,color=[255,223,174]))
    sun["components"]["Transform"]["rotation"] = [-29,-132,0]
    add("camera",(0,2,39),Camera3D=dict(fov=54))
    roads = terrain()
    village()
    grow(roads)
    add("player",(0,.05,36),CharacterController3D=dict(height=1.78,radius=.278))
    actor("rafiq","hero",0,36,0)
    actor("hasan","ally",-2,14)
    actor("amina","teacher",.7,10)
    for i,model in enumerate(["farmer","weaver","medic","porter","weaver","farmer"]):
        x,z = [(94,10),(-90,-55),(84,-140)][i//2]
        actor(model,"guest"+str(i+1),x+1.32*(i%2),z-1)
    for i in range(3): actor("patrol","guard"+str(i+1),i,-178)
    add("rain",(0,6,36),ParticleEmitter3D=dict(rate=1800,max_particles=3000,box=[19,2,19],
        direction=[.16,-1,.026],speed=10,spread=3,lifetime=.72,size_start=.025,size_end=.022,
        color_start=[193,218,229,107],color_end=[177,211,228,38],stretch=.028))
    add("stage",Script={"script":"scripts/stage"})


def manifest():
    assets,preload = [],["models/carbine"]
    fonts = {"NotoSans-Regular":"ui","NotoSans-Bold":"bold","NotoSerif-Bold":"serif",
             "NotoSansBengali-Regular":"bn","NotoSansBengali-Bold":"heavy"}
    for kind in ("scene","script","model","material","image","font","sound"):
        for path in sorted((ROOT/(kind+"s")).glob("*")):
            if path.suffix==".txt": continue
            key = path.stem
            options = {}
            typ = kind
            if kind=="font":
                key = fonts[key]
                if key in ("ui","bold"): options["fallbacks"]=["fonts/"+("bn" if key=="ui" else "heavy")]
            if kind=="image":
                if key in ("landing","chart"):
                    typ = "texture"
                    options["filter"]="linear"
                elif path.suffix==".hdr": options["usage"]="hdr"
                elif key.endswith("_normal") or key=="ripple": options["usage"]="normal"
            if key=="crossing": options["stream"]=True
            entry = dict(id=kind+"s/"+key,type=typ,path=str(path.relative_to(ROOT)))
            if options: entry["options"]=options
            if typ in ("font","texture","sound") and not options.get("stream"): preload.append(entry["id"])
            assets.append(entry)
    (ROOT/"assets.json").write_text(json.dumps(dict(version=1,assets=assets),indent=2)+"\n")
    return preload


if __name__=="__main__":
    scene()
    path = ROOT/"scenes"/"shalukdia.json"
    path.touch()
    header = dict(version=2,dimension="3d",preload=manifest())
    path.write_text(json.dumps(header)[:-1]+',\n"entities": [\n'+
                    ",\n".join(json.dumps(obj) for obj in entities)+"\n]}\n")
    print(len(entities),"entities")
